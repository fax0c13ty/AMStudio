#include "ui/panels/ChannelRackWindow.h"
#include "application/Session.h"
#include "ui/theme/Icons.h"
#include "ui/widgets/Controls.h"
#include <QBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QScrollArea>
#include <QToolButton>
#include <algorithm>

namespace am {
namespace {

class ChannelButton final : public QAbstractButton {
public:
    ChannelButton(int index, QWidget *parent) : QAbstractButton(parent), color(theme::channel(index))
    {
        setFixedWidth(88);
        setAttribute(Qt::WA_Hover);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
        setCursor(Qt::PointingHandCursor);
        setToolTip(am::text("Open piano roll", "Открыть редактор нот"));
    }

    void setActivity(float level)
    {
        const int next = qRound(level * 16);
        if (next != activity) {
            activity = next;
            update();
        }
    }

private:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRect box = rect().adjusted(0, 2, -1, -3);
        QColor tint = color;
        tint.setAlpha(isChecked() || underMouse() ? 105 : 50);
        QLinearGradient face(0, 0, 0, height());
        face.setColorAt(0, theme::stepB);
        face.setColorAt(1, theme::surface);
        p.setBrush(face);
        p.setPen(theme::edge);
        p.drawRoundedRect(box, 4, 4);
        p.setBrush(tint);
        p.setPen(isChecked() || hasFocus() ? color : theme::edge);
        p.drawRoundedRect(box, 4, 4);
        p.fillRect(4, 6, 3, height() - 12, color);
        p.setPen(theme::ink);
        p.setFont(theme::font(11, true));
        p.drawText(box.adjusted(12, 0, -10, 0), Qt::AlignVCenter,
                   p.fontMetrics().elidedText(text(), Qt::ElideRight, width() - 24));
        const int h = std::min(height() - 12, 16);
        p.fillRect(width() - 9, (height() - h) / 2, 4, h, theme::badge);
        const int light = std::min(activity, h);
        p.fillRect(width() - 9, (height() + h) / 2 - light, 4, light, theme::green);
    }
    QColor color;
    int activity = 0;
};

class RackRow final : public QWidget {
public:
    RackRow(Session &session, int i, QWidget *parent) : QWidget(parent)
    {
        setMinimumHeight(25);
        auto *line = new QHBoxLayout(this);
        line->setContentsMargins(0, 0, 0, 0);
        line->setSpacing(2);
        auto *mute = tool(Icon::Mute, text("Mute", "Заглушить"), this, 19);
        auto *solo = tool(Icon::Solo, text("Solo", "Соло"), this, 19);
        mute->setStyleSheet("QToolButton:checked {background: #803D3C; border-color: #EF6763;}");
        solo->setStyleSheet("QToolButton:checked {background: #406530; border-color: #76C945;}");
        for (auto *button : {mute, solo}) {
            button->setCheckable(true);
            button->setIconSize({13, 13});
            line->addWidget(button);
        }
        connect(mute, &QToolButton::clicked, this, [&session, i, mute](bool on) {
            session.edit(mute->toolTip(), [=](Project &p) { p.channels[i].mute = on; });
        });
        connect(solo, &QToolButton::clicked, this, [&session, i, solo](bool on) {
            session.edit(solo->toolTip(), [=](Project &p) { p.channels[i].solo = on; });
        });
        auto *pan = new AMRotaryKnob(-1, 1, 0, theme::blue, this);
        auto *volume = new AMRotaryKnob(0, 1, .8, theme::green, this);
        pan->setLabel(text("Pan", "Панорама"));
        volume->setLabel(text("Volume", "Громкость"));
        for (auto *knob : {pan, volume}) {
            knob->setFixedSize(22, 22);
            line->addWidget(knob);
        }
        connect(pan, &AMValueControl::valueEdited, this, [&session, i, pan](double v) {
            session.edit(pan->accessibleName(), [=](Project &p) { p.channels[i].pan = v; },
                         QString("pan:%1").arg(i));
        });
        connect(volume, &AMValueControl::valueEdited, this, [&session, i, volume](double v) {
            session.edit(volume->accessibleName(), [=](Project &p) { p.channels[i].volume = v; },
                         QString("volume:%1").arg(i));
        });
        auto *name = new ChannelButton(i, this);
        name->setCheckable(true);
        line->addWidget(name);
        connect(name, &ChannelButton::clicked, this, [&session, i, name] {
            name->setChecked(true);
            session.selectChannel(i, true);
        });
        line->addSpacing(3);
        auto *grid = new QHBoxLayout;
        grid->setSpacing(0);
        line->addLayout(grid, 1);
        for (int j = 0; j < 32; ++j) {
            buttons[j] = new AMStepButton(j, this);
            buttons[j]->setMinimumWidth(10);
            grid->addWidget(buttons[j], 1);
            connect(buttons[j], &AMStepButton::clicked, this, [&session, i, j] {
                session.toggleStep(i, j);
            });
        }
        const auto frame = [this, &session, i, name] {
            const int insert = session.project().channels[i].insert;
            name->setActivity(std::max(session.level(insert, 0), session.level(insert, 1)));
            const auto &state = session.transport();
            const int tick = state.playing ? session.patternTick() : -1;
            const int next = tick < 0 ? -1 : tick / Step;
            if (next != current) {
                if (current >= 0)
                    buttons[current]->setCurrent(false);
                if (next >= 0)
                    buttons[next]->setCurrent(true);
                current = next;
            }
        };
        const auto refresh = [=, &session, this] {
            const Channel &channel = session.project().channels[i];
            mute->setChecked(channel.mute);
            solo->setChecked(channel.solo);
            volume->setValue(channel.volume);
            pan->setValue(channel.pan);
            name->setText(channelLabel(i));
            name->setChecked(session.currentChannel() == i);
            const auto &pattern = session.pattern();
            std::array<bool, 32> hits{};
            for (const Note &note : pattern.notes[i]) {
                if (note.start_tick >= 0 && note.start_tick < 32 * Step && note.start_tick % Step == 0)
                    hits[note.start_tick / Step] = true;
            }
            for (int j = 0; j < 32; ++j) {
                buttons[j]->setVisible(j < pattern.steps);
                buttons[j]->setChecked(hits[j]);
            }
            frame();
        };
        connect(&session, &Session::changed, this, refresh);
        connect(&session, &Session::selectionChanged, this, refresh);
        connect(&session, &Session::frame, this, frame);
        refresh();
    }

    QRect stepRect(int step) const { return buttons[step]->geometry(); }

private:
    AMStepButton *buttons[32]{};
    int current = -1;
};

class RackGuide final : public QWidget {
public:
    RackGuide(Session &session, RackRow *first, QWidget *parent) : QWidget(parent), row(first)
    {
        setFixedHeight(16);
        const auto refresh = [this, &session] {
            const int length = session.pattern().steps;
            const int tick = session.patternTick();
            const int next = tick < 0 ? -1 : tick / Step;
            if (steps != length || current != next) {
                steps = length;
                current = next;
                update();
            }
        };
        connect(&session, &Session::changed, this, refresh);
        connect(&session, &Session::selectionChanged, this, refresh);
        connect(&session, &Session::frame, this, refresh);
        refresh();
    }

private:
    RackRow *row;
    int current = 0, steps = 0;
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setPen(theme::muted);
        p.setFont(theme::font(10, true));
        const QStringList labels{text("M", "М"), text("S", "С"), text("Pan", "Пан"),
                                 text("Vol", "Ур."), text("Channel", "Канал")};
        for (int i = 0; i < labels.size(); ++i) {
            const QRect control = row->layout()->itemAt(i)->geometry();
            p.drawText(QRect(control.left(), 0, control.width(), 16), Qt::AlignCenter, labels[i]);
        }
        p.setFont(theme::font(10, true, true));
        for (int j = 0; j < steps; ++j) {
            const QRect cell = row->stepRect(j);
            const int x = cell.center().x();
            if (j % 4 == 0) {
                p.setPen(j == current ? theme::amber : theme::muted);
                p.drawText(QRect(x - 9, 0, 19, 12), Qt::AlignCenter, QString::number(j + 1));
            } else {
                p.fillRect(x, 6, 2, 2, theme::dim);
            }
            if (current == j)
                p.fillRect(cell.left() + 2, 13, cell.width() - 4, 3, theme::orange);
        }
    }
};
}

ChannelRackWindow::ChannelRackWindow(Session &session, QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 4, 6, 5);
    layout->setSpacing(4);
    auto *header = new QHBoxLayout;
    layout->addLayout(header);
    auto *pattern = new QLabel(this);
    pattern->setTextFormat(Qt::PlainText);
    pattern->setFont(theme::font(11, true));
    pattern->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    header->addWidget(pattern, 1);
    auto *swing = new AMRotaryKnob(0, 1, 0, theme::orange, this);
    swing->setLabel(text("Swing", "Свинг"));
    swing->setFixedSize(23, 23);
    auto *amount = new QLabel(this);
    amount->setFont(theme::font(10, true, true));
    header->addWidget(amount);
    header->addWidget(swing);
    connect(swing, &AMValueControl::valueEdited, this, [&session, swing](double v) {
        session.edit(swing->accessibleName(), [v](Project &p) { p.swing = v; }, "swing");
    });
    header->addSpacing(6);
    auto *steps = new QLabel(text("Steps", "Шаги"), this);
    steps->setFont(theme::font(10));
    header->addWidget(steps);
    for (int n : {16, 32}) {
        auto *length = new QToolButton(this);
        length->setCheckable(true);
        length->setFixedSize(29, 20);
        length->setFont(theme::font(10, true, true));
        length->setText(QString::number(n));
        header->addWidget(length);
        connect(length, &QToolButton::clicked, this, [&session, n, length] {
            length->setChecked(true);
            if (session.pattern().steps != n)
                session.setSteps(n);
        });
        const auto updateLength = [&session, n, length] { length->setChecked(session.pattern().steps == n); };
        connect(&session, &Session::changed, this, updateLength);
        connect(&session, &Session::selectionChanged, this, updateLength);
        updateLength();
    }
    const auto refresh = [&session, pattern, amount, swing] {
        pattern->setText(QString::fromStdString(session.pattern().name));
        swing->setValue(session.project().swing);
        amount->setText(text("Swing %1%", "Свинг %1%").arg(qRound(swing->value() * 100)));
    };
    connect(&session, &Session::changed, this, refresh);
    connect(&session, &Session::selectionChanged, this, refresh);
    refresh();
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    auto *body = new QWidget;
    auto *rows = new QVBoxLayout(body);
    rows->setContentsMargins(0, 2, 0, 2);
    rows->setSpacing(2);
    rows->setSizeConstraint(QLayout::SetMinimumSize);
    auto *first = new RackRow(session, 0, body);
    rows->addWidget(new RackGuide(session, first, body));
    rows->addWidget(first, 1);
    for (int i = 1; i < ChannelCount; ++i)
        rows->addWidget(new RackRow(session, i, body), 1);
    scroll->setWidget(body);
    layout->addWidget(scroll, 1);
}
}
