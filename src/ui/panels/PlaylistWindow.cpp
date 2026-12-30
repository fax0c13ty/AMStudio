#include "PlaylistWindow.h"
#include "application/Session.h"
#include "ui/theme/Icons.h"

#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QButtonGroup>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

namespace am {
namespace {
constexpr int Header = 88, Ruler = 21, Row = 38, Bars = 64;

QColor trackColour(int track)
{
    static const QColor colours[] = {
        "#8dbb88", "#78aada", "#da9b72", "#ae92d7",
        "#6fc5b5", "#d6808d", "#d2b76d", "#8d99dc"
    };
    return colours[track % 8];
}

QString droppedFile(const QMimeData *mime)
{
    for (const auto &url : mime->urls()) {
        const auto file = url.toLocalFile();
        const auto suffix = QFileInfo(file).suffix().toLower();
        if (suffix == "wav" || suffix == "ogg" || suffix == "mp3")
            return file;
    }
    return {};
}

class Timeline final : public QAbstractScrollArea {
public:
    explicit Timeline(Session &session, QWidget *parent)
        : QAbstractScrollArea(parent), s(session)
    {
        setFrameShape(NoFrame);
        setFocusPolicy(Qt::StrongFocus);
        setAcceptDrops(true);
        setMouseTracking(true);
        viewport()->setStatusTip(text("Click to add, drag to move, right-click to delete. Drag on the ruler to loop.",
                                      "ЛКМ добавляет и перемещает клипы, ПКМ удаляет. Выделите цикл на линейке."));
        connect(&s, &Session::changed, this, [this] {
            if (selected >= int(s.project().clips.size())
                || (selected >= 0 && s.project().clips[selected] != original)) {
                selected = -1;
                moving = false;
            }
            viewport()->update();
        });
        connect(&s, &Session::transportChanged, viewport(), qOverload<>(&QWidget::update));
        // The playlist may still be hidden when the beat editor adds a clip.
        connect(&s, &Session::clipAdded, this, [this](int index) {
            if (index < 0 || index >= int(s.project().clips.size()))
                return;
            // A later pattern selection must win over this queued scroll.
            select(index, false);
            const QRect clip = bounds(original);
            if (clip.left() < Header || clip.right() >= viewport()->width())
                horizontalScrollBar()->setValue(original.start_tick * barWidth / Bar - barWidth);
            if (clip.top() < Ruler || clip.bottom() >= viewport()->height())
                verticalScrollBar()->setValue((original.track - 1) * Row);
        }, Qt::QueuedConnection);
        connect(&s, &Session::frame, this, [this] {
            const int tick = s.transport().tick;
            if (tick == lastTick)
                return;
            for (int t : {lastTick, tick})
                viewport()->update(xAt(t) - 6, 0, 13, viewport()->height());
            lastTick = tick;
        });
    }

    bool draw = true;
    int snap = PPQ;

    void add(int track, int tick, const QString &path = {})
    {
        PlaylistClip clip;
        clip.track = track;
        clip.pattern = s.currentPattern();
        clip.duration = path.isEmpty() ? s.pattern().steps * Step : Bar;
        clip.start_tick = std::clamp(tick, 0, Bars * Bar - clip.duration);
        clip.audioPath = path.toStdString();
        s.edit(text("Add clip", "Добавить клип"), [clip](Project &p) { p.clips.push_back(clip); });
        select(int(s.project().clips.size()) - 1);
    }

    void importFile()
    {
        const auto path = QFileDialog::getOpenFileName(this, text("Add audio", "Добавить аудио"), {},
                                                      text("Audio", "Аудио") + " (*.wav *.ogg *.mp3)");
        if (!path.isEmpty())
            add(activeTrack, quantise(s.transport().tick), path);
    }

    void remove()
    {
        if (selected < 0)
            return;
        const int index = selected;
        selected = -1;
        moving = false;
        s.edit(text("Remove clip", "Удалить клип"), [index](Project &p) {
            p.clips.erase(p.clips.begin() + index);
        });
    }

private:
    Session &s;
    int barWidth = 64, activeTrack = 0, selected = -1, lastTick = 0;
    bool moving = false, ruling = false, trimming = false, dropping = false;
    PlaylistClip original, ghost;
    int loopA = 0, loopB = 0, grabOffset = 0;

    int xAt(int tick) const { return Header + qRound(double(tick) * barWidth / Bar) - horizontalScrollBar()->value(); }
    int yAt(int track) const { return Ruler + track * Row - verticalScrollBar()->value(); }
    int tickAt(int x) const { return qRound(double(x - Header + horizontalScrollBar()->value()) * Bar / barWidth); }
    int trackAt(int y) const { return std::clamp((y - yAt(0)) / Row, 0, TrackCount - 1); }
    int quantise(int tick) const { return std::clamp(qRound(double(tick) / snap) * snap, 0, Bars * Bar); }
    QRect bounds(const PlaylistClip &clip) const
    {
        const int x = xAt(clip.start_tick);
        return {x, yAt(clip.track) + 1, std::max(3, xAt(clip.start_tick + clip.duration) - x - 1), Row - 3};
    }

    void resizeEvent(QResizeEvent *) override
    {
        const int w = std::max(1, viewport()->width() - Header);
        const int h = std::max(1, viewport()->height() - Ruler);
        barWidth = std::clamp(w / 8, 60, 108);
        horizontalScrollBar()->setPageStep(w);
        horizontalScrollBar()->setSingleStep(barWidth / 4);
        horizontalScrollBar()->setRange(0, Bars * barWidth - w);
        verticalScrollBar()->setPageStep(h);
        verticalScrollBar()->setSingleStep(Row);
        verticalScrollBar()->setRange(0, TrackCount * Row - h);
    }

    void scrollContentsBy(int, int) override { viewport()->update(); }

    void paintClip(QPainter &p, const PlaylistClip &clip, bool highlight)
    {
        const QRect r = bounds(clip);
        if (!r.intersects(viewport()->rect()))
            return;
        const bool audio = !clip.audioPath.empty();
        const auto &project = s.project();
        const QColor colour = trackColour(clip.track);
        p.save();
        p.setClipRect(r, Qt::IntersectClip);
        p.fillRect(r, colour.darker(250));
        p.fillRect(r.left(), r.top(), r.width(), 14, colour);
        const QString label = audio ? QFileInfo(QString::fromStdString(clip.audioPath)).fileName()
                                    : QString::fromStdString(project.patterns[clip.pattern].name);
        p.setPen(theme::edge);
        p.drawText(r.adjusted(4, 1, -2, 0), Qt::AlignLeft | Qt::AlignTop, label);
        if (audio) {
            icon(Icon::Wave, colour).paint(&p, r.left() + 4, r.top() + 15, 18, 18);
            for (int i : {3, 6})
                p.fillRect(r.right() - i, r.top() + 19, 1, 11, colour);
        } else {
            const auto &notes = project.patterns[clip.pattern].notes;
            const bool melodic = std::all_of(notes.begin(), notes.end() - 1,
                                             [](const auto &row) { return row.empty(); });
            int low = 127, high = 0;
            if (melodic) {
                for (const auto &note : notes.back()) {
                    low = std::min(low, note.pitch);
                    high = std::max(high, note.pitch);
                }
            }
            for (int channel = 0; channel < ChannelCount; ++channel) {
                for (const auto &note : notes[channel]) {
                    const int left = xAt(clip.start_tick + note.start_tick);
                    const int width = std::max(2, xAt(clip.start_tick + note.start_tick + note.duration) - left - 1);
                    const int lane = melodic ? (high - note.pitch) * 15 / std::max(1, high - low) : channel * 4;
                    p.fillRect(left + 1, r.top() + 16 + lane, width, 2, colour.lighter(137));
                }
            }
        }
        if (highlight) {
            p.setPen(QPen(theme::orange, 2));
            p.setBrush(Qt::NoBrush);
            p.drawRect(r.adjusted(1, 1, -1, -1));
        }
        p.restore();
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(viewport());
        const auto &project = s.project();
        const int w = viewport()->width(), h = viewport()->height();
        p.fillRect(viewport()->rect(), theme::surface);
        p.setFont(theme::font(10, true));
        p.save();
        p.setClipRect(Header, 0, w - Header, h);
        const int start = ruling ? std::min(loopA, loopB) : project.loopStart;
        const int end = ruling ? std::max(loopA, loopB) : project.loopEnd;
        p.fillRect(Header, 0, w - Header, Ruler, theme::stepA);
        const auto loopColour = ruling || s.transport().loop ? theme::orange : theme::dim;
        p.fillRect(xAt(start), 0, xAt(end) - xAt(start), Ruler, loopColour.darker(270));
        p.fillRect(xAt(start), Ruler - 2, xAt(end) - xAt(start), 2, loopColour);
        for (int bar = horizontalScrollBar()->value() / barWidth; bar < Bars && xAt(bar * Bar) < w; ++bar) {
            const int x = xAt(bar * Bar);
            p.fillRect(x, Ruler, barWidth, h, bar % 2 ? theme::panel : theme::surface);
            for (int beat = 1; beat < 4; ++beat)
                p.fillRect(xAt(bar * Bar + beat * PPQ), Ruler, 1, h, QColor(255, 255, 255, 9));
            p.fillRect(x, 0, 1, h, theme::edge);
            p.setPen(theme::ink);
            p.drawText(x + 5, 14, QString::number(bar + 1));
        }
        p.restore();
        p.setClipRect(0, Ruler, w, h - Ruler);
        const bool solo = std::any_of(project.tracks.begin(), project.tracks.end(),
                                      [](const Track &t) { return t.solo; });
        for (int i = 0; i < TrackCount; ++i) {
            const int y = yAt(i);
            const Track &t = project.tracks[i];
            if (y + Row < Ruler || y >= h)
                continue;
            p.fillRect(0, y, Header, Row, activeTrack == i ? theme::stepB : theme::stepA);
            p.fillRect(0, y, 4, Row, trackColour(i));
            p.setPen(theme::ink);
            p.drawText(9, y + 14, text("Track %1", "Трек %1").arg(i + 1));
            for (int b = 0; b < 2; ++b) {
                const QRect button(8 + b * 21, y + 19, 19, 14);
                const bool on = b ? t.solo : t.mute;
                p.fillRect(button, on ? (b ? theme::amber : theme::red) : theme::panel);
                p.setPen(on ? theme::edge : theme::muted);
                p.drawText(button, Qt::AlignCenter, b ? "S" : "M");
            }
            const bool audible = !t.mute && (!solo || t.solo);
            p.setBrush(audible ? theme::green : theme::dim);
            p.setPen(theme::edge);
            p.drawEllipse(QPoint(Header - 12, y + 10), 4, 4);
            p.fillRect(0, y + Row - 1, w, 1, theme::edge);
        }
        p.setClipRect(Header, Ruler, w - Header, h - Ruler);
        for (int i = 0; i < int(project.clips.size()); ++i) {
            if (!moving || i != selected)
                paintClip(p, project.clips[i], i == selected);
        }
        if (moving || dropping)
            paintClip(p, ghost, true);
        for (int i = 0; i < TrackCount; ++i) {
            const auto &t = project.tracks[i];
            if (t.mute || (solo && !t.solo))
                p.fillRect(Header, yAt(i), w, Row, QColor(15, 18, 20, 145));
        }
        p.setClipping(false);
        p.fillRect(0, 0, Header, Ruler, theme::panel);
        p.setPen(theme::muted);
        p.drawText(9, 14, text("TRACKS", "ТРЕКИ"));
        const int head = xAt(s.transport().tick);
        if (head >= Header && head < w) {
            p.fillRect(head, 0, 1, h, theme::green);
            p.setPen(Qt::NoPen);
            p.setBrush(theme::green);
            p.drawPolygon(QPolygon{{head - 5, 0}, {head + 5, 0}, {head, 8}});
        }
    }

    void select(int index, bool followPattern = true)
    {
        selected = index;
        if (index >= 0) {
            original = s.project().clips[index];
            activeTrack = original.track;
            if (followPattern && original.audioPath.empty())
                s.selectPattern(original.pattern);
        }
        viewport()->update();
    }

    int clipAt(QPoint pos) const
    {
        const auto &clips = s.project().clips;
        for (int i = int(clips.size()) - 1; i >= 0; --i)
            if (bounds(clips[i]).contains(pos))
                return i;
        return -1;
    }

    bool trimHandle(int index, int x) const
    {
        const auto &clip = s.project().clips[index];
        const auto r = bounds(clip);
        return !clip.audioPath.empty() && x > r.right() - std::min(8, r.width() / 2);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        const auto press = event->pos();
        const bool left = event->button() == Qt::LeftButton;
        if (press.y() < Ruler) {
            if (left && press.x() >= Header) {
                ruling = true;
                loopA = loopB = quantise(tickAt(press.x()));
            }
            return;
        }
        if (press.y() >= yAt(TrackCount))
            return;
        activeTrack = trackAt(press.y());
        if (press.x() < Header) {
            const bool solo = press.x() >= 29 && press.x() < 48;
            if (left && ((press.y() >= yAt(activeTrack) + 18 && press.x() >= 8 && press.x() < 48)
                         || press.x() >= Header - 22)) {
                s.edit(solo ? text("Solo track", "Соло трека") : text("Mute track", "Отключить трек"),
                       [track = activeTrack, solo](Project &p) {
                    auto &flag = solo ? p.tracks[track].solo : p.tracks[track].mute;
                    flag = !flag;
                });
            }
            viewport()->update();
            return;
        }
        const int index = clipAt(press);
        if (index >= 0) {
            select(index);
            if (event->button() == Qt::RightButton)
                remove();
            else if (left) {
                moving = true;
                trimming = trimHandle(index, press.x());
                grabOffset = tickAt(press.x()) - original.start_tick;
                ghost = original;
            }
        } else if (left && draw)
            add(activeTrack, tickAt(press.x()) / snap * snap);
        else
            select(-1);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        const QPoint pos = event->pos();
        if (ruling) {
            loopB = quantise(tickAt(pos.x()));
        } else if (moving && trimming) {
            const int end = quantise(tickAt(pos.x()));
            ghost.duration = std::min(std::max(end - original.start_tick, Step), Bars * Bar - original.start_tick);
        } else if (moving) {
            ghost.start_tick = std::min(quantise(tickAt(pos.x()) - grabOffset), Bars * Bar - ghost.duration);
            ghost.track = trackAt(pos.y());
        } else {
            const int index = clipAt(pos);
            viewport()->setCursor(pos.x() < Header ? Qt::ArrowCursor :
                                  pos.y() < Ruler ? Qt::PointingHandCursor :
                                  index >= 0 ? (trimHandle(index, pos.x()) ? Qt::SizeHorCursor : Qt::OpenHandCursor) :
                                  draw ? Qt::CrossCursor : Qt::ArrowCursor);
            return;
        }
        viewport()->update();
    }

    void mouseReleaseEvent(QMouseEvent *) override
    {
        if (ruling) {
            ruling = false;
            if (!s.transport().song)
                s.setSong(true);
            if (loopA != loopB) {
                s.edit(text("Set loop", "Задать цикл"), [a = loopA, b = loopB](Project &p) {
                    p.loopStart = std::min(a, b);
                    p.loopEnd = std::max(a, b);
                });
                s.setLoop(true);
                s.seek(s.project().loopStart);
            } else {
                s.seek(loopA);
            }
        } else if (moving) {
            moving = false;
            if (ghost != original) {
                original = ghost;
                s.edit(trimming ? text("Trim clip", "Изменить длину клипа") : text("Move clip", "Переместить клип"),
                       [i = selected, clip = ghost](Project &p) {
                    p.clips[i] = clip;
                });
                activeTrack = ghost.track;
            }
        }
        viewport()->update();
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace)
            remove();
        else if (event->key() == Qt::Key_Escape) {
            moving = ruling = false;
            select(-1);
        } else {
            QAbstractScrollArea::keyPressEvent(event);
        }
    }

    void dragEnterEvent(QDragEnterEvent *event) override
    {
        const auto file = droppedFile(event->mimeData());
        if (!file.isEmpty()) {
            ghost = {};
            ghost.audioPath = file.toStdString();
            event->acceptProposedAction();
        }
    }

    void placeDrop(QPoint pos)
    {
        dropping = pos.x() >= Header && pos.y() >= Ruler && pos.y() < yAt(TrackCount);
        if (dropping) {
            ghost.track = trackAt(pos.y());
            ghost.start_tick = std::min(tickAt(pos.x()) / snap * snap, Bars * Bar - Bar);
        }
        viewport()->update();
    }

    void dragMoveEvent(QDragMoveEvent *event) override
    {
        placeDrop(event->position().toPoint());
        if (dropping)
            event->acceptProposedAction();
        else
            event->ignore();
    }

    void dragLeaveEvent(QDragLeaveEvent *) override
    {
        dropping = false;
        viewport()->update();
    }

    void dropEvent(QDropEvent *event) override
    {
        placeDrop(event->position().toPoint());
        if (dropping) {
            dropping = false;
            add(ghost.track, ghost.start_tick, QString::fromStdString(ghost.audioPath));
            event->setDropAction(Qt::CopyAction);
            event->accept();
        }
    }
};
}

PlaylistWindow::PlaylistWindow(Session &session, QWidget *parent) : QWidget(parent)
{
    setObjectName("songEditor");
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto *bar = new QHBoxLayout;
    bar->setContentsMargins(4, 3, 4, 3);
    bar->setSpacing(3);
    auto *timeline = new Timeline(session, this);
    auto *modes = new QButtonGroup(this);
    auto *draw = tool(Icon::Pencil, text("Draw pattern", "Рисовать паттерн"), this, 22);
    auto *select = tool(Icon::Select, text("Select and move", "Выделить и переместить"), this, 22);
    for (auto *mode : {draw, select}) {
        mode->setCheckable(true);
        modes->addButton(mode);
        bar->addWidget(mode);
    }
    draw->setChecked(true);
    connect(draw, &QToolButton::toggled, timeline, [timeline](bool on) { timeline->draw = on; });
    auto *remove = tool(Icon::Remove, text("Delete selected clip", "Удалить выделенный клип"), this, 22);
    connect(remove, &QToolButton::clicked, timeline, &Timeline::remove);
    bar->addWidget(remove);
    bar->addSpacing(4);
    auto *snap = new QComboBox(this);
    snap->setToolTip(text("Snap to grid", "Привязка к сетке"));
    snap->addItem(icon(Icon::Snap), text("Bar", "Такт"), Bar);
    snap->addItem(icon(Icon::Snap), text("Beat", "Доля"), PPQ);
    snap->addItem(icon(Icon::Snap), text("Step", "Шаг"), Step);
    snap->addItem(icon(Icon::Snap), text("Off", "Нет"), 1);
    snap->setCurrentIndex(1);
    snap->setFixedWidth(98);
    connect(snap, &QComboBox::currentIndexChanged, timeline, [snap, timeline] {
        timeline->snap = snap->currentData().toInt();
    });
    bar->addWidget(snap);
    bar->addStretch();
    auto *patterns = new QComboBox(this);
    patterns->setToolTip(text("Current pattern", "Текущий паттерн"));
    patterns->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    patterns->setMinimumWidth(90);
    patterns->setMaximumWidth(166);
    for (auto *box : {snap, patterns}) {
        box->setFont(theme::font(10, true));
        box->view()->setFont(theme::font(12));
        box->setFixedHeight(22);
        box->setIconSize({14, 14});
    }
    const auto refresh = [&session, patterns] {
        const QSignalBlocker guard(patterns);
        const auto &items = session.project().patterns;
        while (patterns->count() > int(items.size()))
            patterns->removeItem(patterns->count() - 1);
        for (int i = 0; i < int(items.size()); ++i) {
            const auto name = QString::fromStdString(items[i].name);
            if (i >= patterns->count())
                patterns->addItem(icon(Icon::Pattern, theme::orange), name);
            else if (name != patterns->itemText(i))
                patterns->setItemText(i, name);
        }
        patterns->setCurrentIndex(session.currentPattern());
    };
    refresh();
    connect(&session, &Session::changed, patterns, refresh);
    connect(&session, &Session::selectionChanged, patterns, refresh);
    connect(patterns, &QComboBox::activated, &session, &Session::selectPattern);
    bar->addWidget(patterns, 2);
    auto *add = tool(Icon::Add, text("New pattern", "Новый паттерн"), this, 22);
    connect(add, &QToolButton::clicked, &session, &Session::addPattern);
    bar->addWidget(add);
    auto *audio = tool(Icon::Wave, text("Add audio at playhead", "Добавить аудио в позицию курсора"), this, 22);
    connect(audio, &QToolButton::clicked, timeline, &Timeline::importFile);
    bar->addWidget(audio);
    layout->addLayout(bar);
    layout->addWidget(timeline);
}
}
