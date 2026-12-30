#include "ui/theme/Theme.h"

#include <QApplication>
#include <QFontDatabase>
#include <QLibraryInfo>
#include <QLocale>
#include <QPalette>
#include <QSettings>
#include <QTranslator>

namespace am {
namespace theme {
bool russian() { return language::russian; }

void setRussian(bool value)
{
    language::russian = value;
    QSettings().setValue("language", value ? "ru" : "en");
    static auto *qt = new QTranslator(qApp);
    qApp->removeTranslator(qt);
    if (value && qt->load("qtbase_ru", QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        qApp->installTranslator(qt);
}

QColor channel(int index)
{
    static const QColor colors[] = {QColor("#FFA44D"), QColor("#F58A7C"), QColor("#6CD0BE"),
                                    QColor("#74ACEC"), QColor("#BAA3EA"), amber, green};
    return colors[unsigned(index) % std::size(colors)];
}

QFont font(int px, bool bold, bool mono)
{
    QFont f;
    f.setFamilies(mono ? QStringList{"JetBrains Mono", "Consolas", "Menlo"}
                       : QStringList{"Inter", "Roboto", "Segoe UI"});
    f.setPixelSize(px);
    f.setBold(bold);
    return f;
}

QFont title()
{
    auto f = font(11, true);
    f.setCapitalization(QFont::AllUppercase);
    f.setLetterSpacing(QFont::AbsoluteSpacing, 0.5);
    return f;
}

void install(QApplication &app)
{
    setRussian(QSettings().value("language", QLocale::system().language() == QLocale::Russian
                                ? "ru" : "en").toString() == "ru");
    app.setStyle("Fusion");
    for (const auto *name : {"Inter", "JetBrainsMono"})
        QFontDatabase::addApplicationFont(QString(":/assets/fonts/%1.ttf").arg(name));
    app.setFont(font());
    QPalette pal;
    pal.setColor(QPalette::Window, panel);
    pal.setColor(QPalette::Base, surface);
    pal.setColor(QPalette::AlternateBase, workspace);
    pal.setColor(QPalette::Button, stepA);
    pal.setColor(QPalette::Highlight, QColor("#415469"));
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText,
                      QPalette::HighlightedText}) {
        pal.setColor(role, ink);
        pal.setColor(QPalette::Disabled, role, dim);
    }
    pal.setColor(QPalette::PlaceholderText, muted);
    app.setPalette(pal);
    app.setStyleSheet(R"(
        QMainWindow, QDialog { background: #1E2328; }
        QMainWindow::separator { background: #15181B; width: 4px; height: 4px; }
        QMainWindow::separator:hover, QSplitter::handle:hover { background: #FF8C24; }
        QDockWidget { border: 1px solid #15181B; background: #282E34; }
        QWidget#dockTitle { background: #343B42; border-top: 1px solid #454E57; border-bottom: 1px solid #15181B; }
        QLabel { background: transparent; }
        QToolButton, QPushButton {
            color: #E2E6EA; border: 1px solid #171C20; border-radius: 3px; padding: 0;
            border-top-color: #606B76; border-bottom-color: #0E1114;
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #414A53, stop:1 #30373E);
        }
        QPushButton { padding: 3px 7px; }
        QToolButton:hover, QPushButton:hover {
            color: #FFFFFF; border-top-color: #7E8B98;
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #505C68, stop:1 #3D4750);
        }
        QToolButton:checked, QPushButton:checked {
            color: #FFC16D; border-color: #AF7136; border-top-color: #E79B4B;
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #60462F, stop:1 #433326);
        }
        QToolButton:checked:hover, QPushButton:checked:hover { background: #695037; }
        QToolButton:enabled:pressed, QPushButton:enabled:pressed {
            border-color: #101418; border-bottom-color: #56616B;
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #171B20, stop:1 #2C333A);
        }
        QToolButton:enabled:focus, QPushButton:enabled:focus { border-color: #79B9FF; }
        QToolButton:disabled, QPushButton:disabled, QToolButton:disabled:checked, QPushButton:disabled:checked {
            color: #818B95; background: #282E34; border-color: #20252A;
        }
        QPushButton#primary, QPushButton#play { font-weight: bold; }
        QPushButton#starterBeat QLabel { color: #15181B; }
        QPushButton#primary:enabled, QPushButton#starterBeat:enabled {
            color: #15181B; border-color: #CE7221; border-top-color: #FFD18F; border-bottom-color: #8B4716;
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #FFAC4D, stop:1 #F88926);
        }
        QPushButton#primary:enabled:hover, QPushButton#starterBeat:enabled:hover {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #FFC56B, stop:1 #FF9E37);
        }
        QPushButton#primary:enabled:pressed, QPushButton#starterBeat:enabled:pressed {
            border-top-color: #964810; border-bottom-color: #FFBB66;
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #D96C16, stop:1 #F89836);
        }
        QPushButton#play:enabled, QToolButton#play:enabled {
            color: #10241C; border-color: #549B80; border-top-color: #CEFFE9; border-bottom-color: #386F59;
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #A3EACA, stop:1 #75CEAA);
        }
        QPushButton#play:enabled:hover, QToolButton#play:enabled:hover {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #BCF6DA, stop:1 #8DDEB6);
        }
        QPushButton#play:enabled:pressed, QToolButton#play:enabled:pressed {
            border-top-color: #386F59; border-bottom-color: #BCF6DA;
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #5BAB8B, stop:1 #84D2B0);
        }
        QPushButton#primary:enabled:focus, QPushButton#starterBeat:enabled:focus,
        QPushButton#play:enabled:focus, QToolButton#play:enabled:focus { border-color: #FFFFFF; }
        QToolButton#record:enabled:checked {
            color: #FFF1EF; border-color: #EF6763; border-top-color: #FF9A92;
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #8C4039, stop:1 #662D29);
        }
        QToolButton#record:enabled:checked:hover { background: #98453F; }
        QToolButton#record:enabled:checked:pressed { background: #522423; }
        QToolButton#record:checked:focus { border-color: #79B9FF; }
        QToolButton::menu-indicator { image: none; }
        QComboBox {
            color: #E2E6EA; background: #343B42; border: 1px solid #15181B;
            border-top-color: #464E56; border-radius: 3px; padding: 3px 7px;
        }
        QComboBox:hover { background: #424C56; }
        QComboBox:focus { border-color: #4A90E2; }
        QComboBox::drop-down { border: none; width: 16px; }
        QComboBox::down-arrow { image: url(:/assets/down.svg); width: 10px; height: 6px; }
        QComboBox QAbstractItemView, QMenu {
            background: #282E34; border: 1px solid #15181B; padding: 3px;
            selection-background-color: #415469; color: #E2E6EA;
        }
        QMenu::item { padding: 5px 22px; border-radius: 2px; }
        QMenu::item:selected { background: #415469; }
        QMenu::separator { background: #15181B; height: 1px; margin: 3px 6px; }
        QMenuBar { background: transparent; }
        QMenuBar::item { padding: 3px 5px; background: transparent; }
        QMenuBar::item:selected { background: #3E464E; }
        QAbstractScrollArea, QScrollArea { border: none; background: #21262B; }
        QLineEdit, QAbstractSpinBox { background: #1A1E22; border: 1px solid #15181B; border-radius: 3px; padding: 3px; }
        QLineEdit:focus, QAbstractSpinBox:focus { border-color: #FF8C24; }
        QTabWidget::pane { border: 0; }
        QTabBar::tab { background: #21262B; color: #8F98A3; padding: 4px 7px; border-bottom: 2px solid #15181B; }
        QTabBar::tab:selected { color: #E2E6EA; border-color: #FF8C24; background: #282E34; }
        QTabBar::tab:hover { color: #FFB84D; }
        QScrollBar { background: #1A1E22; border: none; }
        QScrollBar:vertical { width: 10px; }
        QScrollBar:horizontal { height: 10px; }
        QScrollBar::handle { background: #465059; border: 2px solid #1A1E22; border-radius: 4px; }
        QScrollBar::handle:vertical { min-height: 18px; }
        QScrollBar::handle:horizontal { min-width: 18px; }
        QScrollBar::handle:hover { background: #697683; }
        QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
        QScrollBar::add-page, QScrollBar::sub-page { background: none; }
        QToolTip { background: #15181B; color: #E2E6EA; border: 1px solid #555E68; padding: 4px; }
        QStatusBar { background: #21262B; color: #8F98A3; border-top: 1px solid #15181B; }
        QStatusBar::item { border: none; }
        QWidget#easy { background:#15191D; }
        QWidget#easyBar { background:#191D21; border-bottom:1px solid #0E1114; }
        QWidget#deck, QWidget#transport {
            background:#282E34; border-top:1px solid #414951; border-bottom:1px solid #101418;
        }
        QWidget#navigation { background:#1E2328; border-bottom:1px solid #11161A; }
        QWidget#lcd { background:#11161A; border:1px solid #0E1114;
            border-bottom-color:#414951; border-radius:4px; }
        QWidget#lcd QLabel { color:#D2F5E1; }
        QWidget#lcd QLineEdit { background:transparent; border:0; color:#D2F5E1; }
        QWidget#lcd QLineEdit:focus { background:#293840; }
        QWidget#deck QToolButton { border-radius:4px; }
        QWidget#easyBar QToolButton, QWidget#easyBar QPushButton,
        QWidget#easy QPushButton, QWidget#easy QComboBox {
            border-radius:4px; padding:5px 10px; font-size:13px;
        }
        QWidget#easyBar QToolButton { padding:0; }
        QToolButton#mcpSettings[online="true"] {
            color:#BFFADD; background:#204236; border-color:#5BAA8E; border-bottom:3px solid #8DDEB6;
        }
        QToolButton#mcpSettings[online="true"]:hover { background:#305947; }
        QToolButton#mcpSettings[online="true"]:focus { border-color:#79B9FF; }
        QWidget#navigation QPushButton[tab="true"] {
            color:#B4BEC7; background:transparent; border:none; border-radius:0;
            border-bottom:2px solid transparent; padding:0 8px; font-size:13px; font-weight:600;
        }
        QWidget#navigation QPushButton[tab="true"]:hover { background:#30373E; color:#FFFFFF; }
        QWidget#navigation QPushButton[tab="true"]:checked {
            color:#FFB362; background:#312A23; border-bottom:2px solid #FF962D;
        }
        QWidget#navigation QPushButton[tab="true"]:pressed { background:#181C20; }
        QWidget#navigation QPushButton[tab="true"]:focus { border-top:1px solid #4A90E2; }
        QWidget#easy QComboBox { padding-right:20px; }
        QWidget#easy QComboBox::drop-down { width:23px; }
        QWidget#easy QWidget#songEditor QComboBox {
            font-size:12px; padding:0 16px 0 5px; border-radius:3px;
        }
        QWidget#easy QWidget#songEditor QComboBox::drop-down { width:16px; }
        QWidget#deck QToolButton#segment { font-size:12px; padding:4px 9px; }
        QWidget#easy QWidget#instrument, QWidget#easy QWidget#sequencer {
            background:#242A30; border:1px solid #101418; border-top-color:#414951; border-radius:4px;
        }
        QWidget#easy QLabel#hint { color:#ACB8C1; }
        QWidget#easy QLabel#footnote { color:#ACB8C1; background:#191D21; border-top:1px solid #363E46; }
    )");
}
}
}
