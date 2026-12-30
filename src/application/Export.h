#pragma once

#include "core/Engine.h"
#include <QString>
#include <QThread>

namespace am {

struct ExportOptions {
    QString path; // .wav, .flac or .mp3
    int pattern = 0;
    bool song = false;
    bool overwrite = false;
    std::shared_ptr<MasterEffect> effect;

    static constexpr int SampleRate = 48000;
    qint64 frameCount(const Project &project) const;
};

// One offline bounce. Construct, start and destroy on the GUI thread so the
// independent plug-in instance is retained there until the worker has stopped.
// Cancel with requestInterruption(); read the result after finished().
class ExportJob final : public QThread {
    Q_OBJECT
public:
    ExportJob(const Project &project, ExportOptions options);
    ~ExportJob() override;
    static QString ffmpegPath();
    QString errorString() const { return error; }
    bool cancelled() const { return interrupted; }

signals:
    void progress(int percent);

private:
    void run() override;
    Project project;
    ExportOptions options;
    QString error;
    bool interrupted = false;
};
}
