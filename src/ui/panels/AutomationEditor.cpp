#include "AutomationEditor.h"
#include "MixerWindow.h"
#include "application/Session.h"
#include "ui/theme/Icons.h"

#include <QAction>
#include <QBoxLayout>
#include <QComboBox>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineF>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSignalBlocker>
#include <QToolButton>
#include <algorithm>

namespace am {
namespace {
constexpr int SongEnd = 64 * Bar;
constexpr double MaxGain = 1.25;

// The playlist numbers bars from 1. Four decimals distinguish adjacent ticks.
double barAt(int tick) { return 1. + double(tick) / Bar; }

class BarBox final : public QDoubleSpinBox {
public:
    explicit BarBox(QWidget *parent) : QDoubleSpinBox(parent)
    {
        setDecimals(4);
        setSingleStep(.25);
        setKeyboardTracking(false);
        setFont(theme::font(12, true, true));
        setMinimumWidth(86);
    }

    QString textFromValue(double bar) const override { return locale().toString(bar, 'g', 6); }
};

class Curve final : public QWidget {
public:
    Curve(Session &session, QWidget *parent) : QWidget(parent), session(session)
    {
        setMinimumSize(480, 200);
        setMouseTracking(true);
        setAccessibleName(text("Volume envelope", "Кривая громкости"));
        connect(&session, &Session::frame, this, [this] {
            const auto &state = this->session.transport();
            const int tick = state.song && state.playing ? state.tick : -1;
            if (tick != playhead) {
                playhead = tick;
                update();
            }
        });
    }

    void select(int index)
    {
        selected = index;
        clip = index >= 0 ? session.project().automation[index] : AutomationClip{};
        dragging = -1;
        setCursor(index >= 0 ? Qt::CrossCursor : Qt::ArrowCursor);
        update();
    }

private:
    Session &session;
    AutomationClip clip;
    int selected = -1, dragging = -1, playhead = -1;

    QRectF grid() const { return QRectF(rect()).adjusted(54, 31, -24, -19); }
    double xAt(int tick) const { return grid().left() + grid().width() * tick / clip.duration; }
    double yAt(double value) const { return grid().bottom() - grid().height() * value / MaxGain; }

    int hit(QPointF pos) const
    {
        int nearest = -1;
        double distance = 10;
        for (int i = 0; i < int(clip.points.size()); ++i) {
            const auto &point = clip.points[i];
            const auto delta = QLineF(pos, QPointF(xAt(point.tick), yAt(point.value))).length();
            if (delta < distance) {
                nearest = i;
                distance = delta;
            }
        }
        return nearest;
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), theme::badge);
        if (selected < 0) {
            p.setPen(theme::muted);
            p.drawText(rect(), Qt::AlignCenter,
                       text("Add a clip to draw volume changes over time.",
                            "Добавьте клип, чтобы нарисовать изменения громкости."));
            return;
        }
        const auto area = grid();
        p.setFont(theme::font(11, false, true));
        p.fillRect(area, theme::surface);
        p.setPen(theme::muted);
        p.drawText(10, 18, text("Bar", "Такт"));
        const int step = area.width() * PPQ / clip.duration > 40 ? PPQ : Bar;
        double labelX = -100;
        for (int t = (clip.start_tick + step - 1) / step * step; t <= clip.start_tick + clip.duration; t += step) {
            const double x = xAt(t - clip.start_tick);
            p.fillRect(QRectF(x, area.top(), 1, area.height()), t % Bar ? theme::panel : theme::line);
            if (t % Bar == 0 && x - labelX > 48) {
                p.drawText(QRectF(x - 24, 2, 48, 22), Qt::AlignCenter, QString::number(barAt(t)));
                labelX = x;
            }
        }
        for (int percent = 0; percent <= 125; percent += 25) {
            const double y = yAt(percent / 100.);
            p.setPen(percent == 100 ? theme::ink : theme::muted);
            p.drawText(QRectF(0, y - 10, 43, 20), Qt::AlignVCenter | Qt::AlignRight,
                       QString::number(percent) + "%");
            p.setPen(percent == 100 ? QPen(theme::dim, 1, Qt::DashLine) : QPen(theme::line));
            p.drawLine(QPointF(area.left(), y), QPointF(area.right(), y));
        }
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath line;
        for (const auto &point : clip.points) {
            const QPointF pos(xAt(point.tick), yAt(point.value));
            if (point.tick == 0)
                line.moveTo(pos);
            else
                line.lineTo(pos);
        }
        auto fill = line;
        fill.lineTo(area.bottomRight());
        fill.lineTo(area.bottomLeft());
        QLinearGradient shade(area.topLeft(), area.bottomLeft());
        shade.setColorAt(0, QColor(255, 156, 41, 100));
        shade.setColorAt(1, QColor(255, 140, 36, 10));
        p.fillPath(fill, shade);
        p.strokePath(line, QPen(theme::amber, 2));
        if (playhead >= clip.start_tick && playhead <= clip.start_tick + clip.duration)
            p.fillRect(QRectF(xAt(playhead - clip.start_tick), area.top(), 2, area.height()), theme::green);
        p.setPen(QPen(theme::amber, 2));
        p.setBrush(theme::badge);
        for (const auto &point : clip.points)
            p.drawEllipse(QPointF(xAt(point.tick), yAt(point.value)), 4.5, 4.5);
        if (dragging >= 0) {
            const auto &point = clip.points[dragging];
            const double x = xAt(point.tick), y = yAt(point.value);
            p.setBrush(theme::amber);
            p.drawEllipse(QPointF(x, y), 5, 5);
            const auto label = text("Bar %1: %2%", "Такт %1: %2%")
                                   .arg(locale().toString(barAt(clip.start_tick + point.tick), 'f', 2),
                                        locale().toString(point.value * 100, 'f', 1));
            const double w = p.fontMetrics().horizontalAdvance(label) + 16;
            const QRectF badge(std::clamp(x - w / 2, 0., width() - w), y < 42 ? y + 11 : y - 31, w, 20);
            p.drawRoundedRect(badge, 3, 3);
            p.setPen(theme::edge);
            p.drawText(badge, Qt::AlignCenter, label);
        }
    }

    int tickAt(QPointF pos) const
    {
        return qRound((pos.x() - grid().left()) / grid().width() * clip.duration);
    }

    void commit()
    {
        dragging = -1;
        setCursor(Qt::CrossCursor);
        session.edit(text("Edit volume curve", "Изменить кривую громкости"), [this](Project &p) {
            p.automation[selected].points = clip.points;
        });
        if (!session.transport().song)
            session.setSong(true);
        update();
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (selected < 0 || dragging >= 0)
            return;
        auto &points = clip.points;
        const auto pos = event->position();
        const int i = hit(pos);
        if (event->button() == Qt::RightButton) {
            if (i > 0 && i + 1 < int(points.size())) {
                points.erase(points.begin() + i);
                commit();
            }
            return;
        }
        if (event->button() != Qt::LeftButton)
            return;
        if (i >= 0) {
            dragging = i;
            update();
            return;
        }
        if (!grid().contains(pos))
            return;
        const int tick = tickAt(pos);
        const auto it = std::lower_bound(points.begin(), points.end(), tick,
                                         [](const auto &p, int t) { return p.tick < t; });
        dragging = int(it - points.begin());
        if (it == points.end() || it->tick != tick)
            points.insert(it, AutomationPoint{tick, 1});
        movePoint(pos);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (selected < 0)
            return;
        const auto pos = event->position();
        if (dragging < 0) {
            setCursor(hit(pos) >= 0 ? Qt::OpenHandCursor : Qt::CrossCursor);
            return;
        }
        movePoint(pos);
    }

    void movePoint(QPointF pos)
    {
        setCursor(Qt::ClosedHandCursor);
        auto &points = clip.points;
        auto &point = points[dragging];
        if (dragging > 0 && dragging + 1 < int(points.size()))
            point.tick = std::clamp(tickAt(pos), points[dragging - 1].tick + 1, points[dragging + 1].tick - 1);
        const auto gain = (grid().bottom() - pos.y()) * MaxGain / grid().height();
        point.value = qAbs(pos.y() - yAt(1)) < 3 ? 1 : qRound(std::clamp(gain, 0., MaxGain) * 1000) / 1000.;
        update();
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (dragging >= 0 && event->button() == Qt::LeftButton)
            commit();
    }
};

class Editor final : public QDialog {
public:
    Editor(Session &session, int insert, QWidget *parent) : QDialog(parent), s(session), insert(insert)
    {
        setWindowTitle(text("Volume automation", "Автоматизация громкости"));
        resize(760, 420);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(16, 14, 16, 14);
        layout->setSpacing(12);
        auto *header = new QHBoxLayout;
        auto *title = new QLabel(mixerTrackName(insert), this);
        title->setFont(theme::font(15, true));
        title->setStyleSheet("color: #FFB84D");
        header->addWidget(title);
        clips->setAccessibleName(text("Automation clip", "Клип автоматизации"));
        clips->setPlaceholderText(text("No clips", "Нет клипов"));
        header->addWidget(clips, 1);
        auto *add = new QPushButton(icon(Icon::Add, theme::edge), text("Add clip", "Добавить клип"), this);
        add->setObjectName("primary");
        header->addWidget(add);
        header->addWidget(remove);
        header->addSpacing(12);
        auto *undo = tool(Icon::Undo, text("Undo", "Отменить"), this);
        auto *redo = tool(Icon::Redo, text("Redo", "Повторить"), this);
        undo->setDefaultAction(s.history()->createUndoAction(this, undo->toolTip()));
        redo->setDefaultAction(s.history()->createRedoAction(this, redo->toolTip()));
        undo->defaultAction()->setIcon(icon(Icon::Undo));
        redo->defaultAction()->setIcon(icon(Icon::Redo));
        undo->defaultAction()->setShortcuts(QKeySequence::Undo);
        redo->defaultAction()->setShortcuts(QKeySequence::Redo);
        header->addWidget(undo);
        header->addWidget(redo);
        layout->addLayout(header);

        auto *controls = new QHBoxLayout;
        controls->addWidget(new QLabel(text("Start bar", "Начало, такт"), this));
        controls->addWidget(start);
        controls->addWidget(new QLabel(text("End bar", "Конец, такт"), this));
        controls->addWidget(end);
        start->setToolTip(text("Move the clip", "Переместить клип"));
        end->setToolTip(text("Stretch the curve to this bar", "Растянуть кривую до этого такта"));
        start->setAccessibleName(text("Start bar", "Начало, такт"));
        end->setAccessibleName(text("End bar", "Конец, такт"));
        controls->addStretch();
        controls->addWidget(fadeIn);
        controls->addWidget(fadeOut);
        layout->addLayout(controls);
        layout->addWidget(curve, 1);
        auto *hint = new QLabel(text("Click to add a point, drag to move it or right-click to remove it.",
                                     "Щёлкните, чтобы добавить точку. Перетащите её или удалите правой кнопкой."), this);
        hint->setStyleSheet("color: #8F98A3");
        hint->setFont(theme::font(11));
        layout->addWidget(hint);
        auto *footer = new QHBoxLayout;
        footer->addWidget(play);
        info->setWordWrap(true);
        footer->addWidget(info, 1);
        auto *done = new QPushButton(text("Done", "Готово"), this);
        footer->addWidget(done);
        layout->addLayout(footer);
        for (auto *button : {done, add, fadeIn, fadeOut, play})
            button->setAutoDefault(false);
        connect(done, &QPushButton::clicked, this, &QDialog::accept);
        connect(clips, &QComboBox::currentIndexChanged, this, &Editor::selectClip);
        connect(add, &QPushButton::clicked, this, &Editor::addClip);
        connect(remove, &QToolButton::clicked, this, [this] {
            s.edit(remove->toolTip(), [this](Project &p) { p.automation.erase(p.automation.begin() + index()); });
        });
        connect(start, &QDoubleSpinBox::valueChanged, this, [this](double bar) {
            s.edit(start->toolTip(), [=, this](Project &p) {
                p.automation[index()].start_tick = qRound((bar - 1) * Bar);
            });
            songMode();
        });
        connect(end, &QDoubleSpinBox::valueChanged, this, [this](double bar) {
            s.edit(end->toolTip(), [=, this](Project &p) {
                auto &clip = p.automation[index()];
                const int duration = qRound((bar - 1) * Bar) - clip.start_tick;
                const int last = int(clip.points.size()) - 1;
                for (int i = 1; i < last; ++i) {
                    int &tick = clip.points[i].tick;
                    tick = std::clamp(qRound(double(tick) * duration / clip.duration),
                                      clip.points[i - 1].tick + 1, duration - (last - i));
                }
                clip.points.back().tick = clip.duration = duration;
            });
            songMode();
        });
        for (auto *button : {fadeIn, fadeOut}) {
            connect(button, &QPushButton::clicked, this, [this, button] {
                s.edit(button->text(), [this, button](Project &p) {
                    auto &clip = p.automation[index()];
                    clip.points = {{0, button == fadeIn ? 0. : 1.}, {clip.duration, button == fadeIn ? 1. : 0.}};
                });
                songMode();
            });
        }
        connect(play, &QPushButton::clicked, this, [this] {
            if (s.transport().playing)
                s.stop();
            else {
                songMode();
                if (extendsPastLoop())
                    s.setLoop(false);
                s.seek(s.project().automation[index()].start_tick);
                s.playPause();
            }
        });
        connect(&s, &Session::changed, this, &Editor::refresh);
        connect(&s, &Session::transportChanged, this, &Editor::updatePlay);
        refresh();
    }

private:
    Session &s;
    const int insert;
    QComboBox *clips = new QComboBox(this);
    QToolButton *remove = tool(Icon::Remove, text("Delete clip", "Удалить клип"), this);
    BarBox *start = new BarBox(this), *end = new BarBox(this);
    QPushButton *fadeIn = new QPushButton(text("Fade in", "Нарастание"), this);
    QPushButton *fadeOut = new QPushButton(text("Fade out", "Затухание"), this);
    QPushButton *play = new QPushButton(this);
    QLabel *info = new QLabel(this);
    Curve *curve = new Curve(s, this);

    int index() const { return clips->currentData().toInt(); }
    void songMode()
    {
        if (!s.transport().song)
            s.setSong(true);
    }

    bool extendsPastLoop() const
    {
        if (!s.transport().loop || !clips->count())
            return false;
        const auto &clip = s.project().automation[index()];
        return clip.start_tick + clip.duration > s.project().loopEnd;
    }

    void updatePlay()
    {
        const bool playing = s.transport().playing;
        play->setEnabled(playing || (clips->count() && !s.project().clips.empty()));
        play->setIcon(icon(playing ? Icon::Stop : Icon::Play, theme::green));
        play->setText(playing ? text("Stop", "Стоп") : text("Play from clip", "Слушать с клипа"));
        if (s.project().clips.empty()) {
            info->setText(text("Add a pattern or audio to the playlist to hear automation.",
                               "Чтобы услышать автоматизацию, добавьте паттерн или аудио в плейлист."));
        } else if (!playing && extendsPastLoop()) {
            info->setText(text("This clip extends past the loop. Playing it will turn looping off.",
                               "Клип выходит за границы цикла. При запуске повтор отключится."));
        } else {
            info->setText(text("In Song mode the curve overrides the fader during this clip.",
                               "В режиме песни громкость этого клипа задаёт кривая, а не фейдер."));
        }
    }

    void addClip()
    {
        songMode();
        int tick = s.transport().tick / Bar * Bar;
        if (clips->count()) {
            const auto &clip = s.project().automation[index()];
            tick = clip.start_tick + clip.duration;
        }
        tick = std::min(tick, SongEnd - Bar);
        s.edit(text("Add automation clip", "Добавить клип автоматизации"), [this, tick](Project &p) {
            const double gain = std::clamp(p.mixer[insert].gain, 0., MaxGain);
            p.automation.push_back({insert, tick, Bar, {{0, gain}, {Bar, gain}}});
        });
        clips->setCurrentIndex(clips->count() - 1);
    }

    void refresh()
    {
        const QSignalBlocker block(clips);
        const int previous = clips->currentIndex();
        clips->clear();
        const auto &items = s.project().automation;
        for (int i = 0; i < int(items.size()); ++i) {
            const auto &clip = items[i];
            if (clip.insert == insert)
                clips->addItem(text("Clip %1 (bars %2–%3)", "Клип %1 (такты %2–%3)")
                                   .arg(clips->count() + 1).arg(locale().toString(barAt(clip.start_tick)))
                                   .arg(locale().toString(barAt(clip.start_tick + clip.duration))), i);
        }
        clips->setCurrentIndex(std::min(std::max(previous, 0), clips->count() - 1));
        selectClip();
    }

    void selectClip()
    {
        const bool active = clips->currentIndex() >= 0;
        clips->setEnabled(active);
        remove->setEnabled(active);
        start->setEnabled(active);
        end->setEnabled(active);
        fadeIn->setEnabled(active);
        fadeOut->setEnabled(active);
        updatePlay();
        curve->select(active ? index() : -1);
        const QSignalBlocker first(start), last(end);
        if (!active) {
            start->clear();
            end->clear();
            return;
        }
        const auto &clip = s.project().automation[index()];
        start->setRange(1, barAt(SongEnd - clip.duration));
        start->setValue(barAt(clip.start_tick));
        end->setRange(barAt(clip.start_tick + int(clip.points.size()) - 1), barAt(SongEnd));
        end->setValue(barAt(clip.start_tick + clip.duration));
    }
};
}

void editAutomation(Session &session, int insert, QWidget *parent)
{
    if (insert >= 0 && insert <= TrackCount)
        Editor(session, insert, parent).exec();
}
}
