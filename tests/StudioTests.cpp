#include "application/Inputs.h"
#include "application/ProjectFile.h"
#include "application/Session.h"
#include "core/Engine.h"
#include "core/SpscQueue.h"
#include "ui/EasyWorkspace.h"
#include "ui/MainWindow.h"
#include "ui/ProjectHub.h"
#include "ui/panels/AutomationEditor.h"
#include "ui/theme/Icons.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDataStream>
#include <QDesktopServices>
#include <QDockWidget>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <algorithm>
#include <cmath>

using namespace am;

class StudioTests : public QObject {
    Q_OBJECT
    QTemporaryDir temp;
    QUrl guide;
    Q_INVOKABLE void openedGuide(const QUrl &url) { guide = url; }

    void capture(QWidget &widget, const QString &name)
    {
        if (qEnvironmentVariableIsSet("AMSTUDIO_CAPTURE"))
            QVERIFY(widget.grab().save(name + ".png"));
    }

private slots:
    void initTestCase()
    {
        QVERIFY(temp.isValid());
        qputenv("AMSTUDIO_SILENT", "1");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temp.path());
        qApp->setOrganizationName("StudioTests");
        theme::install(*qApp);
        theme::setRussian(false);
        QVERIFY(!logo().pixmap(32, 32).isNull());
    }

    void queueWraparound()
    {
        SpscQueue<int, 2> messages;
        int result;
        QVERIFY(!messages.pop(result));
        QVERIFY(messages.push(1));
        QVERIFY(messages.push(2));
        QVERIFY(!messages.push(3));
        QVERIFY(messages.pop(result));
        QCOMPARE(result, 1);
        QVERIFY(messages.push(3));
        QVERIFY(messages.pop(result));
        QCOMPARE(result, 2);
        QVERIFY(messages.pop(result));
        QCOMPARE(result, 3);
    }

    void files()
    {
        const QString path = temp.filePath("roundtrip.ams");
        QString error;
        Project loaded;
        for (auto preset : {Preset::Empty, Preset::Beat, Preset::Demo}) {
            Project p = makeProject(preset);
            p.bpm = 522;
            p.name = "Ночь";
            p.clips.push_back({1, PPQ, Bar, 0, "/music/удар.wav"});
            p.mixer[16].effects[9] = "Drive";
            p.mixer[1].output = 16;
            p.channels[3].voice = 4;
            p.channels[3].decay = .74;
            p.channels[1].samplePath = "/music/tap.wav";
            p.mixer[4].effects[2] = "Reverb";
            p.automation.push_back({1, PPQ, Bar, {{0, .1}, {Step, 1.25}, {Bar, .5}}});
            QVERIFY2(saveProject(p, path, error), qPrintable(error));
            QVERIFY2(loadProject(loaded, path, error), qPrintable(error));
            QVERIFY(p == loaded);
        }
        const Project previous = loaded;
        auto invalid = previous;
        invalid.clips.front().pattern = 999;
        QVERIFY(!saveProject(invalid, path, error));
        invalid = previous;
        invalid.mixer[16].output = 1;
        QVERIFY(!saveProject(invalid, path, error));
        invalid = previous;
        invalid.automation.front().points[1].tick = 0;
        QVERIFY(!saveProject(invalid, path, error));
        QVERIFY(loadProject(loaded, path, error));
        QVERIFY(loaded == previous);
        QFile bad(temp.filePath("invalid.ams"));
        QVERIFY(bad.open(QIODevice::WriteOnly));
        bad.write("{\"version\":1}");
        bad.close();
        QVERIFY(!loadProject(loaded, bad.fileName(), error));
        QVERIFY(!error.isEmpty());
        QVERIFY(loaded == previous);
    }

    void legacyProject()
    {
        QFile file(temp.filePath("old.ams"));
        QString error;
        const Project source = makeProject(Preset::Beat);
        QVERIFY(saveProject(source, file.fileName(), error));
        QVERIFY(file.open(QIODevice::ReadOnly));
        auto root = QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        root["version"] = 1;
        root.remove("automation");
        for (const auto *key : {"channels", "mixer"}) {
            QJsonArray old;
            for (auto value : root[key].toArray()) {
                auto obj = value.toObject();
                for (const auto *field : {"output", "voice", "tone", "decay", "samplePath"})
                    obj.remove(field);
                old.append(obj);
            }
            root[key] = old;
        }
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QJsonDocument(root).toJson());
        file.close();
        Project result;
        QVERIFY2(loadProject(result, file.fileName(), error), qPrintable(error));
        QVERIFY(result == source);
    }

    void routedAutomation()
    {
        auto p = makeProject(Preset::Empty);
        p.patterns.front().notes[0].push_back({60, 0, PPQ, 127});
        p.channels[0].samplePath = "one";
        p.channels[0].volume = 1;
        p.clips.push_back({0, 0, Bar, 0, {}});
        p.mixer[1].output = 9;
        p.mixer[9].output = 3;
        p.mixer[3].gain = .5;
        QVERIFY(!canRoute(p, 3, 1));
        QVERIFY(canRoute(p, 3, 5));
        p.automation.push_back({9, 0, PPQ, {{0, 0}, {PPQ, 1}}});
        Engine engine;
        engine.updateProject(p, 0, {{"one", std::make_shared<std::vector<float>>(48000, .5f)}});
        engine.updateTransport({.playing = true, .song = true});
        std::vector<float> out(48000);
        engine.render(out.data(), 24000);
        QVERIFY(std::abs(out[0]) < .001f);
        QVERIFY(std::abs(out[24000] - .125f) < .001f);
        QVERIFY(std::abs(out.back() - .25f) < .001f);
    }

    void render()
    {
        Engine engine(48000);
        Project project = makeProject(Preset::Beat);
        project.bpm = 120;
        engine.updateProject(project, 0);
        TransportState play;
        play.playing = true;
        engine.updateTransport(play);
        std::vector<float> stereo(48000);
        engine.render(stereo.data(), 24000);
        QVERIFY(std::abs(engine.position().tick - PPQ) <= 1);
        QVERIFY(engine.level(0, 0) > .1);
        QVERIFY(engine.level(1, 1) > .1);
        project.mixer[0].mute = true;
        engine.updateProject(project, 0);
        engine.render(stereo.data(), 24000);
        QVERIFY(std::abs(engine.position().tick - PPQ * 2) <= 1);
        QVERIFY(std::all_of(stereo.begin(), stereo.end(), [](float v) { return v == 0; }));
        play.song = true;
        play.tick = project.loopEnd - 12;
        engine.updateTransport(play);
        engine.render(stereo.data(), 600);
        QVERIFY(std::abs(engine.position().tick - 12) <= 1);
        project = makeProject(Preset::Empty);
        project.clips.push_back({0, 0, Bar, 0, "sample"});
        Engine::Samples sounds{{"sample", std::make_shared<std::vector<float>>(200, .25f)}};
        engine.updateProject(project, 0, sounds);
        play.tick = 0;
        engine.updateTransport(play);
        engine.render(stereo.data(), 128);
        QCOMPARE(stereo.front(), .25f);
        QCOMPARE(stereo.at(201), 0.f);
    }

    void sessionEdits()
    {
        Session session;
        session.reset(Preset::Empty);
        session.toggleStep(0, 2);
        QCOMPARE(session.pattern().notes[0].at(0).start_tick, 2 * Step);
        session.addPattern();
        session.setSteps(32);
        session.toggleStep(4, 31);
        session.setSteps(16);
        QVERIFY(session.pattern().notes[4].empty());
        session.history()->undo();
        QCOMPARE(session.pattern().notes[4].size(), 1u);
        session.history()->setIndex(1);
        QCOMPARE(session.currentPattern(), 0);
        QCOMPARE(session.pattern().notes[0].size(), 1u);
        session.history()->redo();
        QCOMPARE(session.project().patterns.size(), 2u);
        session.setBpm(1.);
        QCOMPARE(session.project().bpm, 20.);
        session.setBpm(700.);
        QCOMPARE(session.project().bpm, 522.);
        session.reset(Preset::Empty);
        session.setRecording(true);
        session.playPause();
        session.inputNote(69, 73);
        QCOMPARE(session.pattern().notes[4].front().pitch, 69);
        QCOMPARE(session.pattern().notes[4].front().velocity, 73);
        QTRY_VERIFY(session.transport().tick > 0);
        session.stop();
        QVERIFY(!session.transport().recording);
        session.edit("Offset", [](Project &p) { p.clips.push_back({1, 2 * PPQ, Bar, 0, {}}); });
        session.setSong(true);
        session.seek(3 * PPQ);
        QCOMPARE(session.patternTick(), PPQ);
    }

    void inputGuards()
    {
        Session s;
        Inputs inputs(s);
        QVERIFY(inputs.selectSource(0));
        QCOMPARE(inputs.selectedSource(), 0u);
        QFile existing(temp.filePath("original.wav"));
        QVERIFY(existing.open(QIODevice::WriteOnly | QIODevice::NewOnly));
        existing.write("original");
        existing.close();
        QVERIFY(!inputs.startTake(existing.fileName(), 0).isEmpty());
        QVERIFY(!inputs.startTake(temp.filePath("attempt.wav"), TrackCount).isEmpty());
        QVERIFY(existing.open(QIODevice::ReadOnly));
        QCOMPARE(existing.readAll(), "original");
        QVERIFY(s.project().clips.empty());
    }

    void instrumentVoices()
    {
        auto p = makeProject(Preset::Empty);
        p.patterns[0].notes[4].push_back({64, 0, PPQ, 110});
        std::vector<float> previous;
        for (int voice = 0; voice <= 5; ++voice) {
            p.channels[4].voice = voice;
            Engine engine;
            engine.updateProject(p, 0);
            engine.updateTransport({.playing = true});
            std::vector<float> rendered(8192);
            engine.render(rendered.data(), int(rendered.size()) / 2);
            QVERIFY(std::ranges::all_of(rendered, [](float v) { return std::isfinite(v); }));
            QVERIFY(std::ranges::any_of(rendered, [](float v) { return std::abs(v) > .01f; }));
            QVERIFY(previous != rendered);
            previous = std::move(rendered);
        }
    }

    void volumeCurve()
    {
        Session s;
        s.reset(Preset::Beat);
        QTimer::singleShot(30, this, [this] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto *add = dialog->findChild<QPushButton *>("primary");
            if (add)
                add->click();
            for (auto *button : dialog->findChildren<QPushButton *>())
                if (button->text() == "Fade in")
                    button->click();
            capture(*dialog, "automation");
            dialog->accept();
        });
        editAutomation(s, 2, nullptr);
        QCOMPARE(s.project().automation.size(), 1u);
        const auto &clip = s.project().automation.front();
        QCOMPARE(clip.insert, 2);
        QCOMPARE(automationValue(clip, Bar / 2), .5);
        s.history()->undo();
        QCOMPARE(s.project().automation.front().points.front().value, 1.);
    }

    void samplePreview()
    {
        QFile wav(temp.filePath("mono.wav"));
        QVERIFY(wav.open(QIODevice::WriteOnly));
        QDataStream stream(&wav);
        stream.setByteOrder(QDataStream::LittleEndian);
        stream.writeRawData("RIFF", 4);
        stream << quint32(36 + 22050);
        stream.writeRawData("WAVEfmt ", 8);
        stream << quint32(16) << quint16(1) << quint16(1) << quint32(22050)
               << quint32(44100) << quint16(2) << quint16(16);
        stream.writeRawData("data", 4);
        stream << quint32(22050);
        for (int i = 0; i < 11025; ++i)
            stream << qint16(16000 * std::sin(i * .125));
        wav.close();
        Session session;
        session.previewFile(wav.fileName());
        QTRY_VERIFY(session.level(0, 0) > .1f);
        QTRY_VERIFY(session.level(0, 1) > .1f);
        session.stop();
    }

    void tutorial()
    {
        Session s;
        MainWindow window(s);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QStandardPaths::setTestModeEnabled(true);
        QDesktopServices::setUrlHandler("file", this, "openedGuide");
        QTest::keyClick(&window, Qt::Key_F1);
        QDesktopServices::unsetUrlHandler("file");
        QStandardPaths::setTestModeEnabled(false);
        QFile pdf(guide.toLocalFile());
        QVERIFY(pdf.open(QIODevice::ReadOnly));
        QVERIFY(pdf.read(5) == "%PDF-");
        for (auto *action : window.findChildren<QAction *>())
            if (action->text() == "Open tutorial project")
                action->trigger();
        QVERIFY(s.path().isEmpty());
        QCOMPARE(s.project().clips.size(), 4u);
        QVERIFY(s.transport().song);
        QCOMPARE(s.project().patterns.size(), 2u);
        QCOMPARE(s.project().patterns[1].notes[4].size(), 4u);
        QCOMPARE(s.project().loopEnd, 4 * Bar);
    }

    void padGestures()
    {
        Session s;
        MainWindow window(s);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *first = window.findChild<QAbstractButton *>("pad2_1");
        auto *last = window.findChild<QAbstractButton *>("pad2_6");
        QVERIFY(first && last && first->isVisible());
        const auto drag = [](QWidget *from, QWidget *to, Qt::MouseButton button) {
            const QPoint dest = from->mapFromGlobal(to->mapToGlobal(to->rect().center()));
            QTest::mousePress(from, button);
            QTest::mouseMove(from, dest);
            QTest::mouseRelease(from, button, {}, dest);
        };
        drag(first, last, Qt::LeftButton);
        QCOMPARE(s.pattern().notes[2].size(), 6u);
        QCOMPARE(s.history()->count(), 1);
        auto *bar = window.findChild<QSlider *>("velocity1");
        QVERIFY(bar && bar->isEnabled());
        QTest::mouseClick(bar, Qt::LeftButton, {}, QPoint(8, bar->height() / 2));
        QVERIFY(s.pattern().notes[2][0].velocity < 70);
        QCOMPARE(s.pattern().notes[2][1].velocity, 100);
        drag(last, first, Qt::RightButton);
        QVERIFY(s.pattern().notes[2].empty());
        s.history()->undo();
        QCOMPARE(s.pattern().notes[2].size(), 6u);
        QVERIFY(s.appendPattern());
        QTest::keyClick(first, Qt::Key_Space);
        QVERIFY(s.transport().playing);
        QTest::keyClick(first, Qt::Key_Space, Qt::ShiftModifier);
        QVERIFY(!s.transport().playing);
        QCOMPARE(s.transport().tick, 0);
        QCOMPARE(s.pattern().notes[2].size(), 6u);
        QTest::keyClick(first, Qt::Key_D, Qt::ControlModifier);
        QCoreApplication::processEvents();
        QCOMPARE(s.currentPattern(), 1);
        QCOMPARE(s.pattern().notes[2].size(), 6u);
        s.toggleStep(2, 0);
        QCOMPARE(s.project().patterns[0].notes[2].size(), 6u);
        QCOMPARE(s.pattern().notes[2].size(), 7u);
        s.reset(Preset::Empty);
    }

    void workspace()
    {
        Session session;
        MainWindow window(session);
        window.resize(1440, 860);
        QTimer::singleShot(10, this, [this] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            capture(*dialog, "hub");
            for (auto *button : dialog->findChildren<QToolButton *>())
                if (button->text() == "RU")
                    button->click();
            QTimer::singleShot(30, dialog, [this, dialog] {
                capture(*dialog, "hub-ru");
                auto *demo = dialog->findChild<QAbstractButton *>("demoProject");
                QVERIFY(demo);
                demo->click();
            });
        });
        QVERIFY(window.chooseProject());
        QVERIFY(theme::russian());
        QCOMPARE(session.project().name, std::string("Afterglow"));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTest::qWait(80);
        auto *easy = window.findChild<EasyWorkspace *>();
        QVERIFY(easy);
        QCOMPARE(easy->current(), int(Rack));
        capture(window, "easy");
        auto *pad = easy->findChild<QAbstractButton *>("pad0_1");
        QVERIFY(pad);
        const auto demo = session.project();
        QTest::mouseClick(pad, Qt::LeftButton);
        QCOMPARE(session.pattern().notes[0].size(), demo.patterns[0].notes[0].size() + 1);
        session.history()->undo();
        QVERIFY(session.project() == demo);
        window.resize(1024, 680);
        QTest::qWait(20);
        QCOMPARE(window.width(), 1024);
        capture(window, "small");
        easy->navigate(Mixer);
        QTest::qWait(30);
        capture(window, "easy-mix");
        easy->navigate(Playlist);
        QTest::qWait(30);
        capture(window, "song");
        window.findChild<QPushButton *>("page1")->click();
        QCOMPARE(session.currentChannel(), ChannelCount - 1);
        QTest::qWait(30);
        capture(window, "melody");
        easy->navigate(Playlist);
        window.resize(1440, 860);
        window.findChild<QPushButton *>("switchMode")->click();
        QTRY_VERIFY(!window.findChild<EasyWorkspace *>());
        QTest::qWait(40);
        capture(window, "studio");
        auto *playlist = window.findChild<QDockWidget *>("panel0");
        auto *piano = window.findChild<QDockWidget *>("panel1");
        QVERIFY(playlist && piano);
        QVERIFY(!playlist->visibleRegion().isEmpty());
        session.selectChannel(4, true);
        QTRY_VERIFY(!piano->visibleRegion().isEmpty());
        capture(window, "piano");
        const auto notes = session.pattern().notes[4];
        QTest::mouseClick(piano->widget(), Qt::LeftButton, {}, QPoint(73, 54));
        QCOMPARE(session.pattern().notes[4].size(), notes.size() + 1);
        QTest::mouseClick(piano->widget(), Qt::RightButton, {}, QPoint(73, 54));
        QVERIFY(session.pattern().notes[4] == notes);
        auto *tempo = window.findChild<QLineEdit *>("tempo");
        QVERIFY(tempo);
        QTest::mouseDClick(tempo, Qt::LeftButton);
        QTest::keyClicks(tempo, "98.75");
        QTest::keyClick(tempo, Qt::Key_Return);
        QCOMPARE(session.project().bpm, 98.75);
        session.reset(Preset::Beat);
        window.resize(1152, 700);
        for (auto *button : window.findChildren<QToolButton *>())
            if (button->text() == "EN")
                button->click();
        QTRY_VERIFY(!theme::russian());
        QTest::qWait(60);
        capture(window, "compact");
        QCOMPARE(window.findChildren<QDockWidget *>().size(), 5);
        QCOMPARE(session.project().bpm, 124.);
        window.findChild<QPushButton *>("switchMode")->click();
        QTRY_VERIFY(window.findChild<EasyWorkspace *>());
        QTRY_VERIFY(window.findChild<QAbstractButton *>("pad0_1")->isVisible());
        QTest::qWait(30);
        capture(window, "starter");
        session.reset(Preset::Empty);
        window.findChild<QPushButton *>("addDrums")->click();
        QVERIFY(!session.pattern().notes[0].empty());
        window.findChild<QPushButton *>("appendPattern")->click();
        QCOMPARE(session.project().clips.size(), 1u);
        QCOMPARE(window.findChild<EasyWorkspace *>()->current(), int(Playlist));
        session.reset(Preset::Empty);
        window.close();
    }
};

QTEST_MAIN(StudioTests)
#include "StudioTests.moc"
