#include "ui/panels/TopTransportBar.h"
#include "application/Session.h"
#include "ui/theme/Icons.h"
#include "ui/widgets/Controls.h"

#include <QButtonGroup>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QToolButton>
#include <cmath>

namespace am {
namespace {
class Tempo final : public QLineEdit {
public:
    explicit Tempo(Session &model, QWidget *parent) : QLineEdit(parent), session(model)
    {
        setObjectName("tempo");
        setAlignment(Qt::AlignCenter);
        setFont(theme::font(17, true, true));
        setFixedSize(86, 33);
        setToolTip(am::text("BPM: drag vertically, Shift for fine tuning, double-click to type",
                            "Темп: тяните вверх или вниз, Shift для точной настройки, двойной щелчок для ввода"));
        setAccessibleName("BPM");
        setReadOnly(true);
        setCursor(Qt::SizeVerCursor);
        connect(this, &QLineEdit::editingFinished, this, [this] {
            if (isReadOnly())
                return;
            bool ok;
            const double value = text().replace(',', '.').toDouble(&ok);
            if (ok)
                session.setBpm(value);
            finish();
        });
        connect(&session, &Session::changed, this, [this] { if (isReadOnly()) refresh(); });
        refresh();
    }
private:
    void refresh() { setText(QString::number(session.project().bpm, 'f', 2)); }
    void finish()
    {
        setReadOnly(true);
        setCursor(Qt::SizeVerCursor);
        refresh();
        clearFocus();
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (!isReadOnly())
            return QLineEdit::mousePressEvent(e);
        start = session.project().bpm;
        y = e->globalPosition().y();
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (!isReadOnly())
            return QLineEdit::mouseMoveEvent(e);
        if (e->buttons() & Qt::LeftButton) {
            const auto distance = y - e->globalPosition().y();
            session.setBpm(start + (e->modifiers() & Qt::ShiftModifier
                                    ? distance * .01 : std::round(distance / 3)));
        }
    }
    void mouseDoubleClickEvent(QMouseEvent *) override
    {
        setReadOnly(false);
        setFocus();
        setCursor(Qt::IBeamCursor);
        selectAll();
    }
    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Escape)
            return finish();
        if (isReadOnly() && !event->text().isEmpty() && event->text().front().isDigit())
            mouseDoubleClickEvent(nullptr);
        QLineEdit::keyPressEvent(event);
    }
    Session &session;
    double start = 120, y = 0;
};

class ProjectTitle final : public QLabel {
public:
    using QLabel::QLabel;
private:
    void paintEvent(QPaintEvent *) override
    {
        if (width() < 70)
            return;
        QPainter p(this);
        p.setPen(theme::silver);
        p.drawText(rect(), Qt::AlignCenter, fontMetrics().elidedText(text(), Qt::ElideMiddle, width()));
    }
};

class Scope final : public QWidget {
public:
    Scope(Session &model, QWidget *parent) : QWidget(parent), session(model)
    {
        setFixedHeight(34);
        setMinimumWidth(0);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        setMaximumWidth(220);
        connect(&session, &Session::frame, this, [this] {
            if (session.transport().playing || session.level(0, 0) > .001 || last)
                update();
        });
    }
private:
    void paintEvent(QPaintEvent *) override
    {
        if (width() < 48)
            return;
        QPainter p(this);
        p.fillRect(rect(), theme::badge);
        p.setPen(theme::line);
        for (int x = 12; x < width(); x += 12)
            p.drawLine(x, 0, x, height());
        QPolygonF waveform;
        for (int i = 0; i < 64; ++i)
            waveform << QPointF(i * (width() - 1) / 63., 17 - session.scope(i) * 16);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(theme::signal, 1.25));
        p.drawPolyline(waveform);
        last = session.level(0, 0) > .001;
    }
    Session &session;
    bool last = false;
};
}

QWidget *TopTransportBar::simpleTransport(Session &s, QWidget *parent)
{
    auto *strip = new QWidget(parent);
    auto *row = new QHBoxLayout(strip);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(4);
    auto *play = new QPushButton(strip);
    play->setObjectName("play");
    play->setFixedSize(96, 40);
    play->setToolTip(text("Play or pause (Space)", "Играть или приостановить (пробел)"));
    row->addWidget(play);
    auto *stop = tool(Icon::Stop, text("Stop (Shift+Space)", "Стоп (Shift+Пробел)"), strip, 40);
    stop->setObjectName("stop");
    stop->setIconSize({17, 17});
    row->addWidget(stop);
    auto *loop = tool(Icon::Loop, text("Repeat", "Повторять"), strip, 40);
    loop->setIconSize({21, 21});
    loop->setCheckable(true);
    row->addWidget(loop);
    auto *click = tool(Icon::Metronome, text("Metronome", "Метроном"), strip, 40);
    click->setObjectName("metronome");
    click->setIconSize({20, 20});
    click->setCheckable(true);
    row->addWidget(click);
    connect(click, &QToolButton::clicked, &s, &Session::setMetronome);
    auto *arm = tool(Icon::Record, text("Record notes on playback (R)", "Запись нот при воспроизведении (R)"), strip, 40);
    arm->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    arm->setFixedWidth(71);
    arm->setText(text("Notes", "Ноты"));
    arm->setIcon(icon(Icon::Record, theme::red));
    arm->setIconSize({16, 16});
    arm->setCheckable(true);
    arm->setObjectName("record");
    row->addWidget(arm);
    connect(arm, &QToolButton::clicked, &s, &Session::setRecording);
    row->addStretch();
    auto *pattern = new QToolButton(strip);
    auto *song = new QToolButton(strip);
    pattern->setToolTip(text("Listen to the selected pattern only", "Слушать только выбранный паттерн"));
    song->setToolTip(text("Listen to the arrangement", "Слушать аранжировку"));
    pattern->setText(text("Pattern", "Паттерн"));
    song->setText(text("Song", "Песня"));
    for (auto *button : {pattern, song}) {
        button->setObjectName("segment");
        button->setCheckable(true);
        button->setFixedHeight(33);
        row->addWidget(button);
    }
    auto *modes = new QButtonGroup(strip);
    modes->addButton(pattern);
    modes->addButton(song);
    connect(pattern, &QToolButton::clicked, &s, [&s] { if (s.transport().song) s.setSong(false); });
    connect(song, &QToolButton::clicked, &s, [&s] { if (!s.transport().song) s.setSong(true); });
    connect(play, &QPushButton::clicked, &s, &Session::playPause);
    connect(stop, &QToolButton::clicked, &s, &Session::stop);
    connect(loop, &QToolButton::clicked, &s, &Session::setLoop);
    auto update = [=, &s] {
        const auto &state = s.transport();
        play->setText(state.playing ? text("Pause", "Пауза") : text("Play", "Играть"));
        play->setIcon(icon(state.playing ? Icon::Pause : Icon::Play, theme::edge));
        pattern->setChecked(!state.song);
        song->setChecked(state.song);
        loop->setChecked(state.loop);
        arm->setChecked(state.recording);
        click->setChecked(state.metronome);
    };
    connect(&s, &Session::transportChanged, strip, update);
    update();
    row->addStretch();
    auto *lcd = new QWidget(strip);
    lcd->setObjectName("lcd");
    auto *display = new QHBoxLayout(lcd);
    display->setContentsMargins(12, 3, 6, 3);
    display->setSpacing(6);
    auto *counter = new QVBoxLayout;
    counter->setSpacing(0);
    auto *time = new QLabel(lcd);
    time->setFont(theme::font(21, true, true));
    auto *units = new QLabel(text("BAR   BEAT   PART", "ТАКТ  ДОЛЯ  СОТЫЕ"), lcd);
    units->setFont(theme::font(10, true, true));
    units->setStyleSheet("color:#8BA79C");
    counter->addWidget(units);
    counter->addWidget(time);
    display->addLayout(counter);
    time->setToolTip(text("Bar : Beat : Fraction", "Такт : Доля : Сотые"));
    auto clock = [&s, time] {
        int tick = s.transport().tick;
        time->setText(QString("%1:%2:%3").arg(tick / Bar + 1, 2, 10, QChar('0'))
                      .arg(tick / PPQ % 4 + 1, 2, 10, QChar('0'))
                      .arg(tick % PPQ * 100 / PPQ, 2, 10, QChar('0')));
    };
    connect(&s, &Session::frame, time, clock);
    clock();
    auto *divider = new QWidget(lcd);
    divider->setFixedWidth(1);
    divider->setStyleSheet("background:#353F42");
    display->addWidget(divider);
    auto *slow = tool(Icon::Remove, text("Slower", "Медленнее"), strip, 29);
    auto *fast = tool(Icon::Add, text("Faster", "Быстрее"), strip, 29);
    connect(slow, &QToolButton::clicked, &s, [&s] { s.setBpm(s.project().bpm - 1); });
    connect(fast, &QToolButton::clicked, &s, [&s] { s.setBpm(s.project().bpm + 1); });
    auto *tempo = new QLabel("BPM", lcd);
    tempo->setStyleSheet("color:#8BA79C");
    tempo->setFont(theme::font(11, true, true));
    auto *value = new Tempo(s, lcd);
    value->setFixedWidth(76);
    display->addWidget(value);
    display->addWidget(tempo);
    auto *adjust = new QVBoxLayout;
    adjust->setSpacing(2);
    for (auto *button : {fast, slow}) {
        button->setAutoRepeat(true);
        button->setFixedSize(26, 20);
        button->setIconSize({14, 14});
        adjust->addWidget(button);
    }
    display->addLayout(adjust);
    row->addWidget(lcd);
    row->addStretch();
    row->addWidget(new Scope(s, strip), 2);
    return strip;
}

TopTransportBar::TopTransportBar(Session &s, QWidget *parent, bool easy) : QWidget(parent)
{
    setObjectName(easy ? "easyBar" : "transport");
    setAttribute(Qt::WA_StyledBackground);
    setFixedHeight(easy ? 51 : 86);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(easy ? 19 : 10, 4, easy ? 20 : 10, 6);
    layout->setSpacing(6);
    auto *top = new QHBoxLayout;
    top->setSpacing(5);
    layout->addLayout(top);
    top->addWidget(wordmark(easy ? 30 : 26, this));
    top->addSpacing(10);
    menu = new QMenuBar(this);
    menu->setNativeMenuBar(false);
    menu->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    top->addWidget(menu);
#ifdef Q_OS_UNIX
    mcpButton = new QToolButton(this);
    mcpButton->setObjectName("mcpSettings");
    mcpButton->setFixedSize(46, easy ? 29 : 24);
    mcpButton->setText("MCP");
    mcpButton->setCursor(Qt::PointingHandCursor);
    top->addWidget(mcpButton);
#endif
    top->addStretch();
    auto *name = new ProjectTitle(this);
    name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    name->setMaximumWidth(196);
    name->setAlignment(Qt::AlignCenter);
    name->setFont(theme::font(easy ? 14 : 12, easy));
    name->setStyleSheet("color:#A0AAB5");
    name->setTextFormat(Qt::PlainText);
    auto updateName = [&s, name] {
        const auto title = s.path().isEmpty() ? QString::fromStdString(s.project().name)
                                              : QFileInfo(s.path()).fileName();
        name->setText(title + (s.history()->isClean() ? "" : " *"));
        name->setToolTip(name->text());
    };
    connect(&s, &Session::changed, name, updateName);
    connect(s.history(), &QUndoStack::cleanChanged, name, updateName);
    updateName();
    top->addWidget(name, 4);
    top->addStretch();
    top->addSpacing(8);
    auto *hub = tool(Icon::Home, text("Project Hub", "Проекты"), this);
    auto *save = tool(Icon::Save, text("Save project", "Сохранить проект"), this);
    auto *undo = tool(Icon::Undo, text("Undo", "Отменить"), this);
    auto *redo = tool(Icon::Redo, text("Redo", "Повторить"), this);
    auto *lang = new QToolButton(this);
    lang->setText(theme::russian() ? "EN" : "RU");
    lang->setFixedSize(34, 24);
    lang->setToolTip(text("Switch to Russian", "Переключить на английский"));
    for (auto *button : {hub, undo, redo, lang}) {
        if (easy)
            button->setFixedSize(33, 32);
        top->addWidget(button);
    }
    auto *mode = new QPushButton(easy ? text("Studio mode", "Режим студии")
                                     : text("Easy mode", "Простой режим"), this);
    mode->setObjectName("switchMode");
    mode->setIcon(icon(easy ? Icon::Mixer : Icon::Rack, theme::amber));
    mode->setFixedHeight(easy ? 33 : 25);
    top->addWidget(mode);
    connect(mode, &QPushButton::clicked, this, &TopTransportBar::modeRequested);
    if (easy) {
        save->setText(text("Save", "Сохранить"));
        save->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        save->setFixedSize(theme::russian() ? 107 : 76, 34);
    }
    top->addWidget(save);
    auto *exportButton = new QPushButton(icon(Icon::Export, theme::edge), text("Export", "Экспорт"), this);
    exportButton->setObjectName("primary");
    exportButton->setFixedHeight(easy ? 34 : 25);
    connect(exportButton, &QPushButton::clicked, this, &TopTransportBar::exportRequested);
    top->addWidget(exportButton);
    connect(hub, &QToolButton::clicked, this, &TopTransportBar::hubRequested);
    connect(save, &QToolButton::clicked, this, &TopTransportBar::saveRequested);
    connect(lang, &QToolButton::clicked, this, &TopTransportBar::languageRequested);
    connect(undo, &QToolButton::clicked, s.history(), &QUndoStack::undo);
    connect(redo, &QToolButton::clicked, s.history(), &QUndoStack::redo);
    undo->setEnabled(s.history()->canUndo());
    redo->setEnabled(s.history()->canRedo());
    connect(s.history(), &QUndoStack::canUndoChanged, undo, &QWidget::setEnabled);
    connect(s.history(), &QUndoStack::canRedoChanged, redo, &QWidget::setEnabled);
    if (easy)
        return;

    auto *bar = new QHBoxLayout;
    layout->addLayout(bar);
    bar->setSpacing(3);
    auto *modes = new QVBoxLayout;
    modes->setSpacing(0);
    bar->addLayout(modes);
    auto *pat = new QToolButton(this);
    auto *song = new QToolButton(this);
    pat->setText("PAT");
    song->setText("SONG");
    for (auto *mode : {pat, song}) {
        mode->setFont(theme::font(10, true));
        mode->setFixedSize(46, 18);
        mode->setCheckable(true);
        modes->addWidget(mode);
    }
    connect(pat, &QToolButton::clicked, this, [&s] { s.setSong(false); });
    connect(song, &QToolButton::clicked, this, [&s] { s.setSong(true); });
    auto *play = tool(Icon::Play, text("Play / pause (Space)", "Играть / пауза (пробел)"), this, 36);
    play->setObjectName("play");
    auto *stop = tool(Icon::Stop, text("Stop", "Стоп"), this, 36);
    auto *rec = tool(Icon::Record, text("Arm pattern recording (A W S E D F T G Y H U J K)",
                                      "Подготовить запись паттерна (A W S E D F T G Y H U J K)"), this, 36);
    rec->setIcon(icon(Icon::Record, theme::red));
    rec->setCheckable(true);
    rec->setObjectName("record");
    for (auto *button : {play, stop, rec})
        bar->addWidget(button);
    bar->addSpacing(8);
    bar->addWidget(new Tempo(s, this));
    auto *bpm = new QLabel("BPM", this);
    bpm->setFont(theme::font(10, true));
    bpm->setStyleSheet("color:#8F98A3");
    bar->addWidget(bpm);
    bar->addSpacing(8);
    auto *loop = tool(Icon::Loop, text("Loop", "Цикл"), this, 30);
    auto *click = tool(Icon::Metronome, text("Metronome", "Метроном"), this, 30);
    for (auto *button : {loop, click}) {
        button->setCheckable(true);
        bar->addWidget(button);
    }
    connect(play, &QToolButton::clicked, &s, &Session::playPause);
    connect(stop, &QToolButton::clicked, &s, &Session::stop);
    connect(rec, &QToolButton::clicked, &s, &Session::setRecording);
    connect(loop, &QToolButton::clicked, &s, &Session::setLoop);
    connect(click, &QToolButton::clicked, &s, &Session::setMetronome);
    auto refresh = [=, &s] {
        const auto &state = s.transport();
        play->setIcon(icon(state.playing ? Icon::Pause : Icon::Play, theme::edge));
        rec->setChecked(state.recording);
        pat->setChecked(!state.song);
        song->setChecked(state.song);
        loop->setChecked(state.loop);
        click->setChecked(state.metronome);
    };
    connect(&s, &Session::transportChanged, this, refresh);
    refresh();
    bar->addSpacing(9);
    auto *time = new QLabel(this);
    time->setFixedSize(150, 36);
    time->setAlignment(Qt::AlignCenter);
    time->setStyleSheet("background:#1A1E22;border:1px solid #15181B;border-radius:3px;");
    time->setFont(theme::font(22, false, true));
    auto showTime = [&s, time] {
        const int tick = s.transport().tick;
        time->setText(QString("%1:%2:%3").arg(1 + tick / Bar, 3, 10, QChar('0'))
                          .arg(1 + tick / PPQ % 4, 2, 10, QChar('0'))
                          .arg(tick % PPQ * 100 / PPQ, 2, 10, QChar('0')));
    };
    connect(&s, &Session::frame, time, showTime);
    showTime();
    bar->addWidget(time);
    bar->addSpacing(10);
    auto *overview = new AMTimelineRuler(this);
    overview->setFixedHeight(30);
    bar->addWidget(overview, 3);
    bar->addSpacing(10);
    auto updateRange = [&s, overview] {
        const bool song = s.transport().song;
        const auto &project = s.project();
        const int end = song ? project.loopEnd : s.pattern().steps * Step;
        int extent = end;
        if (song)
            for (const auto &clip : project.clips)
                extent = std::max(extent, clip.start_tick + clip.duration);
        overview->fitBars((extent + Bar - 1) / Bar);
        overview->setLoop(song ? project.loopStart : 0, end, s.transport().loop);
    };
    connect(&s, &Session::changed, overview, updateRange);
    connect(&s, &Session::selectionChanged, overview, updateRange);
    connect(&s, &Session::transportChanged, overview, updateRange);
    connect(&s, &Session::frame, overview, [overview, &s] { overview->setPlayhead(s.transport().tick); });
    connect(overview, &AMTimelineRuler::seekRequested, &s, &Session::seek);
    updateRange();
    for (auto &panel : panels) {
        panel = new QToolButton(this);
        panel->setFixedSize(33, 32);
        panel->setIconSize({21, 21});
        panel->setCheckable(true);
        bar->addWidget(panel);
    }
    bar->addSpacing(11);
    bar->addWidget(new Scope(s, this), 2);
}
}
