#include "ui/widgets/Controls.h"
#include "core/Project.h"
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>
#include <algorithm>
#include <cmath>

namespace am {

AMValueControl::AMValueControl(double minimum, double maximum, double initial, QWidget *parent)
    : QWidget(parent), low(minimum), high(maximum), neutral(initial), current(initial)
{
    setCursor(Qt::SizeVerCursor);
    setFocusPolicy(Qt::StrongFocus);
}

void AMValueControl::setLabel(const QString &name)
{
    setAccessibleName(name);
    setToolTip(name + text("\nHold Shift for fine adjustment\nDouble-click to reset",
                           "\nУдерживайте Shift для точной настройки\nДвойной щелчок для сброса"));
}

void AMValueControl::setValue(double value)
{
    value = std::clamp(value, low, high);
    if (current == value)
        return;
    current = value;
    update();
}

void AMValueControl::adjust(double value)
{
    const double previous = current;
    setValue(value);
    if (previous == current)
        return;
    const QString readout = high > 1
        ? (current > 0 ? QString::number(20 * std::log10(current), 'f', 1) : QStringLiteral("−∞"))
              + text(" dB", " дБ")
        : QString::number(current * 100, 'f', 1) + "%";
    QToolTip::showText(mapToGlobal(QPoint(width(), -20)), accessibleName() + ": " + readout, this);
    emit valueEdited(current);
}

void AMValueControl::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::RightButton) {
        adjust(neutral);
    } else if (event->button() == Qt::LeftButton) {
        lastY = event->globalPosition().y();
        dragging = true;
        update();
    }
}

void AMValueControl::mouseMoveEvent(QMouseEvent *event)
{
    if (!dragging)
        return;
    const double y = event->globalPosition().y();
    const double travel = high > 1 ? std::max(1, height() - 20) : 125;
    const double delta = (lastY - y) / travel;
    lastY = y;
    adjust(current + delta * (high - low) * (event->modifiers() & Qt::ShiftModifier ? 0.1 : 1));
}

void AMValueControl::mouseReleaseEvent(QMouseEvent *)
{
    dragging = false;
    QToolTip::hideText();
    update();
}

void AMValueControl::mouseDoubleClickEvent(QMouseEvent *)
{
    dragging = false;
    adjust(neutral);
}

void AMValueControl::wheelEvent(QWheelEvent *event)
{
    adjust(current + event->angleDelta().y() / 120.0 *
                         (event->modifiers() & Qt::ShiftModifier ? 0.001 : 0.01));
    event->accept();
}

void AMValueControl::keyPressEvent(QKeyEvent *event)
{
    const double step = event->modifiers() & Qt::ShiftModifier ? 0.001 : 0.01;
    switch (event->key()) {
    case Qt::Key_Up: case Qt::Key_Right: adjust(current + step); break;
    case Qt::Key_Down: case Qt::Key_Left: adjust(current - step); break;
    case Qt::Key_Home: case Qt::Key_0: adjust(neutral); break;
    default: QWidget::keyPressEvent(event);
    }
}

AMRotaryKnob::AMRotaryKnob(double minimum, double maximum, double initial, QColor color,
                           QWidget *parent)
    : AMValueControl(minimum, maximum, initial, parent), accent(color)
{
}

void AMRotaryKnob::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(width() * .5, height() * .5);
    const bool large = std::min(width(), height()) >= 44;
    const double size = std::min(width(), height()) / (large ? 30.0 : 24.0);
    p.scale(size, size);
    if (large) {
        p.save();
        p.rotate(-135);
        for (int i = 0; i <= 20; ++i) {
            const bool major = i % 5 == 0;
            p.setPen(QPen(major ? theme::silver : theme::dim, .65));
            p.drawLine(QPointF(0, -12.4), QPointF(0, major ? -14.8 : -13.5));
            p.rotate(13.5);
        }
        p.restore();
    }
    const QRectF dial(-10.5, -10.5, 21, 21);
    p.setPen(QPen(theme::edge, 2.6, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(dial, 225 * 16, -270 * 16);
    p.setPen(QPen(active() ? accent.lighter(125) : accent, large ? 1.35 : 2, Qt::SolidLine, Qt::RoundCap));
    const int origin = low < 0 ? 90 : 225;
    p.drawArc(dial, origin * 16, qRound((225 - origin - 270 * fraction()) * 16));

    QLinearGradient cap(0, -8, 0, 9);
    cap.setColorAt(0, active() ? QColor("#8a949d") : QColor("#707b87"));
    cap.setColorAt(.28, QColor("#4b5560"));
    cap.setColorAt(1, QColor("#30363c"));
    p.setPen(QPen(theme::edge, 1.2));
    p.setBrush(cap);
    p.drawEllipse(QPointF(), 8.4, 8.4);
    if (large) {
        p.setPen(QPen(QColor(255, 255, 255, 75), .45));
        p.drawEllipse(QPointF(), 7.65, 7.65);
    }
    p.rotate(-135 + fraction() * 270);
    p.setPen(QPen(theme::ink, 1.8, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(0, -7), QPointF(0, -3));
}

AMStepButton::AMStepButton(int step, QWidget *parent)
    : QAbstractButton(parent), groupB((step / 4) % 2)
{
    setCheckable(true);
    setAttribute(Qt::WA_Hover);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setAccessibleName(am::text("Step %1", "Шаг %1").arg(step + 1));
}

void AMStepButton::setCurrent(bool value)
{
    if (current != value) {
        current = value;
        update();
    }
}

void AMStepButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QRectF box = QRectF(rect()).adjusted(1, 2, -1, -2);
    QColor base = groupB ? theme::stepB : theme::stepA;
    if (isChecked())
        base = groupB ? theme::orange : theme::amber;
    if (underMouse() || current)
        base = base.lighter(125);
    p.setPen(Qt::NoPen);
    p.setBrush(theme::edge);
    p.drawRoundedRect(box.adjusted(0, 0, 0, 1), 3, 3);
    if (isDown())
        box.adjust(0, 1, 0, 0);
    QLinearGradient face(0, box.top(), 0, box.bottom());
    face.setColorAt(0, base.lighter(125));
    face.setColorAt(.15, base.lighter(105));
    face.setColorAt(.78, base);
    face.setColorAt(1, base.darker(130));
    p.setBrush(face);
    p.setPen(current ? theme::ink : (hasFocus() ? theme::blue : theme::edge));
    p.drawRoundedRect(box, 3, 3);
    p.setPen(QColor(255, 255, 255, isChecked() ? 140 : 32));
    p.drawLine(box.topLeft() + QPointF(3, 1.5), box.topRight() + QPointF(-3, 1.5));
}

AMFader::AMFader(QWidget *parent) : AMValueControl(0, 1.25, 1, parent)
{
    setLabel(text("Gain", "Усиление"));
}

void AMFader::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const int x = width() / 2, travel = height() - 20;
    for (int i = 0; i <= 20; ++i) {
        const int y = 10 + qRound(travel * i / 20.);
        p.setPen(i == 4 ? theme::amber : theme::dim);
        p.drawLine(x - (i % 4 ? 6 : 10), y, x + (i % 4 ? 6 : 10), y);
    }
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(theme::line);
    p.setBrush(theme::edge);
    p.drawRoundedRect(QRectF(x - 2.5, 7, 5, travel + 6), 2.5, 2.5);
    p.translate(x, 10 + qRound(travel * (1 - fraction())));
    const int half = std::clamp(width() / 3, 10, 20);
    const QRectF cap(-half, -9, 2 * half, 18);
    QLinearGradient chrome(0, -9, 0, 9);
    chrome.setColorAt(0, theme::ink);
    chrome.setColorAt(.4, theme::muted);
    chrome.setColorAt(.5, theme::dim);
    chrome.setColorAt(.85, theme::muted);
    chrome.setColorAt(1, theme::dim);
    p.setPen(active() ? theme::orange : theme::edge);
    p.setBrush(chrome);
    p.drawRoundedRect(cap, 3, 3);
    p.fillRect(QRect(1 - half, -1, 2 * half - 2, 3), theme::edge);
    p.fillRect(QRect(2 - half, 0, 2 * half - 4, 1), theme::amber);
}

AMLevelMeter::AMLevelMeter(QWidget *parent) : QWidget(parent) {}

void AMLevelMeter::setLevels(float left, float right)
{
    if (left == levels[0] && right == levels[1])
        return;
    levels[0] = left;
    levels[1] = right;
    update();
}

void AMLevelMeter::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), theme::edge);
    QLinearGradient ramp(0, height(), 0, 0);
    ramp.setColorAt(0, QColor("#419b66"));
    ramp.setColorAt(.66, theme::signal);
    ramp.setColorAt(.82, theme::amber);
    ramp.setColorAt(.96, theme::red);
    for (int side = 0; side < 2; ++side) {
        const int x = side * (width() / 2) + 1, w = width() / 2 - 2;
        const int h = qRound(std::sqrt(std::clamp(levels[side], 0.f, 1.f)) * (height() - 2));
        p.fillRect(x, 1, w, height() - 2, theme::surface);
        p.fillRect(x, height() - h - 1, w, h, ramp);
    }
    p.setPen(theme::edge);
    for (int y = height() - 4; y > 0; y -= 3)
        p.drawLine(0, y, width(), y);
}

AMTimelineRuler::AMTimelineRuler(QWidget *parent) : QWidget(parent)
{
    setFixedHeight(24);
    setCursor(Qt::PointingHandCursor);
    setFont(theme::font(10, true, true));
    setToolTip(text("Drag to seek", "Перетащите для перемотки"));
}

void AMTimelineRuler::fitBars(int count)
{
    bars = std::max(1, count);
    update();
}

void AMTimelineRuler::setPlayhead(int tick)
{
    if (playhead != tick) {
        playhead = tick;
        update();
    }
}

void AMTimelineRuler::setLoop(int startTick, int endTick, bool enabled)
{
    loopStart = startTick;
    loopEnd = endTick;
    looping = enabled;
    update();
}

void AMTimelineRuler::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), theme::surface);
    p.fillRect(0, height() - 1, width(), 1, theme::edge);
    const auto scale = pixelsPerBar();
    if (scale <= 0)
        return;
    const auto xAt = [scale](int tick) { return qRound(tick * scale / Bar); };
    if (looping && loopEnd > loopStart) {
        const int x = xAt(loopStart), w = xAt(loopEnd) - x;
        QColor wash = theme::orange;
        wash.setAlpha(22);
        p.fillRect(x, 0, w, height() - 1, wash);
        p.fillRect(x, 0, w, 2, theme::orange);
    }
    int stride = 1;
    while (stride * scale < 34)
        stride *= 2;
    for (int bar = 0; bar < bars; ++bar) {
        const int x = qRound(bar * scale);
        const bool major = bar % stride == 0;
        p.setPen(major ? theme::muted : theme::dim);
        p.drawLine(x, major ? 5 : 16, x, height() - 2);
        if (major)
            p.drawText(x + 5, 15, QString::number(bar + 1));
        if (scale >= 56) {
            p.setPen(theme::dim);
            for (int beat = 1; beat < 4; ++beat) {
                const int bx = x + qRound(beat * scale / 4);
                p.drawLine(bx, 18, bx, height() - 2);
            }
        }
    }
    if (playhead >= 0) {
        const int x = xAt(playhead);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(theme::green);
        p.setBrush(theme::green);
        p.drawPolygon(QPolygon{{x - 5, 1}, {x + 5, 1}, {x + 5, 6}, {x, 11}, {x - 5, 6}});
        p.drawLine(x, 10, x, height());
    }
}

void AMTimelineRuler::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
        mouseMoveEvent(event);
}

void AMTimelineRuler::mouseMoveEvent(QMouseEvent *event)
{
    if ((event->buttons() & Qt::LeftButton) && width() > 0)
        emit seekRequested(std::clamp(qRound(event->position().x() * Bar / pixelsPerBar()), 0, bars * Bar - 1));
}

}
