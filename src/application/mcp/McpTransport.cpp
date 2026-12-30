#include "application/mcp/McpTransport.h"
#include "application/Language.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QTimer>
#include <cstdio>
#include <utility>
#ifdef Q_OS_UNIX
#include <cerrno>
#include <unistd.h>
#endif

namespace am {
namespace {
constexpr int MaxClients = 8;
constexpr int MaxRequest = 1024 * 1024;
constexpr int MaxPending = 8 * MaxRequest;
constexpr int RequestsPerTurn = 16;

QString directory()
{
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    return cache.isEmpty() ? QString() : cache + "/mcp";
}

bool privateDirectory(const QString &path)
{
    const QFileInfo folder(path);
    if (!folder.isDir() || folder.isSymLink()) return false;
#ifdef Q_OS_UNIX
    return folder.ownerId() == geteuid() && !folder.permission(QFile::ExeGroup)
        && !folder.permission(QFile::ExeOther);
#else
    return true;
#endif
}

QString address(qint64 pid)
{
#ifdef Q_OS_WIN
    return "AMStudio-mcp-" + QString::number(pid);
#else
    return directory() + "/" + QString::number(pid);
#endif
}

int bridgeError(const QString &message)
{
    std::fprintf(stderr, "AMStudio MCP: %s\n", qPrintable(message));
    return 1;
}
}

McpTransport::McpTransport(Handler callback, QObject *parent)
    : QObject(parent), handler(std::move(callback)), lock(directory() + "/server.lock"),
      server(new QLocalServer(this))
{
    lock.setStaleLockTime(0);
    server->setSocketOptions(QLocalServer::UserAccessOption);
    server->setMaxPendingConnections(MaxClients);
    connect(server, &QLocalServer::newConnection, this, &McpTransport::acceptClients);
}

McpTransport::~McpTransport()
{
    blockSignals(true);
    stop();
}

bool McpTransport::start(QString &error)
{
    error.clear();
    if (enabled()) return true;
    const QString path = directory();
    if (path.isEmpty() || !QDir().mkpath(QFileInfo(path).absolutePath())) {
        error = text("Cannot create the application cache directory.", "Не удалось создать папку кэша.");
        return false;
    }
    // On macOS socket permissions alone do not restrict access.
    if (!QFileInfo::exists(path))
        QDir().mkdir(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    if (!privateDirectory(path)) {
        error = text("A private MCP directory is required: %1", "Нужна папка с доступом только для владельца: %1").arg(path);
        return false;
    }
    if (!lock.tryLock()) {
        error = lock.error() == QLockFile::LockFailedError
            ? text("MCP is enabled in another AMStudio window.", "MCP уже включён в другом окне AMStudio.")
            : text("Cannot lock the MCP directory: %1", "Не удалось заблокировать папку MCP: %1").arg(path);
        return false;
    }
    const QString name = address(QCoreApplication::applicationPid());
    if (QFileInfo::exists(name) || QFileInfo(name).isSymLink())
        error = text("The MCP socket path is already in use.", "Адрес локального сервера уже занят.");
    else if (!server->listen(name))
        error = server->errorString();
    else {
        emit stateChanged();
        return true;
    }
    lock.unlock();
    return false;
}

void McpTransport::stop()
{
    if (!enabled()) return;
    server->close();
    for (auto *socket : std::exchange(clients, {})) {
        socket->abort();
        socket->deleteLater();
    }
    lock.unlock();
    emit stateChanged();
}

bool McpTransport::enabled() const { return server->isListening(); }
int McpTransport::connections() const { return int(clients.size()); }

void McpTransport::acceptClients()
{
    while (auto *socket = server->nextPendingConnection()) {
        if (clients.size() >= MaxClients) {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        clients.insert(socket);
        socket->setReadBufferSize(MaxRequest + 2);
        connect(socket, &QLocalSocket::disconnected, this, [this, socket] {
            socket->deleteLater();
            if (clients.remove(socket)) emit stateChanged();
        });

        // Yield between batches so a busy bridge cannot monopolise the GUI thread.
        auto *pump = new QTimer(socket);
        pump->setSingleShot(true);
        connect(socket, &QLocalSocket::readyRead, pump, [pump] {
            if (!pump->isActive()) pump->start();
        });
        connect(pump, &QTimer::timeout, this, [this, socket, pump, initialized = false]() mutable {
            for (int i = 0; i < RequestsPerTurn && clients.contains(socket); ++i) {
                if (!socket->canReadLine()) {
                    if (socket->bytesAvailable() > MaxRequest &&
                        (socket->bytesAvailable() > MaxRequest + 1 ||
                         !socket->peek(MaxRequest + 1).endsWith('\r')))
                        socket->abort();
                    return;
                }
                QByteArray line = socket->readLine();
                line.chop(1);
                if (line.endsWith('\r')) line.chop(1);
                if (line.size() > MaxRequest) {
                    socket->abort();
                    return;
                }
                // A raw NUL cannot occur in JSON. Use it to drain replies on stdin EOF.
                if (line.size() == 1 && line.front() == '\0') {
                    socket->disconnectFromServer();
                    return;
                }
                QByteArray reply = handler(line, initialized);
                if (reply.isEmpty()) continue;
                reply.append('\n');
                if (socket->bytesToWrite() + reply.size() > MaxPending ||
                    socket->write(reply) != reply.size()) {
                    socket->abort();
                    return;
                }
            }
            if (clients.contains(socket) && socket->bytesAvailable()) pump->start();
        });
        pump->start();
        emit stateChanged();
    }
}

int runMcpBridge()
{
#ifdef Q_OS_UNIX
    QLockFile lock(directory() + "/server.lock");
    qint64 pid = 0;
    if (!privateDirectory(directory()) || !lock.getLockInfo(&pid, nullptr, nullptr) || pid <= 0)
        return bridgeError("Enable MCP in a running AMStudio instance first.");
    QLocalSocket socket;
    socket.setReadBufferSize(MaxPending);
    socket.connectToServer(address(pid));
    if (!socket.waitForConnected(2000)) return bridgeError(socket.errorString());

    QSocketNotifier input(STDIN_FILENO, QSocketNotifier::Read);
    QSocketNotifier output(STDOUT_FILENO, QSocketNotifier::Write);
    output.setEnabled(false);
    QByteArray pending;
    bool eof = false, partial = false;
    QObject::connect(&input, &QSocketNotifier::activated, &socket, [&] {
        char data[16384];
        const auto count = ::read(STDIN_FILENO, data, sizeof(data));
        if (count < 0) {
            if (errno != EINTR && errno != EAGAIN)
                QCoreApplication::exit(bridgeError("Cannot read stdin."));
            return;
        }
        if (count == 0) {
            eof = true;
            input.setEnabled(false);
            socket.write(partial ? "\n\0\n" : "\0\n", partial ? 3 : 2);
            return;
        }
        partial = data[count - 1] != '\n';
        if (socket.write(data, count) != count)
            QCoreApplication::exit(bridgeError(socket.errorString()));
        if (socket.bytesToWrite() >= MaxRequest) input.setEnabled(false);
    });
    QObject::connect(&socket, &QLocalSocket::bytesWritten, &input, [&] {
        if (!eof && socket.bytesToWrite() < MaxRequest) input.setEnabled(true);
    });
    QObject::connect(&socket, &QLocalSocket::readyRead, &output, [&] {
        pending += socket.readAll();
        if (pending.size() > MaxPending)
            QCoreApplication::exit(bridgeError("Too much pending stdout data."));
        else
            output.setEnabled(true);
    });
    QObject::connect(&output, &QSocketNotifier::activated, &socket, [&] {
        const auto count = ::write(STDOUT_FILENO, pending.constData(),
                                   qMin<qsizetype>(pending.size(), 4096));
        if (count < 0) {
            if (errno != EINTR && errno != EAGAIN)
                QCoreApplication::exit(bridgeError("Cannot write stdout."));
            return;
        }
        pending.remove(0, count);
        if (pending.isEmpty()) {
            output.setEnabled(false);
            if (socket.state() == QLocalSocket::UnconnectedState) QCoreApplication::quit();
        }
    });
    QObject::connect(&socket, &QLocalSocket::disconnected, &input, [&] {
        input.setEnabled(false);
        if (pending.isEmpty()) QCoreApplication::quit();
        else QTimer::singleShot(2000, &output, [] {
            QCoreApplication::exit(bridgeError("Timed out draining stdout."));
        });
    });
    return QCoreApplication::exec();
#else
    return bridgeError("The stdio bridge requires a Unix platform.");
#endif
}
}
