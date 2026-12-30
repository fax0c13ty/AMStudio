#pragma once

#include "core/Project.h"
#include <QObject>
#include <memory>

namespace am {
class AudioOutput : public QObject {
    Q_OBJECT
public:
    AudioOutput();
    ~AudioOutput() override;
    void updateProject(const Project &project, int pattern);
    void updateTransport(const TransportState &state);
    TransportState position() const;
    void preview(int channel, int pitch, int velocity);
    void previewFile(const QString &path);
    bool setExternalEffect(const QString &id, QString &error);
    float level(int insert, int side) const;
    float scope(int index) const;
signals:
    void status(const QString &message);
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
