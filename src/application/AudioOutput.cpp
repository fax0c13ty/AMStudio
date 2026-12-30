#include "AudioOutput.h"
#include "application/Language.h"
#include "application/PluginHost.h"
#include "core/Engine.h"
#include <QAudioBuffer>
#include <QAudioDecoder>
#include <QAudioDevice>
#include <QAudioSink>
#include <QElapsedTimer>
#include <QIODevice>
#include <QMediaDevices>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <algorithm>
#include <cmath>
#include <iterator>
#include <unordered_set>

namespace am {
namespace {
QAudioFormat stereoFormat(const QAudioDevice &device)
{
    QAudioFormat format;
    const auto rate = device.isNull() ? 0 : device.preferredFormat().sampleRate();
    format.setSampleRate(rate > 0 ? rate : 48000);
    format.setChannelCount(2);
    format.setSampleFormat(QAudioFormat::Float);
    return format;
}
}

struct AudioOutput::Impl final : QThread {
    AudioOutput &owner;
    const QAudioDevice device = qEnvironmentVariableIsSet("AMSTUDIO_SILENT")
                              ? QAudioDevice{} : QMediaDevices::defaultAudioOutput();
    const QAudioFormat format = stereoFormat(device);
    Engine engine{format.sampleRate()};

    explicit Impl(AudioOutput &owner) : owner(owner) { start(); }
    ~Impl() override {
        requestInterruption();
        quit();
        wait();
    }

    void run() override
    {
        auto output = format;
        if (!device.isNull() && !device.isFormatSupported(output))
            output.setSampleFormat(QAudioFormat::Int16);
        std::unique_ptr<QAudioSink> sink;
        QIODevice *stream = nullptr;
        if (!device.isNull() && device.isFormatSupported(output)) {
            sink = std::make_unique<QAudioSink>(device, output);
            sink->setBufferSize(output.bytesForDuration(30000));
            stream = sink->start();
        }
        QElapsedTimer clock;
        clock.start();
        qint64 rendered = 0;
        QTimer timer;
        timer.setTimerType(Qt::PreciseTimer);
        connect(&timer, &QTimer::timeout, &timer, [&] {
            if (isInterruptionRequested()) {
                quit();
                return;
            }
            using State = decltype(sink->state());
            if (stream && sink->state() == State::StoppedState)
                stream = nullptr;
            // With no usable device, advance the same renderer against wall time.
            const auto due = clock.elapsed() * output.sampleRate() / 1000;
            int remaining = stream ? output.framesForBytes(sink->bytesFree())
                                   : int(std::clamp<qint64>(due - rendered, 0, output.sampleRate() / 4));
            rendered = due;
            while (remaining > 0) {
                const int frames = std::min(remaining, 512);
                float buffer[1024];
                engine.render(buffer, frames);
                remaining -= frames;
                if (!stream)
                    continue;
                qint16 pcm[1024];
                const char *data = reinterpret_cast<const char *>(buffer);
                if (output.sampleFormat() == QAudioFormat::Int16) {
                    for (int i = 0; i < frames * 2; ++i)
                        pcm[i] = qint16(buffer[i] * 32767);
                    data = reinterpret_cast<const char *>(pcm);
                }
                if (stream->write(data, output.bytesForFrames(frames)) < 0)
                    stream = nullptr;
            }
        });
        timer.start(5);
        exec();
        if (sink)
            sink->stop();
    }

    // Decoder and project operations stay on the UI thread. Decode one file at
    // a time, preferring auditions, and only retain samples still in use.
    Project project;
    int pattern = 0;
    Engine::Samples samples;
    std::string audition;
    bool decoding = false;

    void refresh()
    {
        std::unordered_set<std::string> paths;
        for (const auto &channel : project.channels)
            if (!channel.samplePath.empty())
                paths.insert(channel.samplePath);
        for (const auto &clip : project.clips)
            if (!clip.audioPath.empty())
                paths.insert(clip.audioPath);
        if (!audition.empty())
            paths.insert(audition);
        std::erase_if(samples, [&](const auto &entry) { return !paths.contains(entry.first); });
        engine.updateProject(project, pattern, samples);
        if (decoding)
            return;
        auto path = audition;
        if (path.empty() || samples.contains(path)) {
            auto missing = std::find_if(paths.begin(), paths.end(),
                                        [&](const auto &p) { return !samples.contains(p); });
            if (missing == paths.end())
                return;
            path = *missing;
        }
        decoding = true;
        auto *decoder = new QAudioDecoder(this);
        const auto name = QString::fromStdString(path);
        auto audio = std::make_shared<std::vector<float>>();
        auto finish = [this, decoder, path, name, audio](bool ok) {
            decoder->disconnect(this);
            decoder->deleteLater();
            decoding = false;
            if (ok && !audio->empty()) {
                samples[path] = audio;
                if (path == audition)
                    engine.previewFile(audio);
            } else {
                samples[path] = {};
                emit owner.status(text("Cannot decode audio or cache is full: %1",
                                       "Не удалось прочитать аудио или кэш заполнен: %1").arg(name));
            }
            QTimer::singleShot(0, this, [this] { refresh(); });
        };
        constexpr size_t maxSamples = 256 * 1024 * 1024 / sizeof(float);
        size_t available = maxSamples;
        for (const auto &entry : samples)
            if (entry.second)
                available -= entry.second->size();
        connect(decoder, &QAudioDecoder::bufferReady, this, [this, decoder, audio, available, finish] {
            const auto buffer = decoder->read();
            const auto actual = buffer.format();
            if (!buffer.isValid() || actual.sampleRate() != format.sampleRate()
                || actual.sampleFormat() != QAudioFormat::Float || actual.channelCount() != 2
                || audio->size() + buffer.sampleCount() > available) {
                finish(false);
                return;
            }
            const auto *data = buffer.constData<float>();
            std::transform(data, data + buffer.sampleCount(), std::back_inserter(*audio),
                           [](float value) { return std::isfinite(value) ? value : 0.f; });
        });
        connect(decoder, &QAudioDecoder::finished, this, [finish] { finish(true); });
        connect(decoder, qOverload<QAudioDecoder::Error>(&QAudioDecoder::error), this,
                [finish](QAudioDecoder::Error) { finish(false); });
        decoder->setSource(QUrl::fromLocalFile(name));
        decoder->setAudioFormat(format);
        decoder->start();
    }
};

AudioOutput::AudioOutput() : impl(std::make_unique<Impl>(*this)) {}
AudioOutput::~AudioOutput() = default;

bool AudioOutput::setExternalEffect(const QString &id, QString &error)
{
    std::shared_ptr<MasterEffect> effect;
    if (!id.isEmpty()) {
        effect = PluginHost::create(id, impl->format.sampleRate(), error);
        if (!effect)
            return false;
    }
    impl->engine.setMasterEffect(std::move(effect));
    return true;
}

void AudioOutput::updateProject(const Project &project, int pattern)
{
    impl->project = project;
    impl->pattern = pattern;
    impl->refresh();
}

void AudioOutput::updateTransport(const TransportState &state)
{
    if (!state.playing && !impl->audition.empty())
        previewFile({});
    impl->engine.updateTransport(state);
}

TransportState AudioOutput::position() const { return impl->engine.position(); }
void AudioOutput::preview(int channel, int pitch, int velocity) { impl->engine.preview(channel, pitch, velocity); }

void AudioOutput::previewFile(const QString &path)
{
    impl->audition = path.toStdString();
    const auto it = impl->samples.find(impl->audition);
    impl->engine.previewFile(it == impl->samples.end() ? nullptr : it->second);
    impl->refresh();
}

float AudioOutput::level(int insert, int side) const { return impl->engine.level(insert, side); }
float AudioOutput::scope(int index) const { return impl->engine.scope(index); }
}
