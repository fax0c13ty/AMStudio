#include "application/Export.h"
#include "application/ProjectFile.h"
#include "application/mcp/McpServer.h"
#include "ui/EasyWorkspace.h"
#include "ui/MainWindow.h"
#include "ui/theme/Theme.h"

#include <QApplication>
#include <QDialog>
#include <QJsonDocument>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <string_view>

using namespace am;

class McpTests : public QObject {
    Q_OBJECT
    QTemporaryDir temp;

private slots:
    void initTestCase()
    {
        QVERIFY(temp.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temp.path());
        theme::install(*qApp);
        theme::setRussian(true);
    }

    void atomicEdits()
    {
        Session s;
        s.reset(Preset::Beat);
        MusicTools music(s);
        QString error;
        const auto before = s.project();
        auto rev = music.call("get_project", {}, error)["revision"].toString();
        QVERIFY(!rev.isEmpty());
        for (const auto json : {
                 R"({"bpm":88,"patterns":[{"pattern":1,"lanes":[{"channel":2,"steps":[17]}]}]})",
                 R"({"clips":[{"track":1,"bar":64,"pattern":1,"repeat":2}]})",
                 R"({"instruments":[{"channel":0,"mute":true}]})",
                 R"({"mixer":[{"insert":1,"output":2},{"insert":2,"output":1}]})",
                 R"({"patterns":[{"pattern":1,"lanes":[{"channel":1,"notes":[{"step":1,"velocity":-5}]}]}]})",
                 R"({"patterns":[{"pattern":2.5}]})",
                 R"({"bpm":144,"unknown":true})"}) {
            auto args = QJsonDocument::fromJson(json).object();
            args["revision"] = rev;
            music.call("apply_music", args, error);
            QVERIFY2(!error.isEmpty(), json);
            QVERIFY(s.project() == before);
            QCOMPARE(s.history()->count(), 0);
        }
        s.setBpm(99);
        music.call("apply_music", {{"bpm", 85}, {"revision", rev}}, error);
        QVERIFY(error.contains("get_project"));
        QCOMPARE(s.project().bpm, 99.);
        s.history()->undo();
        rev = music.call("get_project", {}, error)["revision"].toString();
        auto args = QJsonDocument::fromJson(R"({
            "patterns":[{"pattern":1,"lanes":[{"channel":5,"notes":[{"step":2.5,"pitch":72,"length":1.25}]}]}],
            "mixer":[{"insert":5,"effects":["Delay","Reverb"]}],
            "fades":[{"insert":5,"bar":1,"bars":2,"from":0,"to":0.8}]
        })").object();
        args["revision"] = rev;
        music.call("apply_music", args, error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(s.pattern().notes[0] == before.patterns[0].notes[0]);
        QCOMPARE(s.pattern().notes[4].at(0).start_tick, 360);
        QCOMPARE(s.pattern().notes[4].at(0).duration, 300);
        QCOMPARE(s.project().mixer[5].effects[1], std::string("Reverb"));
        QCOMPARE(s.project().automation.size(), 1u);
        s.history()->undo();
        QVERIFY(s.project() == before);
        s.setRecording(true);
        music.call("transport", {{"action", "play"}}, error);
        QVERIFY(!error.isEmpty());
        QVERIFY(!s.transport().playing);
    }

    void liveSession()
    {
        Session s;
        MainWindow window(s);
        window.resize(1024, 680);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *server = window.findChild<McpServer *>();
        auto *action = window.findChild<QToolButton *>("mcpSettings");
        QVERIFY(server && action && !server->transport.enabled());
        const auto toggle = [&] {
            QTimer::singleShot(20, &window, [server] {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                auto *button = dialog->findChild<QPushButton *>("toggleMcp");
                if (button)
                    button->click();
                if (qEnvironmentVariableIsSet("AMSTUDIO_CAPTURE"))
                    dialog->grab().save(server->transport.enabled() ? "mcp-on.png" : "mcp.png");
                dialog->accept();
                QVERIFY(button);
            });
            action->click();
        };
        toggle();
        QVERIFY(server->transport.enabled());
        QCOMPARE(window.width(), 1024);
        QString error;
        McpTransport second([](const QByteArray &, bool &) { return QByteArray{}; });
        QVERIFY(!second.start(error));
        if (qEnvironmentVariableIsSet("AMSTUDIO_MCP_CLIENT")) {
            // Optional interoperability run against the official SDK, using only this test session.
            QProcess sdk;
            sdk.start("node", {qEnvironmentVariable("AMSTUDIO_MCP_CLIENT"), qApp->applicationFilePath()});
            QVERIFY(sdk.waitForStarted());
            QTRY_COMPARE_WITH_TIMEOUT(sdk.state(), QProcess::NotRunning, 10000);
            QVERIFY2(sdk.exitCode() == 0, sdk.readAllStandardError().constData());
            QCOMPARE(s.project().clips.size(), 6u);
            QCOMPARE(window.findChild<EasyWorkspace *>()->current(), int(Playlist));
            s.history()->undo();
        }
        QProcess client;
        client.start(qApp->applicationFilePath(), {"--mcp"});
        QTRY_COMPARE(server->transport.connections(), 1);
        const auto send = [&](const QString &method, const QJsonObject &params = {}) {
            QJsonObject message{{"jsonrpc", "2.0"}, {"id", 1}, {"method", method}, {"params", params}};
            client.write(QJsonDocument(message).toJson(QJsonDocument::Compact) + "\n");
        };
        send("tools/list");
        QTRY_VERIFY(client.canReadLine());
        QVERIFY(QJsonDocument::fromJson(client.readLine()).object().contains("error"));
        client.write("{\"jsonrpc\":\"2.0\",\"method\":\"initialize\",");
        client.write(R"("params":{"protocolVersion":"2025-11-25","clientInfo":{"name":"test","version":"1"},"capabilities":{}},"id":"abc"})" "\n");
        client.write(R"({"jsonrpc":"2.0","method":"notifications/initialized"})" "\n");
        send("resources/read", {{"uri", "amstudio://guide"}});
        const auto receive = [&] { return QJsonDocument::fromJson(client.readLine()).object()["result"].toObject(); };
        QTRY_VERIFY(client.canReadLine());
        QCOMPARE(receive()["serverInfo"].toObject()["name"].toString(), "AMStudio");
        QTRY_VERIFY(client.canReadLine());
        const auto guide = receive()["contents"].toArray().first().toObject()["text"].toString();
        const auto example = guide.section("```json", 1, 1).section("```", 0, 0);
        auto patch = QJsonDocument::fromJson(example.toUtf8()).object();
        QVERIFY(!patch.isEmpty());
        send("tools/call", {{"name", "get_project"}});
        QTRY_VERIFY(client.canReadLine());
        patch["revision"] = receive()["structuredContent"].toObject()["revision"];
        send("tools/call", {{"name", "apply_music"}, {"arguments", patch}});
        QTRY_VERIFY(client.canReadLine());
        const auto reply = receive();
        QVERIFY2(reply["structuredContent"].toObject()["changed"].toBool(), QJsonDocument(reply).toJson().constData());
        QCOMPARE(s.project().clips.size(), 6u);
        QCOMPARE(s.project().channels[4].voice, 5);
        QCOMPARE(s.currentPattern(), 1);
        QCOMPARE(s.pattern().notes[4].size(), 4u);
        QCOMPARE(s.history()->count(), 1);
        QVERIFY(s.transport().song && !s.transport().playing);
        auto *easy = window.findChild<EasyWorkspace *>();
        QVERIFY(easy && easy->current() == Playlist);
        if (qEnvironmentVariableIsSet("AMSTUDIO_CAPTURE")) {
            window.grab().save("mcp-song.png");
            QVERIFY2(saveProject(s.project(), "McpExample.ams", error), qPrintable(error));
            ExportJob bounce(s.project(), {"McpExample.wav", 0, true, true});
            bounce.start();
            bounce.wait();
            QVERIFY2(bounce.errorString().isEmpty(), qPrintable(bounce.errorString()));
            window.resize(1310, 800);
        }
        send("tools/call", {{"name", "show_editor"}, {"arguments", QJsonObject{{"editor", "piano"}}}});
        QTRY_COMPARE(easy->current(), int(Piano));
        if (qEnvironmentVariableIsSet("AMSTUDIO_CAPTURE"))
            window.grab().save("mcp-piano.png");
        s.history()->undo();
        QCOMPARE(s.project().clips.size(), 0u);
        toggle();
        QVERIFY(!server->transport.enabled());
        QTRY_COMPARE(client.state(), QProcess::NotRunning);
        QCOMPARE(client.exitCode(), 0);
        QVERIFY2(server->transport.start(error), qPrintable(error));
        s.reset(Preset::Empty);
        QVERIFY(!server->transport.enabled());
        client.start(qApp->applicationFilePath(), {"--mcp"});
        QVERIFY(client.waitForFinished());
        QVERIFY(client.exitCode() != 0 && client.readAllStandardOutput().isEmpty());
    }
};

int main(int argc, char **argv)
{
    qputenv("AMSTUDIO_SILENT", "1");
    QCoreApplication::setOrganizationName("AMTests");
    QCoreApplication::setApplicationName("McpTests");
    if (argc == 2 && std::string_view(argv[1]) == "--mcp") {
        QCoreApplication bridge(argc, argv);
        return runMcpBridge();
    }
    QApplication app(argc, argv);
    McpTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "McpTests.moc"
