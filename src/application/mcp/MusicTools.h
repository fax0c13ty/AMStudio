#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>

namespace am {
class Session;

class MusicTools final : public QObject {
    Q_OBJECT
public:
    explicit MusicTools(Session &session, QObject *parent = nullptr);
    static const QJsonArray &catalog();
    QJsonObject call(const QString &tool, const QJsonObject &arguments, QString &error);

signals:
    void editorRequested(const QString &editor);

private:
    Session &session;
    QString revision;
};
}
