#include "Inputs.h"
#include "application/Language.h"
#include "application/Session.h"

#include <QAudioDevice>
#include <QAudioSource>
#include <QDataStream>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMediaDevices>
#include <algorithm>

#ifdef Q_OS_MACOS
#include "core/SpscQueue.h"
#include <CoreMIDI/CoreMIDI.h>
#include <map>
#endif

namespace am {
struct Inputs::Midi {
    quint32 source = 0;
#ifdef Q_OS_MACOS
    MIDIClientRef client = 0;
    MIDIPortRef port = 0;
    QTimer timer;
    using Events = SpscQueue<quint32, 1024>;
    std::shared_ptr<Events> events = std::make_shared<Events>();
    struct Key {
        int pattern, channel;
        Note note;
        QElapsedTimer pressed;
    };
    std::map<int, Key> held;

    ~Midi()
    {
        if (port)
            MIDIPortDispose(port);
        if (client)
            MIDIClientDispose(client);
    }

    bool open(quint32 id)
    {
        if (MIDIClientCreate(CFSTR("AMStudio"), nullptr, nullptr, &client) != noErr)
            return false;
        // Only the bounded queue crosses the CoreMIDI thread boundary. Each
        // port owns a separate queue, so a retired port cannot feed a new one.
        const auto queue = events;
        auto receive = ^(const MIDIEventList *list, void *) {
            const MIDIEventPacket *packet = list->packet;
            for (UInt32 i = 0; i < list->numPackets; ++i) {
                // Universal MIDI Packet sizes in 32-bit words by message type.
                constexpr int lengths[] = {1, 1, 1, 2, 2, 4, 1, 1, 2, 2, 2, 3, 3, 4, 4, 4};
                for (UInt32 j = 0; j < packet->wordCount;) {
                    const auto word = packet->words[j];
                    const auto type = word >> 28;
                    const auto status = (word >> 20) & 15;
                    if (type == 2 && (status == 8 || status == 9))
                        queue->push(word);
                    j += lengths[type];
                }
                packet = MIDIEventPacketNext(packet);
            }
        };
        if (MIDIInputPortCreateWithProtocol(client, CFSTR("Notes"), kMIDIProtocol_1_0,
                                            &port, receive) != noErr
            || MIDIPortConnectSource(port, id, nullptr) != noErr)
            return false;
        source = id;
        return true;
    }

    void drain(Session &s)
    {
        quint32 word;
        // Leave time for transport updates even under a continuous MIDI flood.
        for (int i = 0; i < 64 && events->pop(word); ++i) {
            const int key = (word >> 8) & 0xfff;
            const int pitch = key & 127;
            const int velocity = word & 127;
            if (((word >> 20) & 15) == 9 && velocity) {
                held.erase(key);
                s.inputNote(pitch, velocity);
                const auto &lane = s.pattern().notes[s.currentChannel()];
                if (s.transport().playing && s.transport().recording && !lane.empty()
                    && lane.back().pitch == pitch && lane.back().velocity == velocity) {
                    auto &down = held[key];
                    down = {s.currentPattern(), s.currentChannel(), lane.back(), {}};
                    down.pressed.start();
                }
            } else if (auto entry = held.extract(key)) {
                const auto &down = entry.mapped();
                const double ticks = down.pressed.elapsed() * s.project().bpm * PPQ / 60000.;
                s.edit(text("MIDI gate", "Длина MIDI-ноты"), [&](Project &p) {
                    if (down.pattern >= int(p.patterns.size()))
                        return;
                    auto &pattern = p.patterns[down.pattern];
                    auto &lane = pattern.notes[down.channel];
                    auto note = std::find(lane.begin(), lane.end(), down.note);
                    if (note != lane.end())
                        note->duration = std::clamp(qRound(ticks), 1, pattern.steps * Step - note->start_tick);
                });
            }
        }
    }
#endif
};

QList<Inputs::Source> Inputs::sources() const
{
    QList<Source> result;
#ifdef Q_OS_MACOS
    const auto count = MIDIGetNumberOfSources();
    for (ItemCount i = 0; i < count; ++i) {
        const auto source = MIDIGetSource(i);
        CFStringRef name = nullptr;
        if (source && MIDIObjectGetStringProperty(source, kMIDIPropertyDisplayName, &name) == noErr && name) {
            result.append(Source{source, QString::fromCFString(name)});
            CFRelease(name);
        }
    }
#endif
    return result;
}

quint32 Inputs::selectedSource() const { return midi ? midi->source : 0; }

bool Inputs::selectSource(quint32 id)
{
    if (!id) {
        midi.reset();
        return true;
    }
#ifdef Q_OS_MACOS
    auto next = std::make_unique<Midi>();
    if (!next->open(id))
        return false;
    midi = std::move(next);
    connect(&session, &Session::transportChanged, &midi->timer, [this] {
        if (!session.transport().recording || !session.transport().playing)
            midi->held.clear();
    });
    connect(&midi->timer, &QTimer::timeout, this, [this] { midi->drain(session); });
    midi->timer.setTimerType(Qt::PreciseTimer);
    midi->timer.start(4);
    return true;
#else
    return false;
#endif
}

namespace {
constexpr int PlaylistEnd = 64 * Bar;
constexpr int MaxSeconds = 120;

QString saveWav(const QString &path, const QAudioFormat &format, const QByteArray &pcm)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        return file.errorString();
    QDataStream out(&file);
    out.setByteOrder(QDataStream::LittleEndian);
    out.writeRawData("RIFF", 4);
    out << quint32(36 + pcm.size());
    out.writeRawData("WAVEfmt ", 8);
    out << quint32(16) << quint16(1) << quint16(format.channelCount())
        << quint32(format.sampleRate()) << quint32(format.sampleRate() * format.bytesPerFrame())
        << quint16(format.bytesPerFrame()) << quint16(16);
    out.writeRawData("data", 4);
    out << quint32(pcm.size());
    if (out.status() != QDataStream::Ok || file.write(pcm) != pcm.size() || !file.flush()) {
        const auto error = file.errorString();
        file.remove();
        return error;
    }
    return {};
}
}

struct Inputs::Take {
    Take(const QString &path, int track, int start, int frames, const QAudioDevice &device, const QAudioFormat &format)
        : path(path), track(track), start(start), limit(format.bytesForFrames(frames)), source(device, format) {}

    QString path;
    int track, start, limit;
    QAudioSource source;
    QIODevice *stream = nullptr;
    QByteArray pcm;
    QElapsedTimer lastData;
};

Inputs::Inputs(Session &session, QObject *parent) : QObject(parent), session(session)
{
    connect(&poll, &QTimer::timeout, this, [this] { readAudio(false); });
}

Inputs::~Inputs() { cancelTake(); }

QString Inputs::startTake(const QString &path, int track)
{
    if (take || track < 0 || track >= TrackCount || session.project().clips.size() >= 8192)
        return text("Cannot add another clip.", "Невозможно добавить ещё один клип.");
    if (path.size() > 4096 || !path.endsWith(".wav", Qt::CaseInsensitive) || QFileInfo::exists(path))
        return text("Choose a new WAV file.", "Выберите новый файл WAV.");
    const auto device = QMediaDevices::defaultAudioInput();
    if (device.isNull())
        return text("No microphone found.", "Микрофон не найден.");
    QAudioFormat format;
    format.setSampleFormat(QAudioFormat::Int16);
    format.setSampleRate(device.preferredFormat().sampleRate());
    format.setChannelCount(1);
    if (!device.isFormatSupported(format))
        format.setChannelCount(2);
    if (!format.isValid() || format.sampleRate() > 192000 || !device.isFormatSupported(format))
        return text("The microphone does not support 16-bit PCM.", "Микрофон не поддерживает 16-битный PCM.");

    const int start = session.transport().tick;
    const double seconds = (PlaylistEnd - start) * 60. / (session.project().bpm * PPQ);
    if (seconds < 0.1)
        return text("Move the playhead earlier.", "Переместите курсор ближе к началу.");
    const int limit = int(std::min(seconds, double(MaxSeconds)) * format.sampleRate());
    take = std::make_unique<Take>(path, track, start, limit, device, format);
    take->stream = take->source.start();
    if (!take->stream) {
        cancelTake();
        return text("Cannot open the microphone.", "Не удалось открыть микрофон.");
    }
    take->lastData.start();
    poll.start(20);
    return {};
}

void Inputs::cancelTake()
{
    poll.stop();
    if (take) {
        take->source.stop();
        take.reset();
    }
}

void Inputs::stopTake() { readAudio(true); }

void Inputs::readAudio(bool stopping)
{
    if (!take)
        return;
    auto &t = *take;
    using State = decltype(t.source.state());
    using Error = decltype(t.source.error());
    if (t.source.state() == State::StoppedState || t.source.error() != Error::NoError
        || t.lastData.elapsed() > 3000) {
        cancelTake();
        emit takeFinished(text("Microphone interrupted.", "Связь с микрофоном прервана."));
        return;
    }
    const auto format = t.source.format();
    const auto chunk = t.stream->readAll();
    if (!chunk.isEmpty()) {
        t.lastData.restart();
        t.pcm.append(chunk.constData(), std::min(chunk.size(), t.limit - t.pcm.size()));
    }
    if (!stopping && t.pcm.size() < t.limit) {
        const int bytesPerSecond = format.bytesForFrames(format.sampleRate());
        emit progress(t.pcm.size() / bytesPerSecond, (t.limit + bytesPerSecond - 1) / bytesPerSecond);
        return;
    }

    poll.stop();
    auto done = std::move(take);
    t.source.stop();
    t.pcm.chop(t.pcm.size() % format.bytesPerFrame());
    if (t.pcm.isEmpty()) {
        emit takeFinished(text("No audio captured.", "Нет записанного звука."));
        return;
    }
    const auto error = saveWav(t.path, format, t.pcm);
    if (error.isEmpty()) {
        const double seconds = double(format.framesForBytes(t.pcm.size())) / format.sampleRate();
        const int duration = std::clamp(qRound(seconds * session.project().bpm * PPQ / 60.), 1, PlaylistEnd - t.start);
        session.edit(text("Record audio", "Записать аудио"), [&](Project &p) {
            p.clips.push_back({t.track, t.start, duration, 0, t.path.toStdString()});
            p.loopEnd = std::max(p.loopEnd, t.start + duration);
        });
        if (!session.transport().playing && !session.transport().song) {
            session.setSong(true);
            session.seek(t.start);
        }
        emit session.clipAdded(int(session.project().clips.size()) - 1);
    }
    emit takeFinished(error);
}
}
