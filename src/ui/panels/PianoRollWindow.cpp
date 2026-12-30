#include "ui/panels/PianoRollWindow.h"
#include "application/Session.h"
#include "ui/theme/Icons.h"

#include <QAction>
#include <QButtonGroup>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QScrollBar>
#include <QToolButton>
#include <QWheelEvent>
#include <algorithm>

namespace am {
namespace {
constexpr int Tools = 28, Ruler = 24, Keys = 56;
constexpr bool BlackKey[] = {false, true, false, true, false, false, true, false, true, false, true, false};

QString pitchName(int pitch)
{
    static constexpr const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return QString::fromLatin1(names[pitch % 12]) + QString::number(pitch / 12 - 1);
}
}

PianoRollWindow::PianoRollWindow(Session &session, QWidget *parent)
    : QWidget(parent), session(session), toolbar(new QWidget(this)),
      quantize(tool(Icon::Snap, text("Snap to grid", "Привязка к сетке"), toolbar)),
      channels(tool(Icon::Music, text("Channel", "Канал"), toolbar)),
      scroll(new QScrollBar(Qt::Vertical, this))
{
    setMinimumSize(320, 180);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAttribute(Qt::WA_OpaquePaintEvent);
    auto *layout = new QHBoxLayout(toolbar);
    layout->setContentsMargins(4, 2, 4, 2);
    layout->setSpacing(2);
    auto *tools = new QButtonGroup(this);
    auto addTool = [&](Icon glyph, const QString &label, const QString &tip, Mode value) {
        auto *button = modes[int(value)] = tool(glyph, tip, toolbar);
        button->setText(label);
        button->setFont(theme::font(12, true));
        button->setCheckable(true);
        button->setChecked(mode == value);
        tools->addButton(button);
        layout->addWidget(button);
        connect(button, &QToolButton::clicked, this, [this, value] {
            mode = value;
            setFocus();
        });
    };
    addTool(Icon::Pencil, text("Draw", "Рисовать"),
            text("Draw or move notes\nRight-click to erase",
                 "Рисуйте или перемещайте ноты\nУдаляйте правой кнопкой мыши"), Mode::Draw);
    addTool(Icon::Select, text("Select", "Выделить"),
            text("Select or move notes\nHold Shift to add to the selection",
                 "Выделяйте или перемещайте ноты\nУдерживайте Shift, чтобы добавить ноты к выделению"), Mode::Select);
    addTool(Icon::Remove, text("Erase", "Стереть"), text("Erase notes", "Удалить ноты"), Mode::Erase);
    layout->addSpacing(4);
    for (auto *button : {quantize, channels}) {
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setPopupMode(QToolButton::InstantPopup);
        button->setStyleSheet(QStringLiteral("QToolButton::menu-indicator {image:url(:/assets/down.svg);"
                                             "width:8px; height:5px; subcontrol-position:right center; right:4px;}"));
        button->setMenu(new QMenu(button));
        button->menu()->setFont(theme::font(12));
        layout->addWidget(button);
    }
    auto addSnap = [&](const QString &name, int ticks) {
        if (ticks == snap)
            quantize->setText(name);
        quantize->menu()->addAction(name, this, [this, name, ticks] {
            snap = ticks;
            quantize->setText(name);
            update();
        });
    };
    addSnap(text("1/4", "1/4"), PPQ);
    addSnap(text("1/2", "1/2"), PPQ * 2);
    addSnap(text("Step", "Шаг"), Step);
    addSnap(text("Half step", "Полшага"), Step / 2);
    addSnap(text("None", "Нет"), 1);
    for (int i = 0; i < ChannelCount; ++i)
        channels->menu()->addAction(icon(Icon::Music, theme::channel(i)), QString(), this,
                                   [this, i] { this->session.selectChannel(i); });
    layout->addStretch();
    connect(scroll, &QScrollBar::valueChanged, this, [this] { update(); });
    connect(&session, &Session::changed, this, &PianoRollWindow::sync);
    connect(&session, &Session::selectionChanged, this, &PianoRollWindow::sync);
    connect(&session, &Session::frame, this, &PianoRollWindow::updateHead);
    connect(&session, &Session::transportChanged, this, &PianoRollWindow::updateHead);
    sync();
}

void PianoRollWindow::sync()
{
    const bool switched = channel != session.currentChannel() || pattern != session.currentPattern();
    channel = session.currentChannel();
    pattern = session.currentPattern();
    const auto actions = channels->menu()->actions();
    for (int i = 0; i < ChannelCount; ++i)
        actions[i]->setText(channelLabel(i));
    channels->setText(actions[channel]->text());
    channels->setIcon(actions[channel]->icon());
    const auto &source = session.pattern();
    if (switched || length != source.steps * Step || notes != source.notes[channel]) {
        drag = Drag::Idle;
        active = sounding = -1;
        selected.clear();
        length = source.steps * Step;
        notes = source.notes[channel];
        if (switched || session.history()->count() == 0)
            centerKeys();
    }
    updateHead();
    update();
}

void PianoRollWindow::resizeEvent(QResizeEvent *)
{
    const bool wide = width() >= 620;
    for (auto *button : modes) {
        button->setToolButtonStyle(wide ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
        button->setFixedWidth(wide ? button->fontMetrics().horizontalAdvance(button->text()) + 38 : 24);
    }
    for (auto *button : {quantize, channels})
        button->setFont(theme::font(wide ? 12 : 10));
    quantize->setFixedWidth(wide ? 116 : 91);
    channels->setFixedWidth(wide ? 148 : 125);
    toolbar->setGeometry(0, 0, width(), Tools);
    const int center = grid.isEmpty() ? -1 : pitchAt(grid.top() + grid.height() / 2);
    const int available = height() - Tools - Ruler - std::clamp(height() / 6, 42, 84);
    // Keep at least an octave and a few extra keys in view when space permits.
    rowHeight = std::clamp(available / 16, 12, 20);
    const int rows = std::clamp(available / rowHeight, 1, 128);
    grid = QRect(Keys, Tools + Ruler, width() - Keys - 10, rows * rowHeight);
    scroll->setGeometry(grid.right() + 1, grid.top(), 10, grid.height());
    scroll->setRange(0, 128 - rows);
    scroll->setPageStep(rows);
    if (center < 0)
        centerKeys();
    else
        scroll->setValue(127 - center - rows / 2);
    updateHead();
}

void PianoRollWindow::centerKeys()
{
    int center = 60;
    if (!notes.empty()) {
        const auto [low, high] = std::minmax_element(notes.begin(), notes.end(),
            [](const Note &a, const Note &b) { return a.pitch < b.pitch; });
        center = (low->pitch + high->pitch) / 2;
    }
    scroll->setValue(127 - center - grid.height() / rowHeight / 2);
}

int PianoRollWindow::xAt(int tick) const
{
    return grid.left() + qRound(double(tick) * grid.width() / length);
}

int PianoRollWindow::tickAt(int x) const
{
    return qRound(double(x - grid.left()) * length / grid.width());
}

int PianoRollWindow::cellAt(int x, int interval) const
{
    const int start = std::clamp(tickAt(x), 0, length - 1) / interval * interval;
    // A grid line rounded to the left pixel still belongs to the new cell.
    return interval > 1 && start + interval < length && xAt(start + interval) <= x ? start + interval : start;
}

int PianoRollWindow::pitchAt(int y) const
{
    return 127 - scroll->value() - (std::clamp(y, grid.top(), grid.bottom()) - grid.top()) / rowHeight;
}

Note PianoRollWindow::noteAt(QPoint pos) const
{
    const int start = cellAt(pos.x(), snap);
    return {pitchAt(pos.y()), start, std::min(length - start, snap == 1 ? Step : snap), 100};
}

QRect PianoRollWindow::noteRect(const Note &n) const
{
    const int left = xAt(n.start_tick);
    const int w = std::max(3, xAt(n.start_tick + n.duration) - left - 1);
    return {std::min(left, grid.right() - w + 1), grid.top() + (127 - scroll->value() - n.pitch) * rowHeight,
            w, rowHeight - 1};
}

int PianoRollWindow::handleY(int velocity) const
{
    return height() - 5 - qRound((velocity - 1) * (height() - grid.bottom() - 13) / 126.0);
}

int PianoRollWindow::velocityAt(int y) const
{
    return std::clamp(1 + qRound(126.0 * (height() - 5 - y) / (height() - grid.bottom() - 13)), 1, 127);
}

void PianoRollWindow::updateHead()
{
    const auto &state = session.transport();
    const int tick = session.patternTick();
    const int next = (state.playing || state.tick) && tick >= 0 ? xAt(tick) : -1;
    if (next == head)
        return;
    for (int x : {head, next})
        if (x >= 0)
            update(x - 5, Tools, 11, height() - Tools);
    head = next;
}

void PianoRollWindow::paintEvent(QPaintEvent *event)
{
    QPainter p(this);
    p.fillRect(event->rect(), theme::inset);
    const bool inGrid = grid.contains(cursorPos);
    const int hoverPitch = grid.adjusted(-Keys, 0, 0, 0).contains(cursorPos) ? pitchAt(cursorPos.y()) : -1;
    const int hoverStep = inGrid ? cellAt(cursorPos.x(), Step) : -1;
    const int cellWidth = grid.width() * Step / length;
    const QColor accent = theme::channel(channel);
    if (event->rect().top() < Tools) {
        p.fillRect(0, 0, width(), Tools, theme::console);
        p.setFont(theme::font(12, true));
        p.setPen(theme::silver);
        const int left = channels->geometry().right() + 12;
        if (width() > left + 60)
            p.drawText(QRect(left, 0, width() - left - 10, Tools), Qt::AlignRight | Qt::AlignVCenter,
                       p.fontMetrics().elidedText(QString::fromStdString(session.pattern().name),
                                                  Qt::ElideRight, width() - left - 10));
    }
    p.fillRect(0, Tools, width(), Ruler, theme::graphite);
    p.fillRect(0, grid.bottom() + 1, width(), 2, theme::hairline);
    p.fillRect(Keys, handleY(64), grid.width(), 1, theme::stepA);
    const QFont pitchFont = theme::font(std::clamp(rowHeight - 3, 10, 12), true, true);
    p.setFont(pitchFont);
    const int topPitch = pitchAt(grid.top());
    for (int row = 0; row < grid.height() / rowHeight; ++row) {
        const int y = grid.top() + row * rowHeight, pitch = topPitch - row;
        const bool black = BlackKey[pitch % 12];
        const bool c = pitch % 12 == 0;
        const bool lit = sounding == pitch || hoverPitch == pitch;
        p.fillRect(Keys, y, grid.width(), rowHeight, black ? QColor("#15191D") : theme::console);
        if (lit)
            p.fillRect(Keys, y, grid.width(), rowHeight, QColor(255, 140, 36, 28));
        p.fillRect(Keys, y + rowHeight - 1, grid.width(), 1, c ? theme::dim : theme::graphite);
        if (event->rect().left() >= Keys)
            continue;
        p.fillRect(0, y, Keys - 2, rowHeight, c ? theme::ink : QColor("#C1CAD1"));
        if (black) {
            p.fillRect(0, y + rowHeight / 2, Keys - 2, 1, theme::dim);
            p.fillRect(0, y, Keys - 14, rowHeight, theme::edge);
            p.fillRect(0, y + 1, Keys - 16, rowHeight - 3, theme::panel);
        } else if (c || pitch % 12 == 5) {
            p.fillRect(0, y + rowHeight - 1, Keys - 2, 1, theme::dim);
        }
        if (lit)
            p.fillRect(0, y, Keys - (black ? 14 : 2), rowHeight, theme::orange);
        if (pitch == 60)
            p.fillRect(Keys - 6, y, 4, rowHeight - 1, theme::orange);
        p.setPen(black && !lit ? theme::silver : theme::inset);
        p.drawText(QRect(0, y, Keys - (black ? 14 : 2), rowHeight), Qt::AlignCenter, pitchName(pitch));
    }
    p.setFont(theme::font(11, true));
    p.setPen(theme::silver);
    p.drawText(QRect(0, Tools, Keys, Ruler), Qt::AlignCenter, text("Step", "Шаг"));
    p.drawText(QRect(0, grid.bottom() + 8, Keys, 15), Qt::AlignCenter, text("Velocity", "Сила"));
    p.fillRect(Keys - 2, grid.top(), 2, height(), theme::edge);
    if (selected.size() == 1) {
        p.setPen(theme::orange);
        p.drawText(QRect(0, grid.bottom() + 22, Keys, 15), Qt::AlignCenter,
                   QString::number(notes[*selected.cbegin()].velocity));
    }

    p.setFont(theme::font(cellWidth >= 20 ? 12 : 10, true, true));
    for (int tick = 0; tick < length; tick += Step) {
        const int x = xAt(tick);
        const int w = xAt(tick + Step) - x;
        const bool beat = tick % PPQ == 0;
        if (beat && (tick / PPQ) % 2 == 0)
            p.fillRect(x, Tools, xAt(tick + PPQ) - x, height(), QColor(180, 200, 220, 10));
        if (tick == hoverStep) {
            p.fillRect(x, grid.top(), w, height(), QColor(255, 140, 36, 18));
            if (cellWidth >= 15)
                p.fillRect(x, Tools, w, Ruler, theme::orange);
        }
        p.fillRect(x, Tools, 1, height(), tick % Bar == 0 ? theme::silver : beat ? theme::dim : theme::stepA);
        if (snap == Step / 2)
            p.fillRect(xAt(tick + Step / 2), grid.top(), 1, height(), theme::surface);
    }
    // Stagger the numbers rather than dropping steps in a narrow two-bar dock.
    for (int tick = 0; tick < length; tick += Step) {
        const int x = xAt(tick);
        const int w = xAt(tick + Step) - x;
        QRect label(x, Tools, w, Ruler);
        if (cellWidth < 15)
            label = QRect(x + w / 2 - 7, Tools + (tick / Step % 2) * Ruler / 2, 14, Ruler / 2);
        p.setPen(tick == hoverStep ? (cellWidth < 15 ? theme::ink : theme::inset)
                                   : tick % PPQ == 0 ? theme::orange : theme::silver);
        p.drawText(label, Qt::AlignCenter, QString::number(tick / Step + 1));
    }
    if (inGrid && drag == Drag::Idle && mode == Mode::Draw && hit(cursorPos) < 0) {
        p.setPen(theme::orange);
        p.setBrush(QColor(255, 140, 36, 42));
        p.drawRect(noteRect(noteAt(cursorPos)).adjusted(0, 0, -1, -1));
    }
    p.setFont(pitchFont);
    p.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i < int(notes.size()); ++i) {
        const auto &note = notes[i];
        const QRect r = noteRect(note);
        if (r.right() + 4 < event->rect().left() || r.left() - 4 > event->rect().right())
            continue;
        const bool chosen = selected.contains(i);
        const QColor color = accent.lighter(chosen ? 130 : 105);
        if (grid.intersects(r)) {
            p.setPen(chosen ? theme::ink : accent.lighter(120));
            p.setBrush(color);
            p.drawRoundedRect(QRectF(r).adjusted(.5, .5, -.5, -.5), 2, 2);
            if (r.width() >= 12)
                p.fillRect(r.right() - 3, r.top() + 3, 1, r.height() - 6, color.darker(155));
            const QString name = pitchName(note.pitch);
            if (r.width() >= p.fontMetrics().horizontalAdvance(name) + 9) {
                p.setPen(theme::inset);
                p.drawText(r.adjusted(4, 0, 0, 0), Qt::AlignVCenter, name);
            }
        }
        const int y = handleY(note.velocity);
        p.fillRect(r.left(), y, 3, height() - y, color.darker(120));
        p.setPen(chosen ? theme::ink : theme::inset);
        p.setBrush(color);
        p.drawEllipse(QPoint(r.left() + 1, y), 4, 4);
    }
    if (drag == Drag::Box) {
        p.setPen(theme::blue);
        p.setBrush(QColor(74, 144, 226, 45));
        p.drawRect(QRect(anchor, cursorPos).normalized().intersected(grid));
    }
    if (head >= 0) {
        p.fillRect(head, Tools + 6, 1, height(), theme::green);
        p.setPen(Qt::NoPen);
        p.setBrush(theme::green);
        p.drawPolygon(QPolygon{{head - 4, Tools}, {head + 4, Tools}, {head, Tools + 7}});
    }
}

int PianoRollWindow::hit(QPoint pos) const
{
    if (pos.y() > grid.bottom()) {
        int closest = -1, best = 10000;
        for (int i = 0; i < int(notes.size()); ++i) {
            const int dx = std::abs(noteRect(notes[i]).left() + 1 - pos.x());
            if (dx > 5)
                continue;
            const int score = dx * 10 + std::abs(handleY(notes[i].velocity) - pos.y());
            if (score < best || (score == best && selected.contains(i))) {
                closest = i;
                best = score;
            }
        }
        return closest;
    }
    if (grid.contains(pos))
        for (int i = int(notes.size()) - 1; i >= 0; --i)
            // Include the one-pixel grid separator in the note's hit area.
            if (noteRect(notes[i]).adjusted(0, 0, 1, 1).contains(pos))
                return i;
    return -1;
}

bool PianoRollWindow::onEdge(int index, int x) const
{
    const QRect r = noteRect(notes[index]);
    return r.right() - x < std::clamp(r.width() / 3, 1, 5);
}

void PianoRollWindow::audition(int pitch, int velocity)
{
    if (pitch == sounding)
        return;
    sounding = pitch;
    session.preview(channel, pitch, velocity);
}

void PianoRollWindow::eraseAt(QPoint pos)
{
    const int i = hit(pos);
    if (i >= 0 && grid.contains(pos))
        notes.erase(notes.begin() + i);
}

void PianoRollWindow::mousePressEvent(QMouseEvent *event)
{
    if (drag != Drag::Idle || (event->button() != Qt::LeftButton && event->button() != Qt::RightButton))
        return;
    setFocus();
    anchor = cursorPos = event->pos();
    const int x = anchor.x(), y = anchor.y();
    active = hit(anchor);
    if (y < grid.top()) {
        if (y >= Tools && x >= Keys) {
            if (session.transport().song)
                session.setSong(false);
            session.seek(std::clamp(tickAt(x), 0, length - 1));
        }
        return;
    }
    if (x < Keys && y <= grid.bottom()) {
        drag = Drag::Keys;
        audition(pitchAt(y), 100);
    } else if (y > grid.bottom()) {
        if (active < 0)
            return;
        drag = Drag::Velocity;
        selected = {active};
        if (std::abs(y - handleY(notes[active].velocity)) > 3)
            notes[active].velocity = velocityAt(y);
    } else if (!grid.contains(anchor)) {
        return;
    } else if (event->button() == Qt::RightButton || mode == Mode::Erase) {
        drag = Drag::Erase;
        selected.clear();
        eraseAt(anchor);
    } else if (active >= 0) {
        if (event->modifiers() & Qt::ShiftModifier) {
            if (!selected.remove(active))
                selected.insert(active);
        } else {
            if (!selected.contains(active))
                selected = {active};
            drag = onEdge(active, x) ? Drag::Resize : Drag::Move;
        }
        audition(notes[active].pitch, notes[active].velocity);
    } else if (mode == Mode::Select) {
        drag = Drag::Box;
        selected.clear();
    } else {
        drag = Drag::Draw;
        active = int(notes.size());
        notes.push_back(noteAt(anchor));
        selected = {active};
        audition(pitchAt(y), 100);
    }
    update();
}

void PianoRollWindow::leaveEvent(QEvent *event)
{
    if (drag == Drag::Idle) {
        cursorPos = {};
        update();
    }
    QWidget::leaveEvent(event);
}

void PianoRollWindow::moveSelection(int delta, int transpose)
{
    const auto &source = session.pattern().notes[channel];
    for (int i : selected) {
        const Note &n = source[i];
        delta = std::clamp(delta, -n.start_tick, length - n.start_tick - n.duration);
        transpose = std::clamp(transpose, -n.pitch, 127 - n.pitch);
    }
    for (int i : selected) {
        notes[i].start_tick = source[i].start_tick + delta;
        notes[i].pitch = source[i].pitch + transpose;
    }
}

void PianoRollWindow::mouseMoveEvent(QMouseEvent *event)
{
    cursorPos = event->pos();
    const int x = cursorPos.x(), y = cursorPos.y();
    switch (drag) {
    case Drag::Idle: {
        const int i = hit(cursorPos);
        if (i >= 0 && y > grid.bottom())
            setCursor(Qt::SizeVerCursor);
        else if (i >= 0 && mode != Mode::Erase)
            setCursor(onEdge(i, x) ? Qt::SizeHorCursor : Qt::SizeAllCursor);
        else
            setCursor(grid.contains(cursorPos) ? Qt::CrossCursor : Qt::ArrowCursor);
        break;
    }
    case Drag::Keys:
        audition(pitchAt(y), 100);
        break;
    case Drag::Erase:
        eraseAt(cursorPos);
        break;
    case Drag::Box: {
        selected.clear();
        const QRect box = QRect(anchor, cursorPos).normalized().intersected(grid);
        for (int i = 0; i < int(notes.size()); ++i)
            if (box.intersects(noteRect(notes[i])))
                selected.insert(i);
        break;
    }
    case Drag::Velocity:
        notes[active].velocity = velocityAt(y);
        break;
    case Drag::Draw:
    case Drag::Resize: {
        auto &n = notes[active];
        const int end = qRound(double(tickAt(x)) / snap) * snap;
        n.duration = std::clamp(end - n.start_tick, std::min(snap, length - n.start_tick), length - n.start_tick);
        break;
    }
    case Drag::Move: {
        moveSelection(qRound(double(tickAt(x) - tickAt(anchor.x())) / snap) * snap,
                      pitchAt(y) - pitchAt(anchor.y()));
        audition(notes[active].pitch, notes[active].velocity);
        break;
    }
    }
    update();
}

void PianoRollWindow::finish(bool commit)
{
    const Drag gesture = drag;
    drag = Drag::Idle;
    sounding = active = -1;
    if (!commit) {
        notes = session.pattern().notes[channel];
        selected.clear();
    } else if (notes != session.pattern().notes[channel]) {
        QString label;
        switch (gesture) {
        case Drag::Draw: label = text("Draw note", "Добавить ноту"); break;
        case Drag::Erase: label = text("Erase notes", "Удалить ноты"); break;
        case Drag::Resize: label = text("Resize note", "Изменить длину ноты"); break;
        case Drag::Velocity: label = text("Note velocity", "Сила нажатия"); break;
        default: label = text("Move notes", "Переместить ноты"); break;
        }
        session.edit(label, [this](Project &p) { p.patterns[pattern].notes[channel] = notes; });
    }
    update();
}

void PianoRollWindow::mouseReleaseEvent(QMouseEvent *)
{
    finish(true);
}

void PianoRollWindow::wheelEvent(QWheelEvent *event)
{
    wheelRemainder += event->pixelDelta().isNull() ? event->angleDelta().y() * rowHeight / 40 : event->pixelDelta().y();
    scroll->setValue(scroll->value() - wheelRemainder / rowHeight);
    wheelRemainder %= rowHeight;
    event->accept();
}

void PianoRollWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        finish(false);
    } else if (drag == Drag::Idle && event->key() == Qt::Key_Home) {
        centerKeys();
    } else if (drag == Drag::Idle && !selected.isEmpty() &&
               event->key() >= Qt::Key_Left && event->key() <= Qt::Key_Down) {
        const int key = event->key();
        const int interval = event->modifiers() & Qt::ShiftModifier ? 12 : 1;
        moveSelection(key == Qt::Key_Left ? -snap : key == Qt::Key_Right ? snap : 0,
                      key == Qt::Key_Up ? interval : key == Qt::Key_Down ? -interval : 0);
        finish(true);
    } else if (drag == Drag::Idle && event->matches(QKeySequence::SelectAll)) {
        for (int i = 0; i < int(notes.size()); ++i)
            selected.insert(i);
        update();
    } else if (drag == Drag::Idle && (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace)) {
        drag = Drag::Erase;
        for (int i = int(notes.size()) - 1; i >= 0; --i)
            if (selected.contains(i))
                notes.erase(notes.begin() + i);
        selected.clear();
        finish(true);
    } else {
        QWidget::keyPressEvent(event);
    }
}
}
