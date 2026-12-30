#pragma once

#include <QByteArray>
#include <QLockFile>
#include <QObject>
#include <QSet>
#include <functional>

class QLocalServer;
class QLocalSocket;

namespace am {
class McpTransport final : public QObject {
    Q_OBJECT
public:
    using Handler = std::function<QByteArray(const QByteArray &, bool &)>;
    explicit McpTransport(Handler handler, QObject *parent = nullptr);
    ~McpTransport() override;
    bool start(QString &error);
    void stop();
    bool enabled() const;
    int connections() const;
signals:
    void stateChanged();

private:
    void acceptClients();
    Handler handler;
    QLockFile lock;
    QLocalServer *server;
    QSet<QLocalSocket *> clients;
};

int runMcpBridge();
}
