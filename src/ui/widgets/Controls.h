#pragma once

#include "ui/theme/Theme.h"
#include <QAbstractButton>

namespace am {

// Updating the display from the project is silent. Only gestures emit valueEdited.
class AMValueControl : public QWidget {
    Q_OBJECT
public:
    double value() const { return current; }
    void setValue(double value);
    void setLabel(const QString &name);

signals:
    void valueEdited(double value);

protected:
    AMValueControl(double minimum, double maximum, double initial, QWidget *parent);
    double fraction() const { return (current - low) / (high - low); }
    bool active() const { return dragging || underMouse() || hasFocus(); }
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void enterEvent(QEnterEvent *) override { update(); }
    void leaveEvent(QEvent *) override { update(); }
    const double low, high, neutral;

private:
    void adjust(double value);
    double current;
    double lastY = 0;
    bool dragging = false;
};

class AMRotaryKnob final : public AMValueControl {
    Q_OBJECT
public:
    AMRotaryKnob(double minimum, double maximum, double initial, QColor color,
                 QWidget *parent = nullptr);
    QSize sizeHint() const override { return {24, 24}; }
private:
    void paintEvent(QPaintEvent *) override;
    QColor accent;
};

class AMStepButton final : public QAbstractButton {
    Q_OBJECT
public:
    explicit AMStepButton(int step, QWidget *parent = nullptr);
    void setCurrent(bool value);
    QSize sizeHint() const override { return {20, 28}; }
private:
    void paintEvent(QPaintEvent *) override;
    bool groupB, current = false;
};

class AMFader final : public AMValueControl {
    Q_OBJECT
public:
    explicit AMFader(QWidget *parent = nullptr);
    QSize sizeHint() const override { return {24, 110}; }
private:
    void paintEvent(QPaintEvent *) override;
};

class AMLevelMeter final : public QWidget {
    Q_OBJECT
public:
    explicit AMLevelMeter(QWidget *parent = nullptr);
    void setLevels(float left, float right);
    QSize sizeHint() const override { return {12, 110}; }
private:
    void paintEvent(QPaintEvent *) override;
    float levels[2]{};
};

class AMTimelineRuler final : public QWidget {
    Q_OBJECT
public:
    explicit AMTimelineRuler(QWidget *parent = nullptr);
    void fitBars(int count);
    void setPlayhead(int tick);
    void setLoop(int startTick, int endTick, bool enabled = true);
signals:
    void seekRequested(int tick);
private:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    double pixelsPerBar() const { return double(width()) / bars; }
    int bars = 1, playhead = -1, loopStart = 0, loopEnd = 0;
    bool looping = false;
};

}
