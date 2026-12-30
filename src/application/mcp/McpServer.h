#pragma once

#include "application/mcp/McpTransport.h"
#include "application/mcp/MusicTools.h"

namespace am {
class McpServer final : public QObject {
    Q_OBJECT
public:
    McpServer(Session &session, std::function<bool()> busy, QObject *parent);
    static QString guide();
    McpTransport transport;

signals:
    void editorRequested(const QString &editor);

private:
    QByteArray dispatch(const QByteArray &line, bool &initialized);
    MusicTools music;
    std::function<bool()> busy;
};
}
