#pragma once

#include "core/Project.h"
#include <QObject>
#include <QUndoStack>
#include <functional>
#include <memory>

namespace am {
class AudioOutput;
class EditCommand;

class Session final : public QObject {
    Q_OBJECT
public:
    explicit Session(QObject *parent = nullptr);
    ~Session() override;
    const Project &project() const { return data; }
    const Pattern &pattern() const { return data.patterns[patternIndex]; }
    int currentPattern() const { return patternIndex; }
    int currentChannel() const { return channelIndex; }
    int patternTick() const;
    const TransportState &transport() const { return state; }
    QUndoStack *history() { return &undo; }
    QString path() const { return filename; }
    void reset(Preset preset);
    bool load(const QString &path, QString &error);
    bool save(const QString &path, QString &error);
    void edit(const QString &label, const std::function<void(Project &)> &change,
              const QString &mergeKey = {});
    void selectChannel(int index, bool openPiano = false);
    void selectPattern(int index);
    void addPattern();
    void duplicatePattern();
    void setSteps(int steps);
    void setBpm(double value);
    void toggleStep(int channel, int step);
    void paintSteps(int channel, int first, int last, bool on);
    void setStepVelocity(int step, int velocity);
    void fillBeat();
    bool appendPattern();
    void preview(int channel, int pitch = 60, int velocity = 100);
    void inputNote(int pitch, int velocity = 100);
    void requestPlugin() { emit pluginRequested(); }
    QString externalEffect() const { return plugin; }
    bool setExternalEffect(const QString &id, QString &error);
    void previewFile(const QString &path);
    void playPause();
    void stop();
    void seek(int tick);
    void setSong(bool song);
    void setLoop(bool enabled);
    void setRecording(bool enabled);
    void setMetronome(bool enabled);
    float level(int insert, int side) const;
    float scope(int index) const; // 0..63
signals:
    void changed();
    void selectionChanged();
    void transportChanged();
    void frame();
    void pianoRequested();
    void pluginRequested();
    void projectReplaced();
    void clipAdded(int index);
    void status(const QString &message);

private:
    friend class EditCommand;
    void replace(Project project, const QString &path);
    void createPattern(bool duplicate);
    void apply(const Project &project);
    void sync();
    void refresh();
    Project data;
    TransportState state;
    int patternIndex = 0, channelIndex = 0;
    QString filename, plugin;
    QUndoStack undo;
    std::unique_ptr<AudioOutput> audio;
};
}
