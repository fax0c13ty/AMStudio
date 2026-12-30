#include "ui/panels/BeatEditor.h"
#include "application/Session.h"
#include "ui/theme/Icons.h"
#include "ui/widgets/Controls.h"

#include <QAbstractButton>
#include <QComboBox>
#include <QDialog>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QToolButton>
#include <algorithm>
#include <cmath>

namespace am {
namespace {
const Icon drums[]{Icon::Kick, Icon::Clap, Icon::Hat, Icon::Snare, Icon::Piano};

class Pad final : public QAbstractButton {
public:
    Pad(int channel, int column, QWidget *parent)
        : QAbstractButton(parent), accent(theme::channel(channel)), dark(column / 4 % 2)
    {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setMinimumSize(16, 29);
        setProperty("column", column);
        setProperty("lane", channel);
        setToolTip(am::text("Drag to draw or right-drag to erase.\nArrows move between steps. Enter toggles a step.",
                            "Рисуйте левой кнопкой мыши, стирайте правой.\nСтрелки выбирают шаг, Enter меняет его состояние."));
        setCheckable(true);
        setObjectName(QString("pad%1_%2").arg(channel).arg(column));
    }

    void highlight(bool on)
    {
        if (head == on)
            return;
        head = on;
        update();
    }

private:
    QColor accent;
    bool dark, head = false;
    void enterEvent(QEnterEvent *) override { update(); }
    void leaveEvent(QEvent *) override { update(); }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF shell = QRectF(rect()).adjusted(1, 2, -1, -2);
        const double radius = 4.;
        p.setPen(Qt::NoPen);
        p.setBrush(theme::inset);
        p.drawRoundedRect(shell, radius, radius);
        const auto face = shell.adjusted(1, isDown() ? 3 : 1, -1, isDown() ? -1 : -3);
        QColor base = dark ? theme::stepB : theme::stepA;
        if (isChecked())
            base = accent.darker(245);
        if (underMouse() || head)
            base = base.lighter(head ? 138 : 115);
        QLinearGradient gradient(face.topLeft(), face.bottomLeft());
        gradient.setColorAt(0, base.lighter(110));
        gradient.setColorAt(1, base.darker(116));
        p.setBrush(gradient);
        p.setPen(QPen(head || hasFocus() ? theme::ink : isChecked() ? accent.darker(138) : base.lighter(118),
                      hasFocus() ? 1.5 : 1));
        p.drawRoundedRect(face, radius - 1, radius - 1);
        const double inset = std::max(3., face.width() * .14);
        const double h = std::clamp(face.height() * .27, 5., 14.);
        const QRectF led(face.left() + inset, face.center().y() - h / 2, face.width() - 2 * inset, h);
        p.setPen(Qt::NoPen);
        p.setBrush(isChecked() ? accent : theme::panel);
        p.drawRoundedRect(led, 1.6, 1.6);
        if (isChecked()) {
            p.setPen(accent.lighter(144));
            p.drawLine(led.topLeft() + QPointF(1, .5), led.topRight() + QPointF(-1, .5));
        }
        if (head)
            p.fillRect(QRectF(led.left(), face.top() + 2, led.width(), 2), theme::signal);
    }
};

class Strength final : public QSlider {
public:
    explicit Strength(QWidget *parent) : QSlider(Qt::Vertical, parent)
    {
        setRange(1, 127);
        setCursor(Qt::SizeVerCursor);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setMinimumHeight(45);
        setMaximumHeight(104);
        setToolTip(text("Drag to adjust velocity\nDouble-click to reset",
                        "Тяните вверх или вниз, чтобы изменить силу удара\nДвойной щелчок для сброса"));
    }
    void sync(int v, QColor color)
    {
        const QSignalBlocker guard(this);
        accent = color;
        setEnabled(v > 0);
        setValue(v);
        update();
    }
    QSize sizeHint() const override { return {28, 62}; }
    QSize minimumSizeHint() const override { return {16, 45}; }
private:
    QColor accent;
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect().adjusted(1, 0, -1, 0), theme::inset);
        for (int i = 1; i < 4; ++i)
            p.fillRect(1, i * height() / 4, width() - 2, 1, theme::panel);
        if (isEnabled()) {
            const int y = qRound((height() - 4) * (127 - value()) / 126.);
            const int gap = std::max(4, width() / 4);
            auto fill = accent;
            fill.setAlpha(115);
            p.fillRect(gap, y, width() - gap * 2, height() - y, fill);
            p.fillRect(gap, y, width() - gap * 2, 3, accent);
            if (hasFocus() || underMouse()) {
                p.setPen(theme::ink);
                p.setFont(theme::font(11, true, true));
                p.drawText(rect(), Qt::AlignCenter, QString::number(value()));
            }
        }
    }
    void adjustAt(int y) { setValue(127 - qRound(126. * y / (height() - 4))); }
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton)
            adjustAt(event->pos().y());
    }
    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (event->buttons() & Qt::LeftButton)
            adjustAt(event->pos().y());
    }
    void mouseDoubleClickEvent(QMouseEvent *) override { setValue(100); }
    void enterEvent(QEnterEvent *) override { update(); }
    void leaveEvent(QEvent *) override { update(); }
};

class Timbre final : public QWidget {
public:
    Timbre(Session &s, QWidget *parent) : QWidget(parent), session(s)
    {
        setMinimumWidth(60);
        setMaximumWidth(330);
        setFixedHeight(66);
        connect(&s, &Session::selectionChanged, this, [this] { update(); });
        connect(&s, &Session::changed, this, [this] { update(); });
    }
private:
    Session &session;
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(theme::line);
        p.setBrush(theme::inset);
        p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 6, 6);
        const int index = session.currentChannel();
        const auto &c = session.project().channels[index];
        const auto color = theme::channel(index);
        for (int i = 12; i < width(); i += 12)
            for (int y = 9; y < height(); y += 12)
                p.drawPoint(i, y);
        if (!c.samplePath.empty()) {
            icon(Icon::Wave, color).paint(&p, rect().adjusted(12, 14, -12, -14));
            return;
        }
        // An envelope illustration, not an audio meter.
        QPainterPath wave;
        for (int x = 6; x < width() - 5; ++x) {
            const double t = (x - 6.) / (width() - 11);
            const double phase = t * (28 + c.tone * 54);
            const double decay = std::exp(-t * (5 - 4.5 * c.decay));
            double a = std::sin(phase);
            if (!c.voice && index < 4)
                a = index ? std::sin(phase * 11) * std::cos(phase * (3 + index))
                          : std::sin(phase * (1 - .45 * t));
            else if (c.voice == 2)
                a = std::tanh(a * 3);
            else if (c.voice == 3)
                a = std::fmod(phase / 3.14159, 2.) - 1.;
            else if (c.voice != 1)
                a = .68 * a + .32 * std::sin(phase * (c.voice == 4 ? 4 : 2));
            const double y = height() * (.5 - .4 * a * decay);
            if (x == 6) wave.moveTo(x, y);
            else wave.lineTo(x, y);
        }
        p.setPen(QPen(color, 1.6));
        p.setBrush(Qt::NoBrush);
        p.drawPath(wave);
    }
};
}

QWidget *instrumentStrip(Session &s, QWidget *parent)
{
    auto *strip = new QWidget(parent);
    strip->setAttribute(Qt::WA_StyledBackground);
    strip->setObjectName("instrument");
    auto *row = new QHBoxLayout(strip);
    row->setContentsMargins(18, 10, 18, 10);
    row->setSpacing(14);
    auto *source = new QVBoxLayout;
    auto *label = new QLabel(strip);
    label->setFont(theme::font(13, true));
    auto *voices = new QComboBox(strip);
    voices->setFixedWidth(155);
    voices->setObjectName("voices");
    voices->setAccessibleName(text("Sound", "Звук"));
    voices->addItems({text("Original", "Исходный"), text("Sine", "Синус"),
                      text("Bass", "Бас"), text("Saw", "Пила"), text("Pluck", "Щипок"),
                      text("Keys", "Клавиши")});
    source->addWidget(label);
    source->addWidget(voices);
    row->addLayout(source);
    auto *load = tool(Icon::Open, text("Load your own sample", "Загрузить свой сэмпл"), strip, 35);
    load->setIconSize({20, 20});
    row->addWidget(load);
    row->addWidget(new Timbre(s, strip), 2);
    const auto changeSound = [&s](int voice, const QString &sample) {
        const int index = s.currentChannel();
        s.edit(text("Change sound", "Выбрать звук"), [&](Project &p) {
            auto &channel = p.channels[index];
            channel.voice = voice;
            channel.samplePath = sample.toStdString();
        });
        if (sample.isEmpty()) s.preview(index);
        else s.previewFile(sample);
    };
    QObject::connect(voices, &QComboBox::activated, strip, [changeSound](int i) {
        if (i <= 5)
            changeSound(i, {});
    });
    QObject::connect(load, &QToolButton::clicked, strip, [strip, changeSound] {
        const auto path = QFileDialog::getOpenFileName(strip, text("Choose sample", "Выберите сэмпл"),
                                                       {}, "Audio (*.wav *.mp3 *.ogg)");
        if (!path.isEmpty())
            changeSound(0, path);
    });
    using Member = double Channel::*;
    const auto dial = [&](QString name, Member field, double low, double initial, const QString &key) {
        auto *col = new QVBoxLayout;
        col->setSpacing(2);
        auto *knob = new AMRotaryKnob(low, 1., initial, theme::amber, strip);
        knob->setLabel(name);
        knob->setObjectName(key);
        knob->setFixedSize(54, 54);
        auto *caption = new QLabel(name, strip);
        caption->setFont(theme::font(11));
        caption->setAlignment(Qt::AlignCenter);
        col->addWidget(caption);
        col->addWidget(knob, 0, Qt::AlignHCenter);
        auto *reading = new QLabel(strip);
        reading->setFont(theme::font(11, true, true));
        reading->setAlignment(Qt::AlignCenter);
        reading->setStyleSheet("color:#FFB84D");
        col->addWidget(reading);
        row->addLayout(col, 1);
        QObject::connect(knob, &AMValueControl::valueEdited, strip, [=, &s](double v) {
            const int i = s.currentChannel();
            s.edit(name, [=](Project &p) { p.channels[i].*field = v; }, key + QString::number(i));
        });
        const auto refresh = [=, &s] {
            const auto &channel = s.project().channels[s.currentChannel()];
            knob->setValue(channel.*field);
            const int pct = qRound(knob->value() * 100);
            reading->setText(field == &Channel::pan
                ? (pct == 0 ? text("Center", "Центр") : QString("%1 %2").arg(pct < 0 ? "L" : "R").arg(std::abs(pct)))
                : QString::number(pct) + "%");
        };
        QObject::connect(&s, &Session::selectionChanged, strip, refresh);
        QObject::connect(&s, &Session::changed, strip, refresh);
        refresh();
    };
    dial(text("Tone", "Тембр"), &Channel::tone, 0, .5, "tone");
    dial(text("Decay", "Длина"), &Channel::decay, 0, .5, "decay");
    dial(text("Pan", "Панорама"), &Channel::pan, -1, 0, "pan");
    dial(text("Volume", "Громкость"), &Channel::volume, 0, .8, "volume");
    const auto refresh = [=, &s] {
        const int i = s.currentChannel();
        const auto &c = s.project().channels[i];
        label->setText(text("Sound", "Звук") + "   /   " + channelLabel(i));
        label->setStyleSheet("color:" + theme::channel(i).name());
        const QSignalBlocker guard(voices);
        if (voices->count() == 7)
            voices->removeItem(6);
        if (!c.samplePath.empty())
            voices->addItem(QFileInfo(QString::fromStdString(c.samplePath)).fileName());
        voices->setCurrentIndex(c.samplePath.empty() ? c.voice : 6);
        voices->setToolTip(voices->currentText());
    };
    QObject::connect(&s, &Session::selectionChanged, strip, refresh);
    QObject::connect(&s, &Session::changed, strip, refresh);
    refresh();
    return strip;
}

void editInstrument(Session &s, QWidget *parent)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(text("Channel sound", "Звук канала"));
    dialog.setMinimumWidth(680);
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(instrumentStrip(s, &dialog));
    auto *test = new QPushButton(icon(Icon::Speaker), text("Listen", "Послушать"), &dialog);
    QObject::connect(test, &QPushButton::clicked, &dialog, [&s] { s.preview(s.currentChannel()); });
    layout->addWidget(test);
    dialog.exec();
}

BeatEditor::BeatEditor(Session &s, QWidget *parent) : QWidget(parent), session(s)
{
    setObjectName("sequencer");
    setAttribute(Qt::WA_StyledBackground);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 10, 16, 14);
    layout->setSpacing(7);
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(3);
    grid->setVerticalSpacing(3);
    auto *actions = new QHBoxLayout;
    auto *title = new QLabel(text("Step sequencer", "Секвенсор"), this);
    title->setFont(theme::font(16, true));
    actions->addWidget(title);
    actions->addSpacing(12);
    auto *fill = new QPushButton(icon(Icon::Brush, theme::amber), text("Add drums", "Добавить ударные"), this);
    fill->setObjectName("addDrums");
    connect(fill, &QPushButton::clicked, &s, &Session::fillBeat);
    auto *length = new QComboBox(this);
    length->addItems({text("1 bar", "1 такт"), text("2 bars", "2 такта")});
    length->setMinimumWidth(101);
    connect(length, &QComboBox::activated, this, [&s](int i) { s.setSteps(16 * (i + 1)); });
    actions->addWidget(length);
    auto *back = tool(Icon::Back, text("Previous bar", "Предыдущий такт"), this, 28);
    auto *next = tool(Icon::Next, text("Next bar", "Следующий такт"), this, 28);
    auto *position = new QLabel(this);
    position->setFont(theme::font(12, true));
    actions->addWidget(back);
    actions->addWidget(position);
    actions->addWidget(next);
    actions->addStretch();
    actions->addWidget(fill);
    actions->addSpacing(12);
    auto *swing = new AMRotaryKnob(0, 1, 0, theme::amber, this);
    swing->setFixedSize(29, 29);
    swing->setLabel(text("Swing", "Свинг"));
    auto *amount = new QLabel(this);
    amount->setObjectName("hint");
    actions->addWidget(amount);
    actions->addWidget(swing);
    connect(swing, &AMValueControl::valueEdited, this, [&s](double value) {
        s.edit(text("Swing", "Свинг"), [value](Project &p) { p.swing = value; }, "swing");
    });
    layout->addLayout(actions);
    layout->addLayout(grid, 1);
    grid->setRowStretch(ChannelCount + 1, 2);
    auto *strength = new QLabel(this);
    strength->setFont(theme::font(12, true));
    strength->setContentsMargins(9, 0, 0, 0);
    grid->addWidget(strength, ChannelCount + 1, 0, 1, 3);
    std::array<Strength *, 16> bars{};
    std::array<QLabel *, 16> steps{};
    for (int j = 0; j < 16; ++j) {
        auto *step = steps[j] = new QLabel(this);
        step->setAlignment(Qt::AlignCenter);
        step->setFont(theme::font(11, true, true));
        const int column = 3 + j + j / 4;
        grid->addWidget(step, 0, column);
        grid->setColumnStretch(column, 1);
        auto *bar = bars[j] = new Strength(this);
        bar->setObjectName(QString("velocity%1").arg(j));
        connect(bar, &QSlider::valueChanged, this, [this, j](int v) { session.setStepVelocity(page * 16 + j, v); });
        grid->addWidget(bar, ChannelCount + 1, column);
        if (j && j % 4 == 0)
            grid->setColumnMinimumWidth(column - 1, 10);
    }
    std::array<std::array<Pad *, 16>, ChannelCount> pads{};
    std::array<QPushButton *, ChannelCount> names{};
    std::array<QToolButton *, ChannelCount> mute{};
    std::array<QToolButton *, ChannelCount> solo{};
    for (int i = 0; i < ChannelCount; ++i) {
        auto *name = names[i] = new QPushButton(icon(drums[i], theme::channel(i)), channelLabel(i), this);
        name->setIconSize({24, 24});
        name->setCheckable(true);
        name->setFixedWidth(theme::russian() ? 139 : 114);
        name->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
        name->setStyleSheet(QString("QWidget#easy QPushButton { text-align:left; background:transparent;"
                                     " border:1px solid transparent; font-size:13px; font-weight:600; padding:5px; }"
                                     "QWidget#easy QPushButton:hover { background:#343B42; }"
                                     "QWidget#easy QPushButton:checked { background:%1; color:%2; }")
                                .arg(theme::channel(i).darker(355).name(), theme::channel(i).lighter(128).name()));
        name->setToolTip(text("Listen and edit this sound", "Послушать и настроить звук"));
        connect(name, &QPushButton::clicked, this, [&s, i] {
            s.selectChannel(i);
            s.preview(i);
        });
        grid->addWidget(name, i + 1, 0);
        auto *button = mute[i] = new QToolButton(this);
        auto *isolate = solo[i] = new QToolButton(this);
        for (auto *key : {button, isolate}) {
            const bool m = key == button;
            key->setText(m ? "M" : "S");
            key->setCheckable(true);
            key->setFixedSize(26, 26);
            key->setFont(theme::font(11, true, true));
            key->setToolTip(m ? text("Mute", "Отключить звук") : text("Solo", "Только этот инструмент"));
            key->setAccessibleName(channelLabel(i) + ": " + key->toolTip());
            key->setStyleSheet(QString("QToolButton { color:#B4BEC7; background:#1B2025; border:1px solid #414951; }"
                                       "QToolButton:hover { background:#414951; }"
                                       "QToolButton:checked { background:%1; color:#11161A; }")
                                   .arg((m ? theme::red : theme::amber).name()));
        }
        connect(button, &QToolButton::clicked, this, [&s, i] {
            s.edit(text("Mute", "Выключить звук"), [i](Project &p) { auto &m = p.channels[i].mute; m = !m; });
        });
        grid->addWidget(button, i + 1, 1);
        connect(isolate, &QToolButton::clicked, this, [&s, i](bool enabled) {
            s.edit(text("Solo", "Соло"), [=](Project &p) { p.channels[i].solo = enabled; });
        });
        grid->addWidget(isolate, i + 1, 2);
        grid->setRowStretch(i + 1, 2);
        for (int j = 0; j < 16; ++j) {
            auto *pad = pads[i][j] = new Pad(i, j, this);
            cells[i][j] = pad;
            pad->installEventFilter(this);
            grid->addWidget(pad, i + 1, 3 + j + j / 4);
            connect(pad, &QAbstractButton::clicked, this, [this, &s, i, j](bool on) {
                if (s.currentChannel() != i)
                    s.selectChannel(i);
                s.toggleStep(i, page * 16 + j);
                if (on && !s.transport().playing)
                    s.preview(i);
            });
        }
    }
    const auto refresh = [=, this, &s] {
        const auto &pattern = s.pattern();
        const bool two = pattern.steps == 32;
        page = two ? page : 0;
        length->setCurrentIndex(two);
        back->setVisible(two);
        next->setVisible(two);
        position->setVisible(two);
        position->setText(text("Bar %1", "Такт %1").arg(page + 1));
        back->setEnabled(page > 0);
        next->setEnabled(page == 0);
        swing->setValue(s.project().swing);
        amount->setText(text("Swing  %1%", "Свинг  %1%").arg(qRound(s.project().swing * 100)));
        bool empty = false;
        const auto color = theme::channel(s.currentChannel());
        strength->setText(text("Velocity", "Сила удара") + "\n" + channelLabel(s.currentChannel()));
        strength->setStyleSheet("color:" + color.name());
        for (int j = 0; j < 16; ++j) {
            steps[j]->setText(QString::number(1 + page * 16 + j));
            bars[j]->setAccessibleName(text("Velocity, step ", "Сила удара, шаг ") + steps[j]->text());
            steps[j]->setStyleSheet(j % 4 == 0 ? "color:#E2E6EA" : "color:#8F98A3");
        }
        for (int i = 0; i < ChannelCount; ++i) {
            if (i < ChannelCount - 1 && pattern.notes[i].empty())
                empty = true;
            names[i]->setChecked(i == s.currentChannel());
            mute[i]->setChecked(s.project().channels[i].mute);
            solo[i]->setChecked(s.project().channels[i].solo);
            std::array<int, 16> active{};
            for (const auto &note : pattern.notes[i])
                if (note.start_tick / Bar == page && note.start_tick % Step == 0)
                    active[note.start_tick / Step % 16] = note.velocity;
            for (int j = 0; j < 16; ++j) {
                pads[i][j]->setAccessibleName(channelLabel(i) + text(", step %1", ", шаг %1").arg(page * 16 + j + 1));
                pads[i][j]->setChecked(active[j] > 0);
                if (s.currentChannel() == i)
                    bars[j]->sync(active[j], color);
            }
        }
        fill->setVisible(empty);
    };
    connect(back, &QToolButton::clicked, this, [this, refresh] { page = 0; refresh(); });
    connect(next, &QToolButton::clicked, this, [this, refresh] { page = 1; refresh(); });
    connect(&s, &Session::changed, this, [this, refresh] { lane = -1; refresh(); });
    connect(&s, &Session::selectionChanged, this, [this, &s, refresh, last = s.currentPattern()]() mutable {
        if (last != s.currentPattern()) {
            page = 0;
            last = s.currentPattern();
        }
        refresh();
    });
    connect(&s, &Session::projectReplaced, this, [this, refresh] { page = 0; refresh(); });
    connect(&s, &Session::frame, this, [this, pads, &s, prev = -1]() mutable {
        const int tick = s.transport().playing ? s.patternTick() : -1;
        const int head = tick >= 0 && tick / Bar == page ? (tick / Step) % 16 : -1;
        if (head == prev)
            return;
        for (const auto &row : pads) {
            if (prev >= 0) row[prev]->highlight(false);
            if (head >= 0) row[head]->highlight(true);
        }
        prev = head;
    });
    refresh();
}

bool BeatEditor::eventFilter(QObject *target, QEvent *event)
{
    const auto type = event->type();
    if (type != QEvent::MouseButtonPress && type != QEvent::MouseButtonDblClick &&
        type != QEvent::MouseMove && type != QEvent::MouseButtonRelease && type != QEvent::KeyPress)
        return false;
    const int row = target->property("lane").toInt();
    const int column = target->property("column").toInt();
    auto *pad = cells[row][column];
    if (type == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Escape && lane != -1) {
            for (int j = 0; j < 16; ++j)
                cells[lane][j]->setChecked(initial[j]);
            lane = -1;
            return true;
        }
        if (lane != -1)
            return false;
        int x = column, y = row;
        switch (key->key()) {
        case Qt::Key_Left: --x; break;
        case Qt::Key_Right: ++x; break;
        case Qt::Key_Up: --y; break;
        case Qt::Key_Down: ++y; break;
        case Qt::Key_Enter: case Qt::Key_Return: pad->click(); return true;
        default: return false;
        }
        cells[std::clamp(y, 0, ChannelCount - 1)][std::clamp(x, 0, 15)]->setFocus();
        return true;
    }
    const auto *mouse = static_cast<QMouseEvent *>(event);
    if (type == QEvent::MouseButtonPress || type == QEvent::MouseButtonDblClick) {
        if (mouse->button() != Qt::LeftButton && mouse->button() != Qt::RightButton)
            return false;
        if (session.currentChannel() != row)
            session.selectChannel(row);
        lane = row;
        start = column;
        drawing = mouse->button() == Qt::LeftButton && !pad->isChecked();
        for (int j = 0; j < 16; ++j)
            initial[j] = cells[row][j]->isChecked();
        if (drawing && !session.transport().playing)
            session.preview(row);
    }
    if (lane != row)
        return false;
    // Preview the complete stroke locally. Commit once so Undo restores the row.
    const int x = pad->mapTo(this, mouse->pos()).x();
    end = 0;
    for (int j = 1; j < 16; ++j)
        if (x >= cells[lane][j]->x())
            end = j;
    const auto [first, last] = std::minmax(start, end);
    for (int j = 0; j < 16; ++j)
        cells[lane][j]->setChecked(j >= first && j <= last ? drawing : initial[j]);
    if (type == QEvent::MouseButtonRelease) {
        lane = -1;
        session.paintSteps(row, page * 16 + first, page * 16 + last, drawing);
    }
    return true;
}
}
