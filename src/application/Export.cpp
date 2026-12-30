#include "Export.h"
#include "application/Language.h"

#include <QAudioBuffer>
#include <QAudioDecoder>
#include <QDataStream>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iterator>

namespace am {
namespace {
constexpr int Rate = ExportOptions::SampleRate;
constexpr int BytesPerFrame = 2 * sizeof(qint16);
constexpr int StallTimeout = 30000;

Engine::Sample decode(const QString &path, size_t available)
{
    QAudioFormat format;
    format.setSampleRate(Rate);
    format.setChannelCount(2);
    format.setSampleFormat(QAudioFormat::Float);

    auto audio = std::make_shared<std::vector<float>>();
    QEventLoop loop;
    QAudioDecoder decoder;
    QTimer poll;
    QElapsedTimer lastBuffer;
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
        if (QThread::currentThread()->isInterruptionRequested() || lastBuffer.hasExpired(StallTimeout))
            loop.exit(1);
    });
    QObject::connect(&decoder, &QAudioDecoder::bufferReady, &loop, [&] {
        const auto buffer = decoder.read();
        const auto actual = buffer.format();
        if (!buffer.isValid() || actual.sampleRate() != Rate || actual.channelCount() != 2
            || actual.sampleFormat() != QAudioFormat::Float
            || audio->size() + buffer.sampleCount() > available) {
            loop.exit(1);
            return;
        }
        const auto *data = buffer.constData<float>();
        std::transform(data, data + buffer.sampleCount(), std::back_inserter(*audio),
                       [](float value) { return std::isfinite(value) ? value : 0.f; });
        lastBuffer.restart();
    });
    QObject::connect(&decoder, &QAudioDecoder::finished, &loop, &QEventLoop::quit);
    QObject::connect(&decoder, qOverload<QAudioDecoder::Error>(&QAudioDecoder::error),
                     &loop, [&] { loop.exit(1); });
    QTimer::singleShot(0, &loop, [&] {
        decoder.setSource(QUrl::fromLocalFile(path));
        decoder.setAudioFormat(format);
        decoder.start();
    });
    lastBuffer.start();
    poll.start(50);
    if (loop.exec() || audio->empty())
        return {};
    return audio;
}

void writeHeader(QFile &file, quint32 bytes)
{
    QDataStream out(&file);
    out.setByteOrder(QDataStream::LittleEndian);
    out.writeRawData("RIFF", 4);
    out << quint32(bytes + 36);
    out.writeRawData("WAVEfmt ", 8);
    out << quint32(16) << quint16(1) << quint16(2) << quint32(Rate)
        << quint32(Rate * BytesPerFrame) << quint16(BytesPerFrame) << quint16(16);
    out.writeRawData("data", 4);
    out << bytes;
}
}

qint64 ExportOptions::frameCount(const Project &project) const
{
    if (!std::isfinite(project.bpm) || project.bpm < 20 || project.bpm > 522)
        return 0;
    qint64 ticks = 0;
    if (song && !project.clips.empty()) {
        for (const auto &clip : project.clips)
            ticks = std::max(ticks, qint64(clip.start_tick) + clip.duration);
        for (const auto &clip : project.automation)
            ticks = std::max(ticks, qint64(clip.start_tick) + clip.duration);
    } else if (!song && pattern >= 0 && pattern < int(project.patterns.size())) {
        ticks = qint64(project.patterns[pattern].steps) * Step;
    }
    if (ticks <= 0 || ticks > 64 * Bar)
        return 0;
    return std::llround(ticks * 60. * SampleRate / (project.bpm * PPQ));
}

ExportJob::ExportJob(const Project &project, ExportOptions options)
    : project(project), options(std::move(options)) {}

ExportJob::~ExportJob()
{
    requestInterruption();
    wait();
}

QString ExportJob::ffmpegPath()
{
    auto path = QStandardPaths::findExecutable("ffmpeg");
#ifdef Q_OS_MACOS
    if (path.isEmpty())
        path = QStandardPaths::findExecutable("ffmpeg", {"/opt/homebrew/bin", "/usr/local/bin"});
#endif
    return path;
}

void ExportJob::run()
{
    const QFileInfo target(options.path);
    const auto format = target.suffix().toLower();
    if (format != "wav" && format != "flac" && format != "mp3") {
        error = text("Choose WAV, FLAC or MP3.", "Выберите WAV, FLAC или MP3.");
        return;
    }
    if (!options.overwrite && (target.exists() || target.isSymLink())) {
        error = text("This file already exists.", "Этот файл уже существует.");
        return;
    }
    const auto total = options.frameCount(project);
    if (!total) {
        error = options.song ? text("Add a clip to the playlist first.", "Сначала добавьте клип в плейлист.")
                             : text("Check the pattern and tempo.", "Проверьте паттерн и темп.");
        return;
    }

    Engine::Samples samples;
    const auto solo = [](const auto &item) { return item.solo; };
    const bool channelSolo = std::ranges::any_of(project.channels, solo);
    auto collect = [&](int index) {
        if (index < 0 || index >= int(project.patterns.size()))
            return;
        for (int i = 0; i < ChannelCount; ++i) {
            const auto &channel = project.channels[i];
            if (!channel.mute && (!channelSolo || channel.solo) && !channel.samplePath.empty()
                && !project.patterns[index].notes[i].empty())
                samples.try_emplace(channel.samplePath);
        }
    };
    if (options.song) {
        const bool trackSolo = std::ranges::any_of(project.tracks, solo);
        for (const auto &clip : project.clips) {
            if (clip.track < 0 || clip.track >= TrackCount)
                continue;
            const auto &track = project.tracks[clip.track];
            if (track.mute || (trackSolo && !track.solo))
                continue;
            if (clip.audioPath.empty())
                collect(clip.pattern);
            else
                samples.try_emplace(clip.audioPath);
        }
    } else {
        collect(options.pattern);
    }
    auto stopping = [&] {
        interrupted = isInterruptionRequested();
        return interrupted;
    };
    emit progress(0);
    size_t available = 256 * 1024 * 1024 / sizeof(float);
    int decoded = 0;
    for (auto &[path, sample] : samples) {
        if (stopping())
            return;
        const auto name = QString::fromStdString(path);
        if (!QFileInfo(name).isFile()) {
            error = text("Missing audio file: %1", "Аудиофайл не найден: %1").arg(name);
            return;
        }
        sample = decode(name, available);
        if (stopping())
            return;
        if (!sample) {
            error = text("Cannot read this audio or the 256 MiB sample limit was reached: %1",
                         "Не удалось прочитать аудио или превышен лимит сэмплов 256 МиБ: %1").arg(name);
            return;
        }
        available -= sample->size();
        emit progress(int(10 * ++decoded / samples.size()));
    }

    // Stage on the destination volume. The encoder never writes to the user's file.
    QTemporaryDir stage(target.absolutePath() + "/.amstudio-XXXXXX");
    if (!stage.isValid()) {
        error = stage.errorString();
        return;
    }
    QFile file(stage.filePath("mix." + format));
    QProcess encoder;
    QIODevice *output = &file;
    if (format == "wav") {
        if (!file.open(QIODevice::WriteOnly)) {
            error = file.errorString();
            return;
        }
        writeHeader(file, quint32(total * BytesPerFrame));
    } else {
        const auto ffmpeg = ffmpegPath();
        if (ffmpeg.isEmpty()) {
            error = text("Install FFmpeg or choose WAV.", "Установите FFmpeg или выберите WAV.");
            return;
        }
        QStringList args{"-nostdin", "-loglevel", "error", "-f", "s16le", "-ar",
                         QString::number(Rate), "-ac", "2", "-i", "pipe:0"};
        if (format == "mp3")
            args << "-c:a" << "libmp3lame" << "-b:a" << "320k";
        encoder.start(ffmpeg, args << file.fileName());
        if (!encoder.waitForStarted()) {
            error = encoder.errorString();
            return;
        }
        output = &encoder;
    }

    Engine engine(Rate);
    engine.updateProject(project, options.pattern, samples);
    engine.setMasterEffect(options.effect);
    engine.updateTransport({.playing = true, .loop = false, .song = options.song});
    const int initial = samples.empty() ? 0 : 10;
    int percent = initial;
    QElapsedTimer stall;
    stall.start();
    qint64 done = 0;
    while (done < total && !stopping()) {
        // Apply back pressure instead of queuing an entire song in QProcess.
        if (output == &encoder && encoder.bytesToWrite() > 64 * 1024) {
            if (encoder.waitForBytesWritten(50))
                stall.restart();
            else if (encoder.state() == QProcess::NotRunning || stall.hasExpired(StallTimeout))
                break;
            continue;
        }
        const int frames = int(std::min<qint64>(512, total - done));
        float stereo[1024];
        qint16 pcm[1024];
        engine.render(stereo, frames);
        for (int i = 0; i < frames * 2; ++i) {
            const float value = std::isfinite(stereo[i]) ? std::clamp(stereo[i], -1.f, 1.f) : 0.f;
            pcm[i] = qToLittleEndian(qint16(std::lround(value * 32767)));
        }
        const int bytes = frames * BytesPerFrame;
        if (output->write(reinterpret_cast<const char *>(pcm), bytes) != bytes) {
            error = output->errorString();
            break;
        }
        done += frames;
        const int next = initial + int((99 - initial) * done / total);
        if (next != percent) {
            percent = next;
            emit progress(percent);
        }
    }
    if (output == &encoder) {
        encoder.closeWriteChannel();
        stall.restart();
        while (encoder.state() != QProcess::NotRunning) {
            if (stopping() || done != total || stall.hasExpired(StallTimeout)) {
                encoder.kill();
                encoder.waitForFinished();
                break;
            }
            encoder.waitForFinished(50);
        }
        if (encoder.exitStatus() != QProcess::NormalExit || encoder.exitCode() != 0
            || done != total || file.size() <= 0)
            error = text("FFmpeg could not encode the mix. %1", "Ошибка кодирования FFmpeg. %1")
                        .arg(QString::fromUtf8(encoder.readAllStandardError()).trimmed());
    } else {
        if (!file.flush() || file.size() != 44 + total * BytesPerFrame)
            error = file.errorString();
        file.close();
    }
    if (stopping()) {
        error.clear();
        return;
    }
    if (!error.isEmpty())
        return;

    if (options.overwrite) {
        std::error_code ec;
        std::filesystem::rename(file.filesystemFileName(), target.filesystemAbsoluteFilePath(), ec);
        if (ec)
            error = QString::fromStdString(ec.message());
    } else if (!file.rename(target.absoluteFilePath())) {
        error = file.errorString();
    }
    if (error.isEmpty())
        emit progress(100);
}
}
