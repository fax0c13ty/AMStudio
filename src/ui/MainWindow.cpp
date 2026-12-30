#include "ui/MainWindow.h"
#include "application/Inputs.h"
#include "application/PluginHost.h"
#include "application/mcp/McpServer.h"
#include "ui/EasyWorkspace.h"
#include "ui/ExportDialog.h"
#include "ui/InputDialog.h"
#include "ui/McpDialog.h"
#include "ui/ProjectHub.h"
#include "ui/panels/AutomationEditor.h"
#include "ui/panels/BeatEditor.h"
#include "ui/panels/BrowserPanel.h"
#include "ui/panels/ChannelRackWindow.h"
#include "ui/panels/MixerWindow.h"
#include "ui/panels/PianoRollWindow.h"
#include "ui/panels/PlaylistWindow.h"
#include "ui/panels/TopTransportBar.h"
#include "ui/theme/Icons.h"
#include "ui_MainWindow.h"

#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QShortcut>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <algorithm>

namespace am {
namespace {
void titleBar(QDockWidget *dock, Icon glyph)
{
    auto *title = new QWidget(dock);
    title->setObjectName("dockTitle");
    title->setFixedHeight(22);
    auto *row = new QHBoxLayout(title);
    row->setContentsMargins(6, 0, 3, 0);
    row->setSpacing(4);
    auto *symbol = new QLabel(title);
    symbol->setPixmap(icon(glyph, theme::muted).pixmap(15, 15));
    row->addWidget(symbol);
    auto *label = new QLabel(dock->windowTitle(), title);
    label->setFont(theme::title());
    row->addWidget(label);
    row->addStretch();
    auto *detach = tool(Icon::Float, text("Float / dock", "Открепить / закрепить"), title, 18);
    auto *close = tool(Icon::Close, text("Hide", "Скрыть"), title, 18);
    for (auto *button : {detach, close}) {
        button->setIconSize({14, 14});
        button->setStyleSheet("QToolButton { border:none; background:transparent; }"
                              "QToolButton:hover { background:#555E68; }");
        row->addWidget(button);
    }
    QObject::connect(detach, &QToolButton::clicked, dock, [dock] { dock->setFloating(!dock->isFloating()); });
    QObject::connect(close, &QToolButton::clicked, dock, &QWidget::hide);
    dock->setTitleBarWidget(title);
}
}

MainWindow::MainWindow(Session &s) : session(s), inputs(new Inputs(s, this))
{
    Ui::MainWindow ui;
    ui.setupUi(this);
    mcp = new McpServer(s, [] {
        auto *modal = QApplication::activeModalWidget();
        return (modal && modal->objectName() != "mcpDialog") || QApplication::mouseButtons() != Qt::NoButton;
    }, this);
    connect(mcp, &McpServer::editorRequested, this, [this](const QString &editor) {
        const int panel = editor == "song" ? Playlist : editor == "piano" ? Piano : editor == "mix" ? Mixer : Rack;
        if (easy)
            easy->navigate(panel, false);
        else {
            docks[panel]->show();
            docks[panel]->raise();
        }
        if (panel == Piano) {
            if (auto *roll = findChild<PianoRollWindow *>())
                roll->centerKeys();
        }
    });
    simple = QSettings().value("simple", true).toBool();
    resize(size().boundedTo(screen()->availableGeometry().size() - QSize(24, 56)));
    setDockOptions(AllowNestedDocks | AllowTabbedDocks | GroupedDragging);
    setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
    statusBar()->setSizeGripEnabled(false);
    statusBar()->setFont(theme::font(11));
    connect(&s, &Session::status, this, [this](const QString &message) {
        statusBar()->show();
        statusBar()->showMessage(message, 6500);
    });
    connect(statusBar(), &QStatusBar::messageChanged, this, [this](const QString &message) {
        if (simple && message.isEmpty())
            statusBar()->hide();
    });
    connect(&s, &Session::changed, this, &MainWindow::updateTitle);
    connect(s.history(), &QUndoStack::cleanChanged, this, &MainWindow::updateTitle);
    connect(&s, &Session::pianoRequested, this, [this] {
        if (easy)
            return easy->navigate(Piano);
        docks[Piano]->show();
        docks[Piano]->raise();
    });
    connect(&s, &Session::pluginRequested, this, &MainWindow::choosePlugin);
    connect(inputs, &Inputs::takeFinished, this, [this](const QString &error) {
        if (error.isEmpty() && easy)
            easy->navigate(Playlist);
    });
    auto *space = new QShortcut(QKeySequence(Qt::Key_Space), this);
    space->setAutoRepeat(false);
    connect(space, &QShortcut::activated, this, [&s] { s.playPause(); });
    auto *stop = new QShortcut(QKeySequence("Shift+Space"), this);
    stop->setAutoRepeat(false);
    connect(stop, &QShortcut::activated, &s, &Session::stop);
    const QString keys = "AWSEDFTGYHUJK";
    for (int i = 0; i < keys.size(); ++i) {
        auto *note = new QShortcut(QKeySequence(keys.mid(i, 1)), this);
        note->setAutoRepeat(false);
        connect(note, &QShortcut::activated, this, [&s, i] { s.inputNote(60 + i); });
    }
    build();
}

void MainWindow::build()
{
    const int page = easy ? easy->current() : Rack;
    if (docks[0] && isVisible())
        studioLayout = saveState();
    if (easy) {
        delete takeCentralWidget();
        easy = nullptr;
    }
    for (auto *&dock : docks) {
        if (!dock)
            continue;
        removeDockWidget(dock);
        delete dock;
        dock = nullptr;
    }
    auto *bar = new TopTransportBar(session, this, simple);
    setMenuWidget(bar);
    connect(bar, &TopTransportBar::modeRequested, this, &MainWindow::switchMode, Qt::QueuedConnection);
    connect(bar, &TopTransportBar::exportRequested, this, [this] { exportAudio(session, this); });
    connect(bar, &TopTransportBar::hubRequested, this, &MainWindow::chooseProject);
    connect(bar, &TopTransportBar::saveRequested, this, [this] { save(); });
    connect(bar, &TopTransportBar::languageRequested, this, [this] {
        theme::setRussian(!theme::russian());
        build();
    }, Qt::QueuedConnection);
    auto *file = bar->menu->addMenu(text("File", "Файл"));
    auto *edit = bar->menu->addMenu(text("Edit", "Правка"));
    auto *view = bar->menu->addMenu(text("View", "Вид"));
    auto *sound = bar->menu->addMenu(text("Sound", "Звук"));
    if (auto *agents = bar->mcpButton) {
        connect(agents, &QToolButton::clicked, this, [this] { showMcpDialog(*mcp, this); });
        const auto updateMcp = [this, agents] {
            const bool on = mcp->transport.enabled();
            agents->setToolTip(on ? text("MCP enabled: %1 connections", "MCP включён. Подключений: %1").arg(mcp->transport.connections())
                                  : text("MCP disabled. Configure AI agents", "MCP выключен. Настроить доступ ИИ"));
            agents->setAccessibleDescription(agents->toolTip());
            agents->setProperty("online", on);
            agents->style()->unpolish(agents);
            agents->style()->polish(agents);
            agents->update();
        };
        connect(&mcp->transport, &McpTransport::stateChanged, agents, updateMcp);
        updateMcp();
    }
    auto *help = bar->menu->addMenu(text("Help", "Справка"));
    help->addAction(icon(Icon::File), text("First track (PDF, Russian)", "Первый трек (PDF)"),
                    QKeySequence(Qt::Key_F1), this, [this] { ProjectHub::showGuide(this); });
    help->addAction(icon(Icon::Music), text("Open tutorial project", "Открыть учебный проект"), this, [this] {
        if (confirm()) {
            QString error;
            if (!session.load(":/docs/FirstTrack.ams", error))
                QMessageBox::warning(this, "AMStudio", error);
        }
    });
    sound->addAction(icon(Icon::Mic), text("Microphone & MIDI...", "Микрофон и MIDI..."),
                     this, &MainWindow::record);
    auto *arm = sound->addAction(icon(Icon::Record, theme::red), text("Record notes", "Запись нот"),
                                 QKeySequence("R"), &session, &Session::setRecording);
    arm->setCheckable(true);
    arm->setChecked(session.transport().recording);
    connect(&session, &Session::transportChanged, arm, [this, arm] { arm->setChecked(session.transport().recording); });
    sound->addAction(icon(Icon::Tune), text("Instrument...", "Инструмент..."), this,
                     [this] { editInstrument(session, this); });
    sound->addAction(icon(Icon::Wave), text("Volume automation...", "Автоматизация громкости..."), this,
                     [this] { editAutomation(session, 0, this); });
    sound->addAction(icon(Icon::Plugin), text("Master plug-in...", "Плагин мастера..."),
                     this, &MainWindow::choosePlugin);
    file->addAction(icon(Icon::Home), text("Project Hub", "Проекты"), QKeySequence::New,
                    this, &MainWindow::chooseProject);
    file->addAction(icon(Icon::Open), text("Open...", "Открыть..."), QKeySequence::Open, this, [this] {
        const auto path = ProjectHub::chooseProject(this);
        if (!path.isEmpty())
            openFile(path);
    });
    file->addAction(icon(Icon::Save), text("Save", "Сохранить"), QKeySequence::Save,
                    this, [this] { save(); });
    file->addAction(text("Save as...", "Сохранить как..."), QKeySequence::SaveAs,
                    this, [this] { save(true); });
    file->addAction(icon(Icon::Export), text("Export audio...", "Экспорт аудио..."),
                    QKeySequence("Ctrl+E"), this, [this] { exportAudio(session, this); });
    file->addSeparator();
    file->addAction(text("Close", "Закрыть"), QKeySequence::Close, this, &QWidget::close);
    auto *history = session.history();
    auto *undo = edit->addAction(text("Undo", "Отменить"), QKeySequence::Undo, history, &QUndoStack::undo);
    auto *redo = edit->addAction(text("Redo", "Повторить"), QKeySequence::Redo, history, &QUndoStack::redo);
    connect(history, &QUndoStack::canUndoChanged, undo, &QAction::setEnabled);
    connect(history, &QUndoStack::canRedoChanged, redo, &QAction::setEnabled);
    undo->setEnabled(history->canUndo());
    redo->setEnabled(history->canRedo());
    edit->addSeparator();
    edit->addAction(icon(Icon::Pattern), text("Duplicate pattern", "Дублировать паттерн"),
                    QKeySequence("Ctrl+D"), &session, &Session::duplicatePattern);

    const QString names[] = {text("Playlist", "Плейлист"), text("Piano Roll", "Редактор нот"),
        text("Channel Rack", "Каналы"), text("Mixer", "Микшер"), text("Browser", "Браузер")};
    const Icon glyphs[] = {Icon::Playlist, Icon::Piano, Icon::Rack, Icon::Mixer, Icon::Browser};
    const QString simplified[] = {text("Song", "Песня"), text("Melody", "Мелодия"),
        text("Beat", "Ритм"), text("Mix", "Сведение"), text("Library", "Библиотека")};
    for (int i = 0; i < int(docks.size()); ++i)
        view->addAction(icon(glyphs[i]), simple ? simplified[i] : names[i],
                        QKeySequence(QString("F%1").arg(5 + i)), this, [this, i] { togglePanel(i); });
    view->addSeparator();
    auto *switchAction = view->addAction(simple ? text("Studio mode", "Режим студии")
                                                : text("Easy mode", "Простой режим"));
    connect(switchAction, &QAction::triggered, this, &MainWindow::switchMode, Qt::QueuedConnection);
    statusBar()->setVisible(!simple);
    updateTitle();
    if (simple) {
        easy = new EasyWorkspace(session, this);
        setCentralWidget(easy);
        easy->navigate(page, false);
        connect(easy, &EasyWorkspace::inputsRequested, this, &MainWindow::record);
        return;
    }
    QWidget *contents[] = {new PlaylistWindow(session), new PianoRollWindow(session),
        new ChannelRackWindow(session), new MixerWindow(session), new BrowserPanel(session)};
    for (int i = 0; i < int(docks.size()); ++i) {
        auto *dock = docks[i] = new QDockWidget(names[i], this);
        dock->setObjectName(QString("panel%1").arg(i));
        dock->setWidget(contents[i]);
        dock->setMinimumWidth(i == Browser ? 202 : 340);
        titleBar(dock, glyphs[i]);
        auto *button = bar->panels[i];
        button->setIcon(icon(glyphs[i]));
        const QKeySequence key(QString("F%1").arg(5 + i));
        button->setToolTip(names[i] + "  " + key.toString());
        button->setAccessibleName(names[i]);
        connect(dock, &QDockWidget::visibilityChanged, button, &QToolButton::setChecked);
        connect(button, &QToolButton::clicked, this, [this, i] { togglePanel(i); });
    }
    view->addAction(text("Reset layout", "Сбросить раскладку"), this, &MainWindow::resetLayout);
    addDockWidget(Qt::LeftDockWidgetArea, docks[Browser]);
    addDockWidget(Qt::RightDockWidgetArea, docks[Rack]);
    splitDockWidget(docks[Rack], docks[Playlist], Qt::Horizontal);
    tabifyDockWidget(docks[Playlist], docks[Piano]);
    docks[Playlist]->raise();
    addDockWidget(Qt::BottomDockWidgetArea, docks[Mixer]);
    // A mode switch inserts the docks into a visible window. Wait for Qt to
    // lay them out before applying proportions, especially for tabbed docks.
    QTimer::singleShot(0, docks[Rack], [this] {
        restoreProportions();
        initialLayout = saveState();
        if (!studioLayout.isEmpty())
            restoreState(studioLayout);
    });
    statusBar()->showMessage(text("Space: play / pause    A W S E D F T G Y H U J K: play notes    F5-F9: panels",
                                  "Пробел: старт / пауза    A W S E D F T G Y H U J K: сыграть ноты    F5-F9: панели"));
}

void MainWindow::restoreProportions()
{
    const int rack = std::clamp((width() - 230) * 46 / 100, 365, 610);
    resizeDocks({docks[Browser]}, {220}, Qt::Horizontal);
    resizeDocks({docks[Rack], docks[Playlist]}, {rack, std::max(340, width() - 230 - rack)}, Qt::Horizontal);
    resizeDocks({docks[Mixer]}, {std::clamp(height() * 39 / 100, 274, 390)}, Qt::Vertical);
}

void MainWindow::switchMode()
{
    simple = !simple;
    QSettings().setValue("simple", simple);
    build();
}

void MainWindow::record()
{
    showInputs(*inputs, this);
}

void MainWindow::choosePlugin()
{
    QDialog dialog(this);
    dialog.setWindowTitle(text("Master plug-in", "Плагин мастера"));
    dialog.setMinimumWidth(450);
    auto *box = new QVBoxLayout(&dialog);
    box->setContentsMargins(22, 20, 22, 20);
    box->setSpacing(14);
    auto *title = new QLabel(text("External effect", "Внешний эффект"), &dialog);
    title->setFont(theme::font(20, true));
    box->addWidget(title);
    auto *explanation = new QLabel(text(
        "Choose a stereo Audio Unit or a trusted VST3. It runs inside AMStudio with its default settings, "
        "including on export. Reconnect it after reopening a project.",
        "Выберите стереоэффект Audio Unit или доверенный VST3. Он работает внутри AMStudio с исходными "
        "настройками, в том числе при экспорте. При открытии проекта его нужно подключить заново."), &dialog);
    explanation->setWordWrap(true);
    box->addWidget(explanation);
    auto *list = new QComboBox(&dialog);
    list->setFixedHeight(34);
    list->addItem(text("No plug-in", "Без плагина"), "");
    for (const auto &unit : PluginHost::audioUnits())
        list->addItem(icon(Icon::Plugin, theme::amber), unit.name, unit.id);
    auto select = [list](const QString &id) {
        if (list->findData(id) < 0)
            list->addItem(QFileInfo(id).fileName(), id);
        list->setCurrentIndex(list->findData(id));
    };
    select(session.externalEffect());
    box->addWidget(list);
    auto *row = new QHBoxLayout;
    auto *choose = new QPushButton(icon(Icon::Open), text("Choose VST3...", "Выбрать VST3..."), &dialog);
    connect(choose, &QPushButton::clicked, &dialog, [&dialog, select] {
        const auto path = QFileDialog::getOpenFileName(&dialog, text("Open VST3", "Открыть VST3"),
                                                       "/Library/Audio/Plug-Ins/VST3", "VST3 (*.vst3)");
        if (!path.isEmpty())
            select(path);
    });
    row->addWidget(choose);
    row->addStretch();
    auto *apply = new QPushButton(text("Apply", "Применить"), &dialog);
    apply->setObjectName("primary");
    connect(apply, &QPushButton::clicked, &dialog, [this, list, &dialog] {
        QString error;
        if (session.setExternalEffect(list->currentData().toString(), error))
            dialog.accept();
        else
            QMessageBox::warning(&dialog, "AMStudio", error);
    });
    row->addWidget(apply);
    box->addLayout(row);
    dialog.exec();
}

void MainWindow::resetLayout()
{
    restoreState(initialLayout);
    for (auto *dock : docks)
        dock->show();
    docks[Playlist]->raise();
    restoreProportions();
}

void MainWindow::togglePanel(int index)
{
    if (easy)
        return easy->navigate(index);
    auto *dock = docks[index];
    if (!dock->isHidden() && !dock->visibleRegion().isEmpty())
        dock->hide();
    else {
        dock->show();
        dock->raise();
        dock->activateWindow();
    }
}

void MainWindow::updateTitle()
{
    QString name = session.path().isEmpty() ? QString::fromStdString(session.project().name)
                                            : QFileInfo(session.path()).fileName();
    setWindowTitle(name + (session.history()->isClean() ? "" : " *") + " - AMStudio");
}

bool MainWindow::chooseProject()
{
    if (session.transport().playing)
        session.playPause();
    for (;;) {
        const bool previous = theme::russian();
        ProjectHub hub(isVisible() ? this : nullptr);
        const int result = hub.exec();
        if (previous != theme::russian())
            build();
        if (result != QDialog::Accepted)
            return false;
        if (!hub.path.isEmpty()) {
            if (openFile(hub.path))
                return true;
        } else {
            if (!confirm())
                return false;
            session.reset(hub.preset);
            return true;
        }
    }
}

bool MainWindow::openFile(const QString &path)
{
    if (!confirm())
        return false;
    QString error;
    if (!session.load(path, error)) {
        QMessageBox::warning(this, text("Cannot open project", "Не удалось открыть проект"), error);
        return false;
    }
    ProjectHub::remember(path);
    return true;
}

bool MainWindow::save(bool as)
{
    QString path = session.path();
    if (as || path.isEmpty()) {
        QFileDialog dialog(this, text("Save project", "Сохранить проект"));
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setNameFilter("AMStudio (*.ams)");
        dialog.setDefaultSuffix("ams");
        dialog.selectFile(path.isEmpty() ? QString::fromStdString(session.project().name) + ".ams" : path);
        if (!dialog.exec())
            return false;
        path = dialog.selectedFiles().first();
    }
    QString error;
    if (!session.save(path, error)) {
        QMessageBox::warning(this, text("Cannot save project", "Не удалось сохранить проект"), error);
        return false;
    }
    ProjectHub::remember(path);
    return true;
}

bool MainWindow::confirm()
{
    if (session.history()->isClean())
        return true;
    QMessageBox box(QMessageBox::Question, "AMStudio",
                    text("Save changes to this project?", "Сохранить изменения в проекте?"),
                    QMessageBox::NoButton, this);
    auto *write = box.addButton(text("Save", "Сохранить"), QMessageBox::AcceptRole);
    auto *discard = box.addButton(text("Discard", "Не сохранять"), QMessageBox::DestructiveRole);
    box.addButton(text("Cancel", "Отмена"), QMessageBox::RejectRole);
    box.setDefaultButton(write);
    box.exec();
    return box.clickedButton() == discard || (box.clickedButton() == write && save());
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (confirm()) {
        mcp->transport.stop();
        QMainWindow::closeEvent(event);
    } else
        event->ignore();
}
}
