#pragma once

#include "core/Project.h"
#include <QSet>
#include <QWidget>

class QScrollBar;
class QToolButton;

namespace am {
class Session;

class PianoRollWindow final : public QWidget {
    Q_OBJECT
public:
    explicit PianoRollWindow(Session &session, QWidget *parent = nullptr);
    QSize sizeHint() const override { return {550, 320}; }
    void centerKeys();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void leaveEvent(QEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;

private:
    enum class Mode { Draw, Select, Erase };
    enum class Drag { Idle, Keys, Draw, Move, Resize, Erase, Box, Velocity };

    void sync();
    void updateHead();
    void audition(int pitch, int velocity);
    void eraseAt(QPoint pos);
    void moveSelection(int delta, int transpose);
    void finish(bool commit);
    int xAt(int tick) const;
    int tickAt(int x) const;
    int cellAt(int x, int interval) const;
    int pitchAt(int y) const;
    Note noteAt(QPoint pos) const;
    QRect noteRect(const Note &note) const;
    int hit(QPoint pos) const;
    bool onEdge(int index, int x) const;
    int velocityAt(int y) const;
    int handleY(int velocity) const;

    Session &session;
    QWidget *toolbar;
    std::array<QToolButton *, 3> modes;
    QToolButton *quantize;
    QToolButton *channels;
    QScrollBar *scroll;
    QRect grid;
    int rowHeight = 12;
    int pattern = -1, channel = -1, length = Bar, snap = Step;
    int head = -1, sounding = -1, active = -1, wheelRemainder = 0;
    Mode mode = Mode::Draw;
    Drag drag = Drag::Idle;
    QPoint anchor, cursorPos;
    QSet<int> selected;
    std::vector<Note> notes;
};
}
