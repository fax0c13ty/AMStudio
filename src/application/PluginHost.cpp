#include "PluginHost.h"
#include "Language.h"

#ifdef Q_OS_MACOS
#include "plugins/StereoEffect.h"
#include <AudioToolbox/AudioToolbox.h>
#include <AudioUnit/AudioUnit.h>
#include <QFileInfo>
#include <algorithm>
#include <cstring>

namespace am {
namespace {
QString unitId(const AudioComponentDescription &desc)
{
    return QString("au:%1:%2:%3")
        .arg(desc.componentType, 8, 16, QChar('0'))
        .arg(desc.componentSubType, 8, 16, QChar('0'))
        .arg(desc.componentManufacturer, 8, 16, QChar('0'));
}

// Enumerate metadata only. AUv3 extensions can require asynchronous or remote instantiation.
AudioComponent findEffect(const QString &id, QList<PluginInfo> *list = nullptr)
{
    AudioComponentDescription query{};
    query.componentType = kAudioUnitType_Effect;
    AudioComponent component = nullptr;
    while ((component = AudioComponentFindNext(component, &query))) {
        AudioComponentDescription desc{};
        if (AudioComponentGetDescription(component, &desc) != noErr
            || (desc.componentFlags & (kAudioComponentFlag_IsV3AudioUnit
                                       | kAudioComponentFlag_RequiresAsyncInstantiation)))
            continue;
        const auto key = unitId(desc);
        if (!list) {
            if (key == id)
                return component;
            continue;
        }
        CFStringRef name = nullptr;
        if (AudioComponentCopyName(component, &name) == noErr && name) {
            list->append(PluginInfo{key, QString::fromCFString(name)});
            CFRelease(name);
        }
    }
    return nullptr;
}

class UnitEffect final : public StereoEffect {
    AudioUnit unit = nullptr;
    AudioTimeStamp time{};
    UInt32 available = 0;
    bool initialized = false;

    static OSStatus pull(void *context, AudioUnitRenderActionFlags *, const AudioTimeStamp *,
                         UInt32 bus, UInt32 count, AudioBufferList *data)
    {
        auto &effect = *static_cast<UnitEffect *>(context);
        if (bus != 0 || count > effect.available || !data || data->mNumberBuffers != 2)
            return kAudio_ParamError;
        const UInt32 bytes = count * sizeof(float);
        for (int channel = 0; channel < 2; ++channel) {
            auto &buffer = data->mBuffers[channel];
            if (buffer.mData && buffer.mData != effect.input[channel]) {
                if (buffer.mDataByteSize < bytes)
                    return kAudio_ParamError;
                std::memcpy(buffer.mData, effect.input[channel], bytes);
            } else {
                buffer.mData = effect.input[channel];
            }
            buffer.mNumberChannels = 1;
            buffer.mDataByteSize = bytes;
        }
        return noErr;
    }

    bool render(int frames) override
    {
        available = frames;
        const UInt32 bytes = frames * sizeof(float);
        // AudioBufferList has a variable-length trailing array, one buffer per plane.
        struct {
            UInt32 count;
            AudioBuffer buffers[2];
        } list{2, {{1, bytes, output[0]}, {1, bytes, output[1]}}};
        AudioUnitRenderActionFlags flags = 0;
        const OSStatus status = AudioUnitRender(unit, &flags, &time, 0, frames,
                                                reinterpret_cast<AudioBufferList *>(&list));
        time.mSampleTime += frames;
        available = 0;
        if (status != noErr)
            return false;
        for (int channel = 0; channel < 2; ++channel) {
            const auto &buffer = list.buffers[channel];
            if (flags & kAudioUnitRenderAction_OutputIsSilence)
                std::fill_n(output[channel], frames, 0.f);
            else if (!buffer.mData || buffer.mDataByteSize < bytes)
                return false;
            else if (buffer.mData != output[channel])
                std::memcpy(output[channel], buffer.mData, bytes);
        }
        return true;
    }

public:
    OSStatus open(AudioComponent component, int rate)
    {
        OSStatus status = AudioComponentInstanceNew(component, &unit);
        if (status != noErr)
            return status;
        AudioStreamBasicDescription format{};
        format.mSampleRate = rate;
        format.mFormatID = kAudioFormatLinearPCM;
        format.mFormatFlags = kAudioFormatFlagsNativeFloatPacked;
        format.mFormatFlags |= kAudioFormatFlagIsNonInterleaved;
        format.mChannelsPerFrame = 2;
        format.mBitsPerChannel = 32;
        format.mFramesPerPacket = 1;
        format.mBytesPerPacket = format.mBytesPerFrame = sizeof(float);
        for (auto scope : {kAudioUnitScope_Input, kAudioUnitScope_Output}) {
            status = AudioUnitSetProperty(unit, kAudioUnitProperty_StreamFormat, scope, 0,
                                          &format, sizeof(format));
            if (status != noErr)
                return status;
        }
        const UInt32 limit = maxFrames;
        status = AudioUnitSetProperty(unit, kAudioUnitProperty_MaximumFramesPerSlice,
                                      kAudioUnitScope_Global, 0, &limit, sizeof(limit));
        if (status != noErr)
            return status;
        const AURenderCallbackStruct callback{pull, this};
        status = AudioUnitSetProperty(unit, kAudioUnitProperty_SetRenderCallback,
                                      kAudioUnitScope_Input, 0, &callback, sizeof(callback));
        if (status != noErr)
            return status;
        time.mFlags = kAudioTimeStampSampleTimeValid;
        status = AudioUnitInitialize(unit);
        initialized = status == noErr;
        return status;
    }

    ~UnitEffect() override
    {
        if (initialized)
            AudioUnitUninitialize(unit);
        if (unit)
            AudioComponentInstanceDispose(unit);
    }
};
}
}
#endif

namespace am {
QList<PluginInfo> PluginHost::audioUnits()
{
    QList<PluginInfo> list;
#ifdef Q_OS_MACOS
    findEffect({}, &list);
    std::sort(list.begin(), list.end(), [](const PluginInfo &a, const PluginInfo &b) {
        return a.name.localeAwareCompare(b.name) < 0;
    });
#endif
    return list;
}

std::shared_ptr<MasterEffect> PluginHost::create(const QString &id, int sampleRate, QString &error)
{
    error.clear();
#ifdef Q_OS_MACOS
    if (sampleRate <= 0) {
        error = text("Invalid sample rate", "Неверная частота дискретизации");
    } else if (id.startsWith("au:")) {
        if (auto component = findEffect(id)) {
            auto effect = std::make_shared<UnitEffect>();
            const auto status = effect->open(component, sampleRate);
            if (status == noErr)
                return effect;
            error = text("Cannot start stereo Audio Unit (%1)",
                         "Не удалось запустить стерео Audio Unit (%1)").arg(status);
        } else {
            error = text("Audio Unit not found", "Audio Unit не найден");
        }
    } else {
        const QFileInfo file(id);
        if (file.isAbsolute() && id.endsWith(".vst3", Qt::CaseInsensitive) && file.isDir())
            return openVstEffect(file.canonicalFilePath(), sampleRate, error);
        error = text("Choose an existing .vst3 bundle", "Выберите существующий пакет .vst3");
    }
#else
    Q_UNUSED(id)
    Q_UNUSED(sampleRate)
    error = text("Plug-ins require macOS", "Для плагинов требуется macOS");
#endif
    return {};
}
}
