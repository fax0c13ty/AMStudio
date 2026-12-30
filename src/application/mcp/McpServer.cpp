#include "application/mcp/McpServer.h"
#include "application/Session.h"

#include <QFile>
#include <QJsonDocument>
#include <utility>

namespace am {
namespace {
using Object = QJsonObject;
using Array = QJsonArray;
const QString guideUri = "amstudio://guide";
const QStringList versions{"2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};
}

McpServer::McpServer(Session &s, std::function<bool()> blocked, QObject *parent)
    : QObject(parent), transport([this](const QByteArray &line, bool &ready) { return dispatch(line, ready); }),
      music(s), busy(std::move(blocked))
{
    connect(&music, &MusicTools::editorRequested, this, &McpServer::editorRequested);
    connect(&s, &Session::projectReplaced, &transport, &McpTransport::stop);
}

QString McpServer::guide()
{
    QFile file(":/docs/MCP.md");
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString{};
}

QByteArray McpServer::dispatch(const QByteArray &line, bool &initialized)
{
    QJsonParseError parse;
    const auto doc = QJsonDocument::fromJson(line, &parse);
    const auto request = doc.object();
    const auto id = request.value("id");
    const auto method = request.value("method").toString();
    const auto params = request.value("params").toObject();
    const auto reply = [&](const Object &result, bool failure = false) {
        const Object response{{"jsonrpc", "2.0"}, {"id", id.isString() || id.isDouble() ? id : QJsonValue{}},
                              {failure ? "error" : "result", result}};
        return QJsonDocument(response).toJson(QJsonDocument::Compact);
    };
    const auto fail = [&](int code, const QString &reason) {
        return reply({{"code", code}, {"message", reason}}, true);
    };
    if (parse.error)
        return fail(-32700, "Parse error");
    if (request["jsonrpc"] != "2.0" || method.isEmpty() || (!id.isUndefined() && !id.isString() && !id.isDouble()))
        return fail(-32600, "Invalid request");
    if (id.isUndefined())
        return {}; // Never execute a tool or answer a notification.
    if (request.contains("params") && !request["params"].isObject())
        return fail(-32602, "Expected object params");
    if (method == "ping")
        return reply({});
    if (method == "initialize") {
        if (initialized)
            return fail(-32600, "Already initialized");
        const auto version = params["protocolVersion"].toString();
        if (version.isEmpty() || !params["capabilities"].isObject() || !params["clientInfo"].isObject())
            return fail(-32602, "Expected protocolVersion, capabilities and clientInfo");
        initialized = true;
        return reply({{"protocolVersion", versions.contains(version) ? version : versions.first()},
                      {"serverInfo", Object{{"name", "AMStudio"}, {"version", AMSTUDIO_VERSION}}},
                      {"capabilities", Object{{"tools", Object{}}, {"resources", Object{}}}},
                      {"instructions", "Read amstudio://guide and get_project before composing. Use apply_music "
                       "with its revision, preserve unrelated lanes, and only start playback when asked."}});
    }
    if (!initialized)
        return fail(-32002, "Initialize first");
    if (method == "tools/list")
        return reply({{"tools", MusicTools::catalog()}});
    if (method == "resources/list")
        return reply({{"resources", Array{Object{{"uri", guideUri}, {"name", "AMStudio composition guide"},
                                                 {"mimeType", "text/markdown"}}}}});
    if (method == "resources/templates/list")
        return reply({{"resourceTemplates", Array{}}});
    if (method == "resources/read") {
        if (params["uri"] != guideUri)
            return fail(-32002, "Resource not found");
        return reply({{"contents", Array{Object{{"uri", guideUri}, {"mimeType", "text/markdown"}, {"text", guide()}}}}});
    }
    if (method != "tools/call")
        return fail(-32601, "Method not found");
    const QString tool = params["name"].toString();
    if (tool.isEmpty() || (params.contains("arguments") && !params["arguments"].isObject()))
        return fail(-32602, "Expected tool name and object arguments");
    QString error;
    Object result;
    if (busy())
        error = "AMStudio is busy. Finish the current dialog or gesture first.";
    else
        result = music.call(tool, params["arguments"].toObject(), error);
    if (!error.isEmpty())
        return reply({{"isError", true}, {"content", Array{Object{{"type", "text"}, {"text", error}}}}});
    const auto json = QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact));
    return reply({{"isError", false}, {"content", Array{Object{{"type", "text"}, {"text", json}}}},
                  {"structuredContent", result}});
}
}
