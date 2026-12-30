#include "application/Session.h"
#include "application/AudioOutput.h"
#include "application/Language.h"
#include "application/ProjectFile.h"

#include <QElapsedTimer>
#include <QTimer>
#include <algorithm>
#include <cmath>

namespace am {

class EditCommand final : public QUndoCommand {
public:
    EditCommand(Session &session, Project next, const QString &label, QString key)
        : QUndoCommand(label), session(session), before(session.data), after(std::move(next)),
          key(std::move(key)) { age.start(); }

    void undo() override { session.apply(before); }
    void redo() override { session.apply(after); }
    int id() const override { return key.isEmpty() ? -1 : 1; }
    bool mergeWith(const QUndoCommand *command) override
    {
        auto *edit = dynamic_cast<const EditCommand *>(command);
        if (!edit || edit->key != key || age.elapsed() > 450)
            return false;
        after = edit->after;
        age.restart();
        return true;
    }
private:
    Session &session;
    Project before, after;
    QString key;
    QElapsedTimer age;
};

Session::Session(QObject *parent)
    : QObject(parent), data(makeProject(Preset::Empty)), audio(std::make_unique<AudioOutput>())
{
    undo.setUndoLimit(100);
    connect(audio.get(), &AudioOutput::status, this, &Session::status);
    audio->updateProject(data, 0);
    auto *clock = new QTimer(this);
    connect(clock, &QTimer::timeout, this, &Session::refresh);
    clock->setTimerType(Qt::PreciseTimer);
    clock->start(16);
}

Session::~Session() = default;

void Session::reset(Preset preset)
{
    replace(makeProject(preset), {});
}

void Session::replace(Project project, const QString &path)
{
    if (!plugin.isEmpty()) {
        QString error;
        setExternalEffect({}, error);
    }
    filename = path;
    undo.clear();
    patternIndex = 0;
    channelIndex = ChannelCount - 1;
    state = {};
    state.song = !project.clips.empty();
    data = std::move(project);
    audio->updateProject(data, 0);
    sync();
    emit changed();
    emit selectionChanged();
    emit projectReplaced();
}

bool Session::load(const QString &path, QString &error)
{
    Project next;
    if (!loadProject(next, path, error))
        return false;
    // A bundled lesson opens as an untitled copy, never as a writable resource.
    replace(std::move(next), path.startsWith(":/") ? QString{} : path);
    return true;
}

bool Session::save(const QString &path, QString &error)
{
    if (!saveProject(data, path, error))
        return false;
    filename = path;
    undo.setClean();
    emit changed();
    return true;
}

void Session::edit(const QString &label, const std::function<void(Project &)> &change,
                   const QString &mergeKey)
{
    Project next = data;
    change(next);
    if (next != data)
        undo.push(new EditCommand(*this, std::move(next), label, mergeKey));
}

void Session::apply(const Project &project)
{
    data = project;
    const int previous = patternIndex;
    patternIndex = std::min(patternIndex, int(data.patterns.size()) - 1);
    audio->updateProject(data, patternIndex);
    if (!state.song && state.tick >= pattern().steps * Step)
        seek(0);
    emit changed();
    if (previous != patternIndex)
        emit selectionChanged();
}

void Session::selectChannel(int index, bool openPiano)
{
    if (index < 0 || index >= ChannelCount)
        return;
    channelIndex = index;
    emit selectionChanged();
    if (openPiano)
        emit pianoRequested();
}

void Session::selectPattern(int index)
{
    if (index < 0 || index >= int(data.patterns.size()) || index == patternIndex)
        return;
    patternIndex = index;
    audio->updateProject(data, patternIndex);
    if (!state.song)
        seek(0);
    emit selectionChanged();
}

void Session::addPattern() { createPattern(false); }
void Session::duplicatePattern() { createPattern(true); }

void Session::createPattern(bool duplicate)
{
    int index = int(data.patterns.size());
    if (index >= 128) {
        emit status(text("Pattern limit reached (128).", "В проекте уже 128 паттернов."));
        return;
    }
    edit(duplicate ? text("Duplicate pattern", "Дублировать паттерн") : text("New pattern", "Новый паттерн"),
         [this, index, duplicate](Project &p) {
        auto next = duplicate ? pattern() : Pattern{};
        next.name = "Pattern " + std::to_string(index + 1);
        p.patterns.push_back(std::move(next));
    });
    selectPattern(index);
    if (duplicate && state.song)
        setSong(false);
}

void Session::setSteps(int steps)
{
    if (steps != 16 && steps != 32)
        return;
    edit("Pattern length", [&](Project &p) {
        auto &pat = p.patterns[patternIndex];
        pat.steps = steps;
        const int end = steps * Step;
        for (auto &notes : pat.notes) {
            std::erase_if(notes, [end](const Note &n) { return n.start_tick >= end; });
            for (auto &n : notes)
                n.duration = std::min(n.duration, end - n.start_tick);
        }
        for (auto &clip : p.clips)
            if (clip.audioPath.empty() && clip.pattern == patternIndex)
                clip.duration = std::min(end, 64 * Bar - clip.start_tick);
    });
}

void Session::setBpm(double value)
{
    if (std::isfinite(value))
        edit("BPM", [value](Project &p) {
            p.bpm = std::round(std::clamp(value, 20., 522.) * 100) / 100.;
        }, "tempo");
}

void Session::toggleStep(int channel, int step)
{
    if (channel < 0 || channel >= ChannelCount || step < 0 || step >= pattern().steps)
        return;
    const bool on = std::ranges::none_of(pattern().notes[channel], [step](const Note &n) {
        return n.start_tick == step * Step;
    });
    paintSteps(channel, step, step, on);
}

void Session::paintSteps(int channel, int first, int last, bool on)
{
    if (channel < 0 || channel >= ChannelCount || first < 0 || first > last || last >= pattern().steps)
        return;
    edit(on ? text("Draw steps", "Нарисовать шаги") : text("Erase steps", "Стереть шаги"), [&](Project &p) {
        auto &notes = p.patterns[patternIndex].notes[channel];
        if (!on) {
            std::erase_if(notes, [=](const Note &n) {
                return n.start_tick % Step == 0 && n.start_tick >= first * Step && n.start_tick <= last * Step;
            });
            return;
        }
        for (int step = first; step <= last; ++step)
            if (std::ranges::none_of(notes, [step](const Note &n) { return n.start_tick == step * Step; }))
                notes.push_back({60, step * Step, Step, 100});
    });
}

void Session::setStepVelocity(int step, int velocity)
{
    if (step < 0 || step >= pattern().steps)
        return;
    edit(text("Hit strength", "Сила удара"), [&](Project &p) {
        for (auto &note : p.patterns[patternIndex].notes[channelIndex])
            if (note.start_tick == step * Step)
                note.velocity = std::clamp(velocity, 1, 127);
    }, QString("velocity:%1:%2:%3").arg(patternIndex).arg(channelIndex).arg(step));
}

void Session::preview(int channel, int pitch, int velocity)
{
    if (channel >= 0 && channel < ChannelCount && pitch >= 0 && pitch <= 127)
        audio->preview(channel, pitch, std::clamp(velocity, 1, 127));
}

int Session::patternTick() const
{
    const int length = pattern().steps * Step;
    if (!state.song)
        return state.tick % length;
    // In song mode a pattern can start between bar lines.
    for (const auto &clip : data.clips) {
        const int offset = state.tick - clip.start_tick;
        if (clip.audioPath.empty() && clip.pattern == patternIndex && offset >= 0 && offset < clip.duration)
            return offset % length;
    }
    return -1;
}

void Session::fillBeat()
{
    const auto groove = makeProject(Preset::Beat).patterns.front();
    edit(text("Add drums", "Добавить ударные"), [&](Project &p) {
        auto &pat = p.patterns[patternIndex];
        for (int i = 0; i < ChannelCount - 1; ++i) {
            if (!pat.notes[i].empty())
                continue;
            for (int bar = 0; bar < pat.steps / 16; ++bar)
                for (auto note : groove.notes[i]) {
                    note.start_tick += bar * Bar;
                    pat.notes[i].push_back(note);
                }
        }
    });
}

bool Session::appendPattern()
{
    int start = 0;
    for (const auto &clip : data.clips)
        start = std::max(start, clip.start_tick + clip.duration);
    const int duration = pattern().steps * Step;
    if (start + duration > 64 * Bar || data.clips.size() >= 8192) {
        emit status(text("There is no room for another clip.", "В песне нет места для нового клипа."));
        return false;
    }
    edit(text("Add to song", "Добавить в песню"), [&](Project &p) {
        p.clips.push_back({0, start, duration, patternIndex, {}});
        p.loopStart = 0;
        p.loopEnd = start + duration;
    });
    state.song = true;
    seek(start);
    emit clipAdded(int(data.clips.size()) - 1);
    return true;
}

bool Session::setExternalEffect(const QString &id, QString &error)
{
    if (!audio->setExternalEffect(id, error))
        return false;
    plugin = id;
    emit changed();
    return true;
}

void Session::inputNote(int pitch, int velocity)
{
    if (pitch < 0 || pitch > 127)
        return;
    velocity = std::clamp(velocity, 1, 127);
    preview(channelIndex, pitch, velocity);
    if (!state.recording || !state.playing)
        return;
    const int local = patternTick();
    const int start = (((local < 0 ? state.tick : local) + Step / 2) / Step % pattern().steps) * Step;
    edit("Record note", [&](Project &p) {
        auto &notes = p.patterns[patternIndex].notes[channelIndex];
        std::erase_if(notes, [&](const Note &n) { return n.pitch == pitch && n.start_tick == start; });
        notes.push_back({pitch, start, Step, velocity});
    });
}

void Session::previewFile(const QString &path) { audio->previewFile(path); }
float Session::level(int insert, int side) const { return audio->level(insert, side); }
float Session::scope(int index) const { return audio->scope(index); }

void Session::sync()
{
    audio->updateTransport(state);
    emit transportChanged();
    emit frame();
}

void Session::refresh()
{
    if (state.playing) {
        const auto position = audio->position();
        state.tick = position.tick;
        if (!position.playing) {
            state.playing = false;
            emit transportChanged();
        }
    }
    emit frame();
}

void Session::playPause() { state.playing = !state.playing; sync(); }
void Session::stop()
{
    state.playing = state.recording = false;
    state.tick = state.song && state.loop ? data.loopStart : 0;
    sync();
}
void Session::seek(int tick)
{
    state.tick = std::clamp(tick, 0, (state.song ? 64 * Bar : pattern().steps * Step) - 1);
    sync();
}
void Session::setSong(bool song) { state.song = song; seek(song && state.loop ? data.loopStart : 0); }
void Session::setLoop(bool enabled) { state.loop = enabled; sync(); }
void Session::setRecording(bool enabled) { state.recording = enabled; sync(); }
void Session::setMetronome(bool enabled) { state.metronome = enabled; sync(); }
}
