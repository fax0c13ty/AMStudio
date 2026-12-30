#pragma once

#include <QObject>
#include <QList>
#include <QTimer>
#include <memory>

namespace am {
class Session;

class Inputs final : public QObject {
    Q_OBJECT
public:
    explicit Inputs(Session &session, QObject *parent = nullptr);
    ~Inputs() override;

    struct Source { quint32 id; QString name; };
    QList<Source> sources() const;
    quint32 selectedSource() const;
    bool selectSource(quint32 id); // Zero disconnects.

    // The caller requests microphone permission and cancels on dialog close.
    QString startTake(const QString &path, int track);
    void stopTake();
    void cancelTake();
signals:
    void progress(int seconds, int limit);
    void takeFinished(const QString &error);

private:
    struct Midi;
    struct Take;
    Session &session;
    std::unique_ptr<Midi> midi;
    std::unique_ptr<Take> take;
    QTimer poll;
    void readAudio(bool stopping);
};
}
