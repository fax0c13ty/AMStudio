#include "ui/EasyWorkspace.h"
#include "application/Session.h"
#include "ui/panels/BeatEditor.h"
#include "ui/panels/BrowserPanel.h"
#include "ui/panels/MixConsole.h"
#include "ui/panels/PianoRollWindow.h"
#include "ui/panels/PlaylistWindow.h"
#include "ui/panels/TopTransportBar.h"
#include "ui/theme/Icons.h"
#include "ui/widgets/Controls.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QToolButton>
#include <algorithm>
#include <cmath>

namespace am {
namespace {
class OutputMeter final : public QWidget {
public:
    OutputMeter(Session &s, QWidget *parent) : QWidget(parent), session(s)
    {
        setFixedHeight(42);
        setMinimumWidth(112);
        setMaximumWidth(296);
        setToolTip(text("Master peak level (dB)", "Пиковый уровень на мастере (дБ)"));
        connect(&s, &Session::frame, this, [this] {
            const auto db = [this](int side) {
                return qBound(0, qRound(20 * std::log10(std::max(.001f, session.level(0, side))) + 48), 48);
            };
            const int l = db(0), r = db(1);
            if (l != left || r != right) {
                left = l;
                right = r;
                update();
            }
        });
    }
private:
    Session &session;
    int left = 0, right = 0;
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const int span = width() - 27;
        p.fillRect(0, 0, width(), 27, theme::inset);
        p.setPen(theme::silver);
        p.setFont(theme::font(10, false, true));
        p.drawText(6, 11, "L");
        p.drawText(6, 23, "R");
        for (int i = 0; i < 48; ++i) {
            const int x = i * span / 48;
            const int w = (i + 1) * span / 48 - x - 1;
            const QColor active = i >= 46 ? theme::red : i >= 39 ? theme::amber : theme::signal;
            p.fillRect(18 + x, 4, w, 8, i < left ? active : theme::stepA);
            p.fillRect(18 + x, 15, w, 8, i < right ? active : theme::stepA);
        }
        for (int db = -48; db <= 0; db += span > 145 ? 12 : 24)
            p.drawText(18 + (48 + db) * span / 48 - 11, 27, 22, 15, Qt::AlignCenter, QString::number(db));
    }
};
}

EasyWorkspace::EasyWorkspace(Session &s, QWidget *parent) : QWidget(parent), session(s)
{
    setObjectName("easy");
    setAttribute(Qt::WA_StyledBackground);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    auto *deck = new QWidget(this);
    deck->setObjectName("deck");
    deck->setFixedHeight(72);
    auto *transport = new QHBoxLayout(deck);
    transport->setContentsMargins(16, 6, 16, 6);
    transport->setSpacing(9);
    transport->addWidget(TopTransportBar::simpleTransport(s, deck), 5);
    transport->addWidget(new OutputMeter(s, deck), 2);
    auto *master = new AMRotaryKnob(0, 1.25, 1, theme::signal, deck);
    master->setFixedSize(50, 50);
    master->setLabel(text("Master gain", "Громкость мастера"));
    auto *level = new QLabel(deck);
    level->setFont(theme::font(11, true, true));
    level->setFixedWidth(62);
    auto syncLevel = [=, &s] {
        const double v = s.project().mixer[0].gain;
        master->setValue(v);
        level->setText("MASTER\n" + (v ? QString::number(20 * std::log10(v), 'f', 1) : "-inf") + " dB");
    };
    connect(master, &AMValueControl::valueEdited, this, [&s](double v) {
        s.edit(text("Master gain", "Громкость мастера"), [v](Project &p) { p.mixer[0].gain = v; }, "master");
    });
    connect(&s, &Session::changed, this, syncLevel);
    syncLevel();
    transport->addWidget(master);
    transport->addWidget(level);
    root->addWidget(deck);
    auto *rail = new QWidget(this);
    rail->setObjectName("navigation");
    auto *side = new QHBoxLayout(rail);
    side->setContentsMargins(10, 0, 14, 1);
    side->setSpacing(3);
    root->addWidget(rail);
    const QString titles[] = {text("Song", "Песня"), text("Melody", "Мелодия"),
        text("Beat", "Ритм"), text("Mix", "Сведение"), text("Library", "Библиотека")};
    const Icon symbols[] = {Icon::Playlist, Icon::Piano, Icon::Rack, Icon::Mixer, Icon::Folder};
    const QString hints[] = {
        text("Add a pattern, drag it to move, or right-click to remove it.",
             "Добавьте паттерн, перетащите его или удалите правой кнопкой."),
        text("Click to draw, drag the edge to change length, right-click to erase.",
             "Щелчок ставит ноту. Тяните край для изменения длины. Правая кнопка удаляет."),
        text("Drag across pads to draw. Right-drag to erase. Adjust the hit strength below.",
             "Ведите мышью по шагам, чтобы рисовать. Правой кнопкой стирайте. Силу удара меняйте внизу."),
        text("Balance your instruments. The master controls the whole song.",
             "Настройте громкость инструментов. Мастер управляет всей песней."),
        text("Click a file to listen. Right-click to use it as your instrument.",
             "Щёлкните для прослушивания. Правой кнопкой можно назначить файл инструменту.")};
    for (int i : {Rack, Piano, Playlist, Mixer, Browser}) {
        auto *button = navigation[i] = new QPushButton(icon(symbols[i], theme::silver), "  " + titles[i], rail);
        button->setProperty("tab", true);
        button->setToolTip(titles[i] + QString("  F%1").arg(i + 5));
        button->setObjectName(QString("page%1").arg(i));
        button->setIconSize({18, 18});
        button->setCheckable(true);
        button->setFixedHeight(43);
        button->setCursor(Qt::PointingHandCursor);
        side->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, i] {
            if (i == Piano && !session.project().channels[session.currentChannel()].voice
                && session.project().channels[session.currentChannel()].samplePath.empty())
                session.selectChannel(ChannelCount - 1);
            navigate(i);
        });
    }
    auto *record = new QPushButton(icon(Icon::Mic, theme::red), text("  Record", "  Запись"), rail);
    record->setProperty("tab", true);
    record->setFixedHeight(43);
    record->setIconSize({21, 21});
    record->setObjectName("inputs");
    side->addWidget(record);
    connect(record, &QPushButton::clicked, this, &EasyWorkspace::inputsRequested);
    side->addStretch();
    auto *body = new QVBoxLayout;
    body->setContentsMargins(12, 10, 12, 10);
    body->setSpacing(9);
    root->addLayout(body, 1);
    auto *append = new QPushButton(icon(Icon::Add, theme::amber), text("Add to song", "Добавить в песню"), this);
    append->setObjectName("appendPattern");
    auto *patterns = new QComboBox(this);
    patterns->setObjectName("patterns");
    patterns->setFixedWidth(150);
    patterns->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    patterns->setAccessibleName(text("Pattern", "Паттерн"));
    auto *add = tool(Icon::Add, text("New pattern", "Новый паттерн"), this, 32);
    add->setIconSize({17, 17});
    auto *external = new QPushButton(icon(Icon::Plugin), text("Master plug-in", "Плагин мастера"), this);
    side->addWidget(patterns);
    side->addWidget(add);
    side->addSpacing(6);
    side->addWidget(append);
    side->addWidget(external);
    connect(append, &QPushButton::clicked, this, [this, &s] {
        if (s.appendPattern())
            navigate(Playlist, false);
    });
    connect(external, &QPushButton::clicked, &s, &Session::requestPlugin);
    const auto refresh = [=, &s] {
        QSignalBlocker block(patterns);
        const auto &items = s.project().patterns;
        while (patterns->count() > int(items.size()))
            patterns->removeItem(patterns->count() - 1);
        for (int i = 0; i < int(items.size()); ++i) {
            const QString name = QString::fromStdString(items[i].name);
            if (patterns->count() <= i)
                patterns->addItem(icon(Icon::Pattern, theme::amber), name);
            else if (patterns->itemText(i) != name)
                patterns->setItemText(i, name);
        }
        patterns->setCurrentIndex(s.currentPattern());
        patterns->setToolTip(patterns->currentText());
        add->setEnabled(items.size() < 128);
    };
    connect(patterns, &QComboBox::activated, this, [&s](int index) {
        s.selectPattern(index);
        if (s.transport().song)
            s.setSong(false);
    });
    connect(add, &QToolButton::clicked, this, [&s] { s.addPattern(); s.setSong(false); });
    connect(&s, &Session::changed, this, refresh);
    connect(&s, &Session::selectionChanged, this, refresh);
    refresh();
    auto *hint = new QLabel(this);
    hint->setObjectName("footnote");
    hint->setFont(theme::font(12));
    hint->setContentsMargins(18, 6, 16, 6);
    pages = new QStackedWidget(this);
    pages->addWidget(new PlaylistWindow(s));
    pages->addWidget(new PianoRollWindow(s));
    pages->addWidget(new BeatEditor(s, pages));
    pages->addWidget(new MixConsole(s, pages));
    pages->addWidget(new BrowserPanel(s));
    body->addWidget(pages, 1);
    auto *sounds = instrumentStrip(s, this);
    body->addWidget(sounds);
    root->addWidget(hint);
    auto update = [=](int i) {
        hint->setText(hints[i]);
        const bool notes = i == Rack || i == Piano;
        sounds->setVisible(notes);
        add->setVisible(notes);
        patterns->setVisible(notes);
        append->setVisible(notes || i == Playlist);
        external->setVisible(i == Mixer);
    };
    connect(pages, &QStackedWidget::currentChanged, this, update);
    navigate(Rack, false);
    connect(&s, &Session::projectReplaced, this, [this] { navigate(Rack, false); });
}

int EasyWorkspace::current() const { return pages->currentIndex(); }

void EasyWorkspace::navigate(int index, bool user)
{
    for (int i = 0; i < int(navigation.size()); ++i)
        navigation[i]->setChecked(i == index);
    pages->setCurrentIndex(index);
    if (!user)
        return;
    if (index == Playlist && !session.transport().song)
        session.setSong(true);
    if ((index == Piano || index == Rack) && session.transport().song)
        session.setSong(false);
}
}
