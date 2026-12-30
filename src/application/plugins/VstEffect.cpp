#include "StereoEffect.h"
#include "application/Language.h"

#include <CoreFoundation/CoreFoundation.h>
#include <QFile>
#include <QFileInfo>
#include <QUrl>
#include <algorithm>
#include <cstring>
#include <dlfcn.h>
#include <pluginterfaces/vst/ivstaudioprocessor.h>
#include <pluginterfaces/vst/ivsthostapplication.h>
#include <pluginterfaces/vst/ivstprocesscontext.h>
#include <pluginterfaces/vst/vstspeaker.h>

namespace am {
namespace {
namespace S = Steinberg;
namespace V = Steinberg::Vst;

// The host context is shared by all instances for the lifetime of the process.
class Host final : public V::IHostApplication {
public:
    S::tresult PLUGIN_API queryInterface(const S::TUID iid, void **object) override
    {
        if (!std::memcmp(iid, S::FUnknown_iid, sizeof(S::TUID))
            || !std::memcmp(iid, V::IHostApplication_iid, sizeof(S::TUID))) {
            *object = static_cast<V::IHostApplication *>(this);
            addRef();
            return S::kResultOk;
        }
        *object = nullptr;
        return S::kNoInterface;
    }

    S::uint32 PLUGIN_API addRef() override { return 1; }
    S::uint32 PLUGIN_API release() override { return 1; }
    S::tresult PLUGIN_API getName(V::String128 name) override
    {
        std::ranges::copy(u"AMStudio", name);
        return S::kResultOk;
    }
    S::tresult PLUGIN_API createInstance(S::TUID, S::TUID, void **object) override
    {
        *object = nullptr;
        return S::kNoInterface;
    }
};

class Module {
    CFBundleRef bundle = nullptr;
    void *library = nullptr;
    bool (*exitBundle)() = nullptr;
    S::IPluginFactory2 *factory2 = nullptr;

public:
    S::IPluginFactory *factory = nullptr;

    bool load(const QString &path, QString &error)
    {
        if (path.isEmpty())
            return false;
        const auto url = QUrl::fromLocalFile(path + '/').toCFURL();
        if (!url)
            return false;
        bundle = CFBundleCreate(nullptr, url);
        CFRelease(url);
        if (!bundle) {
            error = text("Invalid VST3 bundle", "Неверный пакет VST3");
            return false;
        }
        const auto executable = CFBundleCopyExecutableURL(bundle);
        if (!executable) {
            error = text("Missing VST3 executable", "В пакете нет исполняемого файла VST3");
            return false;
        }
        // CoreFoundation may return a URL relative to the bundle root.
        const auto location = CFURLCopyAbsoluteURL(executable);
        CFRelease(executable);
        if (!location)
            return false;
        const QFileInfo file(QUrl::fromCFURL(location).toLocalFile());
        CFRelease(location);
        if (!file.isFile() || file.canonicalPath() != path + "/Contents/MacOS") {
            error = text("Unexpected executable path: %1", "Некорректный путь к модулю: %1").arg(file.filePath());
            return false;
        }

        // dlopen balances each instance's ownership while two engine snapshots overlap.
        library = dlopen(QFile::encodeName(file.canonicalFilePath()).constData(),
                         RTLD_NOW | RTLD_LOCAL | RTLD_FIRST);
        if (!library) {
            error = QString::fromUtf8(dlerror());
            return false;
        }
        const auto enter = reinterpret_cast<bool (*)(CFBundleRef)>(dlsym(library, "bundleEntry"));
        const auto leave = reinterpret_cast<bool (*)()>(dlsym(library, "bundleExit"));
        const auto getFactory = reinterpret_cast<S::IPluginFactory *(*)()>(
            dlsym(library, "GetPluginFactory"));
        if (!enter || !leave || !getFactory || !enter(bundle))
            return false;
        exitBundle = leave;
        factory = getFactory();
        if (!factory)
            return false;
        void *extended = nullptr;
        if (factory->queryInterface(S::IPluginFactory2_iid, &extended) == S::kResultOk)
            factory2 = static_cast<S::IPluginFactory2 *>(extended);
        return true;
    }

    bool isEffect(int index, S::PClassInfo &info) const
    {
        if (factory->getClassInfo(index, &info) != S::kResultOk
            || std::strncmp(info.category, kVstAudioEffectClass, sizeof(info.category)) != 0)
            return false;
        S::PClassInfo2 details{};
        if (!factory2 || factory2->getClassInfo2(index, &details) != S::kResultOk)
            return true;
        QByteArrayView categories(details.subCategories, sizeof(details.subCategories));
        return !categories.contains("Instrument") && !categories.contains("Generator");
    }

    ~Module()
    {
        if (factory2)
            factory2->release();
        if (factory)
            factory->release();
        if (exitBundle)
            exitBundle();
        if (library)
            dlclose(library);
        if (bundle)
            CFRelease(bundle);
    }
};

class VstEffect final : public StereoEffect {
    std::shared_ptr<Module> module;
    V::IComponent *component = nullptr;
    V::IAudioProcessor *processor = nullptr;
    V::ProcessContext context{};
    bool initialized = false;
    bool active = false;
    bool processing = false;

    bool render(int frames) override
    {
        V::AudioBusBuffers in, out;
        float *sources[]{input[0], input[1]};
        float *targets[]{output[0], output[1]};
        in.numChannels = out.numChannels = 2;
        in.channelBuffers32 = sources;
        out.channelBuffers32 = targets;
        V::ProcessData data{};
        data.processMode = V::kRealtime;
        data.symbolicSampleSize = V::kSample32;
        data.numSamples = frames;
        data.numInputs = data.numOutputs = 1;
        data.inputs = &in;
        data.outputs = &out;
        data.processContext = &context;
        const auto result = processor->process(data);
        context.projectTimeSamples += frames;
        for (int channel = 0; channel < 2; ++channel)
            if (out.silenceFlags & (1u << channel))
                std::fill_n(output[channel], frames, 0.f);
        return result == S::kResultOk;
    }

public:
    bool open(const std::shared_ptr<Module> &owner, const S::PClassInfo &info, int rate)
    {
        module = owner;
        void *instance = nullptr;
        if (module->factory->createInstance(info.cid, V::IComponent_iid, &instance) != S::kResultOk
            || !instance)
            return false;
        component = static_cast<V::IComponent *>(instance);
        static Host host;
        if (component->initialize(&host) != S::kResultOk)
            return false;
        initialized = true;
        void *audio = nullptr;
        if (component->queryInterface(V::IAudioProcessor_iid, &audio) != S::kResultOk || !audio)
            return false;
        processor = static_cast<V::IAudioProcessor *>(audio);
        if (processor->canProcessSampleSize(V::kSample32) != S::kResultOk
            || component->getBusCount(V::kAudio, V::kInput) < 1
            || component->getBusCount(V::kAudio, V::kOutput) < 1)
            return false;

        // A fixed-layout effect may decline the request but already be stereo.
        V::SpeakerArrangement in = V::SpeakerArr::kStereo, out = V::SpeakerArr::kStereo;
        processor->setBusArrangements(&in, 1, &out, 1);
        for (auto direction : {V::kInput, V::kOutput}) {
            V::SpeakerArrangement layout{};
            V::BusInfo bus{};
            if (processor->getBusArrangement(direction, 0, layout) != S::kResultOk
                || layout != V::SpeakerArr::kStereo
                || component->getBusInfo(V::kAudio, direction, 0, bus) != S::kResultOk
                || bus.busType != V::kMain || bus.channelCount != 2
                || component->activateBus(V::kAudio, direction, 0, true) != S::kResultOk)
                return false;
        }
        context.sampleRate = rate;
        V::ProcessSetup setup{V::kRealtime, V::kSample32, maxFrames, double(rate)};
        if (processor->setupProcessing(setup) != S::kResultOk
            || component->setActive(true) != S::kResultOk)
            return false;
        active = true;
        const auto result = processor->setProcessing(true);
        processing = result == S::kResultOk || result == S::kNotImplemented;
        return processing;
    }

    ~VstEffect() override
    {
        if (processing)
            processor->setProcessing(false);
        if (active)
            component->setActive(false);
        if (processor)
            processor->release();
        if (initialized)
            component->terminate();
        if (component)
            component->release();
    }
};
}

std::shared_ptr<MasterEffect> openVstEffect(const QString &path, int rate, QString &error)
{
    try {
        auto module = std::make_shared<Module>();
        if (module->load(path, error)) {
            const auto count = module->factory->countClasses();
            for (int index = 0; index < count; ++index) {
                S::PClassInfo info{};
                if (!module->isEffect(index, info))
                    continue;
                auto effect = std::make_shared<VstEffect>();
                if (effect->open(module, info, rate))
                    return effect;
            }
            error = text("No compatible stereo effect in this VST3",
                         "В VST3 нет совместимого стереоэффекта");
            return {};
        }
    } catch (...) {
        // A plug-in exception must not unwind through the UI event loop.
    }
    if (error.isEmpty())
        error = text("Cannot load the VST3 bundle", "Не удалось загрузить пакет VST3");
    return {};
}
}
