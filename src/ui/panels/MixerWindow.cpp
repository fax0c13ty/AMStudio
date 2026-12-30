#include "ui/panels/MixerWindow.h"
#include "AutomationEditor.h"
#include "application/Session.h"
#include "ui/theme/Icons.h"
#include "ui/widgets/Controls.h"
#include <QBoxLayout>
#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStandardItemModel>
#include <QToolButton>
#include <algorithm>
#include <cmath>

namespace am {

QString mixerTrackName(int index)
{
    return index ? text("Insert %1", "Канал %1").arg(index) : text("Master", "Мастер");
}

QString mixerEffectName(const std::string &effect)
{
    if (effect == "Drive")
        return text("Drive", "Перегруз");
    if (effect == "Low Pass")
        return text("Low Pass", "Фильтр НЧ");
    if (effect == "Gain -6 dB")
        return text("Gain -6 dB", "Усиление -6 дБ");
    if (effect == "High Pass")
        return text("High Pass", "Фильтр ВЧ");
    if (effect == "Compressor")
        return text("Compressor", "Компрессор");
    if (effect == "Chorus")
        return text("Chorus", "Хорус");
    if (effect == "Delay")
        return text("Delay", "Задержка");
    if (effect == "Reverb")
        return text("Reverb", "Реверберация");
    return text("Empty", "Пусто");
}

namespace {
class Strip final : public QAbstractButton {
public:
    Strip(Session &session, int index, QWidget *parent) : QAbstractButton(parent), number(index)
    {
        setMinimumSize(48, 145);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setAccessibleName(mixerTrackName(index));
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);
        setCheckable(true);
        auto *controls = new QVBoxLayout(this);
        controls->setContentsMargins(3, 26, 3, 5);
        controls->setSpacing(2);
        auto *top = new QHBoxLayout;
        top->setSpacing(2);
        auto *mute = tool(Icon::Mute, am::text("Mute", "Заглушить"), this, 18);
        mute->setStyleSheet("QToolButton:checked {background: #803D3C; border-color: #EF6763;}");
        mute->setCheckable(true);
        mute->setIconSize({13, 13});
        top->addWidget(mute);
        auto *sep = new AMRotaryKnob(-1, 1, 0, theme::blue, this);
        sep->setLabel(am::text("Stereo separation", "Разделение стерео"));
        sep->setFixedSize(21, 21);
        top->addWidget(sep);
        controls->addLayout(top);
        auto *middle = new QHBoxLayout;
        middle->setSpacing(2);
        auto *meter = new AMLevelMeter(this);
        meter->setFixedWidth(14);
        auto *fader = new AMFader(this);
        fader->setFixedWidth(24);
        middle->addWidget(meter);
        middle->addWidget(fader);
        controls->addLayout(middle, 1);
        auto *db = new QLabel(this);
        db->setAlignment(Qt::AlignCenter);
        db->setFont(theme::font(10, true, true));
        db->setFixedHeight(15);
        db->setStyleSheet("color: #B9C3CC; background: #1A1E22; border-radius: 2px");
        controls->addWidget(db);
        connect(mute, &QToolButton::clicked, this, [=, &session, this](bool on) {
            if (!isChecked())
                click();
            session.edit(mute->toolTip(), [=](Project &p) { p.mixer[index].mute = on; });
        });
        connect(sep, &AMValueControl::valueEdited, this, [=, &session, this](double value) {
            if (!isChecked())
                click();
            session.edit(sep->accessibleName(), [=](Project &p) { p.mixer[index].separation = value; },
                         QString("separation:%1").arg(index));
        });
        connect(fader, &AMValueControl::valueEdited, this, [=, &session, this](double value) {
            if (!isChecked())
                click();
            session.edit(fader->accessibleName(), [=](Project &p) { p.mixer[index].gain = value; },
                         QString("gain:%1").arg(index));
        });
        const auto refresh = [=, &session] {
            const MixerTrack &track = session.project().mixer[index];
            mute->setChecked(track.mute);
            sep->setValue(track.separation);
            fader->setValue(track.gain);
            db->setText(track.gain > 0 ? QString::number(20 * std::log10(track.gain), 'f', 1) : "−∞");
            db->setToolTip(db->text() + am::text(" dB", " дБ"));
        };
        connect(&session, &Session::changed, this, refresh);
        connect(&session, &Session::frame, this, [=, &session] {
            meter->setLevels(session.level(index, 0), session.level(index, 1));
        });
        refresh();
    }

private:
    int number;
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const QColor accent = isChecked() ? theme::orange : number == 0 ? theme::green
                              : number <= ChannelCount ? theme::channel(number - 1) : theme::dim;
        QLinearGradient shell(0, 0, width(), 0);
        shell.setColorAt(0, theme::stepA);
        shell.setColorAt(.14, theme::panel);
        shell.setColorAt(1, theme::surface);
        p.fillRect(rect(), shell);
        if (isChecked())
            p.fillRect(rect(), QColor(255, 140, 36, 23));
        p.fillRect(0, 0, width(), 22, isChecked() ? QColor("#604530")
                                     : underMouse() ? theme::stepB : theme::stepA);
        p.fillRect(0, 0, width(), 2, accent);
        p.fillRect(0, 22, width(), 1, theme::edge);
        p.setFont(theme::font(10, true));
        p.setPen(isChecked() ? theme::amber : theme::ink);
        p.drawText(QRect(0, 2, width(), 20), Qt::AlignCenter, mixerTrackName(number));
        if (isChecked()) {
            p.setPen(accent.darker(140));
            p.drawRect(rect().adjusted(0, 0, -1, -1));
        }
    }
};

class Routing final : public QWidget {
public:
    explicit Routing(QWidget *parent) : QWidget(parent)
    {
        setFixedHeight(21);
    }
    std::array<Strip *, TrackCount + 1> strips{};
    int source = 0, output = 0;
    QScrollArea *scroll = nullptr;

private:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), theme::workspace);
        p.setRenderHint(QPainter::Antialiasing);
        const auto xAt = [this](int i) {
            return strips[i]->mapTo(this->parentWidget(), strips[i]->rect().center()).x() - x();
        };
        const int left = scroll->x() - x(), right = left + scroll->viewport()->width();
        if (source) {
            const int start = std::clamp(xAt(source), left, right);
            const int end = output ? std::clamp(xAt(output), left, right) : xAt(0);
            QPainterPath wire;
            wire.moveTo(start, 6);
            wire.cubicTo(start, 21, end, 21, end, 6);
            p.setPen(QPen(theme::edge, 5));
            p.drawPath(wire);
            p.setPen(QPen(theme::green, 2));
            p.drawPath(wire);
        }
        for (int i = 0; i <= TrackCount; ++i) {
            const int center = xAt(i);
            if (i && (center < left || center > right))
                continue;
            p.setPen(QPen(theme::edge, 2));
            p.setBrush(i == source ? theme::amber : i == output ? theme::green : theme::dim);
            p.drawEllipse(QPoint(center, 6), 4, 4);
        }
    }
};

class EffectButton final : public QAbstractButton {
public:
    EffectButton(int index, QWidget *parent) : QAbstractButton(parent), number(index + 1)
    {
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setMinimumHeight(15);
        setFont(theme::font(10, true));
    }

    void showEffect(const std::string &effect)
    {
        filled = !effect.empty();
        setText(filled ? mixerEffectName(effect) : am::text("Slot %1", "Слот %1").arg(number));
        setToolTip(text());
    }

private:
    int number;
    bool filled = false;
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(hasFocus() ? theme::blue : theme::edge);
        p.setBrush(underMouse() ? theme::stepB : filled ? theme::stepA : theme::surface);
        p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 3, 3);
        p.setPen(theme::edge);
        p.setBrush(filled ? theme::green : theme::dim);
        p.drawEllipse(QPoint(10, height() / 2), 3, 3);
        p.setPen(filled ? theme::ink : theme::muted);
        p.drawText(rect().adjusted(21, 0, -18, 0), Qt::AlignVCenter,
                   fontMetrics().elidedText(text(), Qt::ElideRight, width() - 39));
        am::icon(Icon::Down, theme::muted).paint(&p, width() - 17, (height() - 12) / 2, 12, 12);
    }
};
}

MixerWindow::MixerWindow(Session &session, QWidget *parent) : QWidget(parent)
{
    auto *layout = new QGridLayout(this);
    layout->setContentsMargins(4, 4, 4, 3);
    layout->setHorizontalSpacing(4);
    layout->setVerticalSpacing(0);
    auto *routing = new Routing(this);
    layout->addWidget(routing, 1, 0, 1, 2);
    auto *scroll = new QScrollArea(this);
    routing->scroll = scroll;
    scroll->setWidgetResizable(true);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setMinimumSize(98, 155);
    auto *bank = new QWidget;
    auto *inserts = new QHBoxLayout(bank);
    inserts->setContentsMargins(0, 0, 0, 0);
    inserts->setSpacing(1);
    inserts->setSizeConstraint(QLayout::SetMinimumSize);
    scroll->setWidget(bank);
    layout->addWidget(scroll, 0, 1);
    layout->setColumnStretch(1, 1);
    connect(scroll->horizontalScrollBar(), &QScrollBar::valueChanged, routing, [routing] {
        routing->update();
    });

    auto *fx = new QVBoxLayout;
    fx->setSpacing(2);
    layout->addLayout(fx, 0, 2, 2, 1);
    auto *title = new QLabel(this);
    title->setFixedSize(178, 22);
    title->setFont(theme::font(10, true));
    title->setStyleSheet("background: #343B42; color: #FFB84D; padding-left: 7px;");
    fx->addWidget(title);
    std::array<EffectButton *, 10> effects{};
    for (int n = 0; n < 10; ++n) {
        auto *button = effects[n] = new EffectButton(n, this);
        fx->addWidget(button, 1);
        connect(button, &EffectButton::clicked, this, [this, &session, button, n] {
            const int index = selected;
            auto *menu = new QMenu(button);
            menu->setAttribute(Qt::WA_DeleteOnClose);
            menu->setMinimumWidth(button->width());
            const auto addEffect = [&](const std::string &effect) {
                QAction *action = menu->addAction(mixerEffectName(effect));
                action->setCheckable(true);
                action->setChecked(session.project().mixer[index].effects[n] == effect);
                connect(action, &QAction::triggered, button, [=, &session] {
                    session.edit(text("Change effect", "Изменить эффект"), [=](Project &p) {
                        p.mixer[index].effects[n] = effect;
                    });
                });
            };
            for (const auto *effect : Effects)
                addEffect(effect);
            menu->addSeparator();
            addEffect({});
            menu->popup(button->mapToGlobal(QPoint(0, button->height())));
        });
    }
    auto *actions = new QHBoxLayout;
    auto *automation = new QPushButton(text("Automation", "Автоматизация"), this);
    automation->setToolTip(text("Edit volume automation", "Редактировать автоматизацию громкости"));
    automation->setFont(theme::font(11, true));
    actions->addWidget(automation, 1);
    auto *plugin = tool(Icon::Plugin, text("Choose external master effect", "Внешний эффект на мастер"), this);
    actions->addWidget(plugin);
    fx->addLayout(actions);
    connect(plugin, &QToolButton::clicked, &session, &Session::requestPlugin);
    connect(automation, &QPushButton::clicked, this, [this, &session] {
        editAutomation(session, selected, this);
    });
    auto *output = new QComboBox(this);
    output->setFont(theme::font(11, true));
    output->setAccessibleName(text("Mixer output", "Выход канала микшера"));
    output->setPlaceholderText(text("Main output", "Основной выход"));
    output->setToolTip(text("Choose an output. Routes that cause feedback are disabled.",
                            "Выберите выход. Маршруты с обратной связью недоступны."));
    for (int i = 0; i <= TrackCount; ++i)
        output->addItem(text("Output  →  %1", "Выход  →  %1").arg(mixerTrackName(i)));
    fx->addWidget(output);
    connect(output, &QComboBox::activated, this, [this, &session](int target) {
        if (canRoute(session.project(), selected, target))
            session.edit(text("Change mixer output", "Изменить выход канала"), [this, target](Project &p) {
                p.mixer[selected].output = target;
            });
    });
    const auto refresh = [this, &session, routing, title, effects, output, automation, plugin] {
        const auto &project = session.project();
        plugin->setIcon(icon(Icon::Plugin, session.externalEffect().isEmpty() ? theme::ink : theme::green));
        const bool automated = std::any_of(project.automation.begin(), project.automation.end(),
                                           [this](const auto &clip) { return clip.insert == selected; });
        automation->setIcon(icon(Icon::Wave, automated ? theme::green : theme::amber));
        routing->source = selected;
        routing->output = project.mixer[selected].output;
        routing->setToolTip(selected ? mixerTrackName(selected) + " → " + mixerTrackName(routing->output)
                                     : mixerTrackName(0));
        routing->update();
        output->setEnabled(selected != 0);
        output->setCurrentIndex(selected ? routing->output : -1);
        auto *model = static_cast<QStandardItemModel *>(output->model());
        for (int i = 0; i <= TrackCount; ++i) {
            routing->strips[i]->setChecked(i == selected);
            model->item(i)->setEnabled(canRoute(project, selected, i));
        }
        title->setText(text("FX  /  %1", "ЭФФЕКТЫ  /  %1").arg(mixerTrackName(selected)));
        for (int n = 0; n < 10; ++n)
            effects[n]->showEffect(project.mixer[selected].effects[n]);
    };
    for (int i = 0; i <= TrackCount; ++i) {
        auto *strip = routing->strips[i] = new Strip(session, i, i ? bank : this);
        if (i)
            inserts->addWidget(strip, 1);
        else {
            strip->setFixedWidth(57);
            layout->addWidget(strip, 0, 0);
        }
        connect(strip, &Strip::clicked, this, [this, i, refresh] {
            selected = i;
            refresh();
        });
    }
    const auto followChannel = [this, &session, scroll, routing, refresh] {
        selected = session.project().channels[session.currentChannel()].insert;
        if (selected)
            scroll->ensureWidgetVisible(routing->strips[selected], 0, 0);
        refresh();
    };
    connect(&session, &Session::selectionChanged, this, followChannel);
    connect(&session, &Session::changed, this, refresh);
    followChannel();
}
}
