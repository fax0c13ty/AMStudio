#include "ui/theme/Icons.h"

#include <QIconEngine>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QSvgRenderer>
#include <QToolButton>

namespace am {
namespace {
const char *path(Icon glyph)
{
    switch (glyph) {
    case Icon::Export: return "M3 12V17H17V12M10 13V2M5 7L10 2L15 7";
    case Icon::Mic: return "M7 5a3 3 0 0 1 6 0V9a3 3 0 0 1 -6 0ZM4 9a6 6 0 0 0 12 0M10 15V18M7 18H13";
    case Icon::Speaker: return "M2 13V7H5L10 3V17L5 13ZM13 7Q16 10 13 13M16 4Q21 10 16 16";
    case Icon::Kick: return "M3 10a7 7 0 1 0 14 0a7 7 0 1 0 -14 0M6 10a4 4 0 1 1 8 0M5 15L3 18M15 15L17 18M10 11V17";
    case Icon::Clap: return "M3 11L7 15L6 8Q6 6 8 7L10 11L10 5Q11 3 12 5L13 10L14 6Q16 5 16 7L17 13Q15 19 8 18L2 13Q1 11 3 11M3 6L1 5M6 3L5 1";
    case Icon::Hat: return "M2 9Q10 2 18 9ZM2 12Q10 15 18 12ZM10 3V5M10 14V18M7 18H13";
    case Icon::Snare: return "M2 9Q10 6 18 9V15Q10 18 2 15ZM2 9Q10 12 18 9M6 11V15M14 11V15M4 2L10 6M16 2L12 5";
    case Icon::Tune: return "M3 6H8M12 6H17M8 6a2 2 0 1 0 4 0a2 2 0 1 0 -4 0M3 14H5M9 14H17M5 14a2 2 0 1 0 4 0a2 2 0 1 0 -4 0";
    case Icon::Play: return "M5 3L16 10L5 17Z";
    case Icon::Pause: return "M5 4H8V16H5ZM12 4H15V16H12Z";
    case Icon::Stop: return "M4 4H16V16H4Z";
    case Icon::Record: return "M3.5 10a6.5 6.5 0 1 0 13 0a6.5 6.5 0 1 0 -13 0";
    case Icon::Loop: return "M3 10V8Q3 5 6 5H16L13 2M16 5L13 8M17 10V12Q17 15 14 15H4L7 18M4 15L7 12";
    case Icon::Metronome: return "M3 17L8 3H11L16 17ZM5 13H14M9 13L17 4M13 6L16 9";
    case Icon::Snap: return "M3 4V10A7 7 0 0 0 17 10V4H13V10A3 3 0 0 1 7 10V4ZM3 7H7M13 7H17";
    case Icon::Pencil: return "M3 17L4 13L14 3L17 6L7 16ZM12 5L15 8";
    case Icon::Brush: return "M8 12L6 10L15 3Q19 1 17 5L10 14ZM7 11Q4 10 4 14Q4 16 2 17Q11 18 9 13";
    case Icon::Slice: return "M3 16L13 3H17L7 16ZM12 6L14 8M10 17H17";
    case Icon::Select: return "M7 3H3V7M13 3H17V7M3 13V17H7M17 13V17H13";
    case Icon::Mute: return "M3 13V7L6 7L10 4V16L6 13ZM13 8L17 12M17 8L13 12";
    case Icon::Solo: return "M14 6C14 1 5 2 5 7S15 8 15 13S5 18 5 14";
    case Icon::Fx: return "M3 17L7 5Q8 2 11 4M3 9H9M10 10L16 16M10 16L17 10";
    case Icon::Playlist: return "M2 3H18V17H2ZM6 3V17M2 8H18M2 13H18M8 5.5H13M12 10.5H16M8 15H11";
    case Icon::Piano: return "M2 4H18V16H2ZM6 4V16M10 4V16M14 4V16M5 4V10H7V4M13 4V10H15V4";
    case Icon::Rack: return "M2 4H6V7H2ZM2 12H6V15H2ZM9 4V7M13 4V7M17 4V7M9 12V15M13 12V15M17 12V15";
    case Icon::Mixer: return "M4 2V11M4 15V18M2 11H6V15H2ZM10 2V5M10 9V18M8 5H12V9H8ZM16 2V9M16 13V18M14 9H18V13H14Z";
    case Icon::Browser: return "M2 3H18V17H2ZM8 3V17M4 7H6M4 10H6M4 13H6";
    case Icon::Open: return "M2 16V4H8L10 6H16V9M2 16L5 9H18L15 16Z";
    case Icon::Save: return "M3 3H14L17 6V17H3ZM6 3V8H13V3M6 17V12H14V17";
    case Icon::New: return "M10 17H3V3H12L16 7V9M11 3V8H16M11 14H18M14.5 10.5V17.5";
    case Icon::Undo: return "M8 4L3 9L8 14M3 9H12Q17 9 17 15";
    case Icon::Redo: return "M12 4L17 9L12 14M17 9H8Q3 9 3 15";
    case Icon::Close: return "M5 5L15 15M15 5L5 15";
    case Icon::Float: return "M3 8H12V17H3ZM8 6V3H17V12H14";
    case Icon::Add: return "M3 10H17M10 3V17";
    case Icon::Remove: return "M3 10H17";
    case Icon::Search: return "M3 8.5a5.5 5.5 0 1 0 11 0a5.5 5.5 0 1 0 -11 0M12.5 12.5L17 17";
    case Icon::Wave: return "M2 9V11M5 6V14M8 2V18M11 7V13M14 4V16M17 8V12";
    case Icon::Plugin: return "M4 7H16V10Q16 15 10 15Q4 15 4 10ZM7 3V7M13 3V7M10 15V18";
    case Icon::Folder: return "M2 5H8L10 7H18V16H2Z";
    case Icon::File: return "M4 2H11L16 7V18H4ZM11 2V7H16M7 11H13M7 14H11";
    case Icon::Back: return "M12 4L6 10L12 16";
    case Icon::Next: return "M8 4L14 10L8 16";
    case Icon::Down: return "M4 7L10 13L16 7";
    case Icon::Menu: return "M3 5H17M3 10H17M3 15H17";
    case Icon::Check: return "M3 10L8 15L17 5";
    case Icon::Home: return "M2 10L10 3L18 10M4 9V17H8V12H12V17H16V9";
    case Icon::Clock: return "M2 10a8 8 0 1 0 16 0a8 8 0 1 0 -16 0M10 5V10L14 12";
    case Icon::Music: return "M7 14V5L16 3V12M7 14a2.5 2 0 1 0 -5 0a2.5 2 0 1 0 5 0M16 12a2.5 2 0 1 0 -5 0a2.5 2 0 1 0 5 0";
    case Icon::Pattern: return "M2 4H8V9H2ZM12 11H18V16H12Z";
    case Icon::Song: return "M3 5H12M9 10H17M5 15H14";
    }
    return "";
}

class VectorIcon final : public QIconEngine {
public:
    VectorIcon(Icon glyph, QColor color) : glyph(glyph), color(color) {}
    VectorIcon *clone() const override { return new VectorIcon(glyph, color); }

    void paint(QPainter *p, const QRect &r, QIcon::Mode mode, QIcon::State state) override
    {
        const auto stroke = (mode == QIcon::Disabled ? theme::dim :
                             state == QIcon::On ? theme::amber : color).name();
        const bool filled = glyph == Icon::Play || glyph == Icon::Pause ||
                            glyph == Icon::Stop || glyph == Icon::Record;
        const auto svg = QStringLiteral(
            "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 20 20'>"
            "<path fill='%1' stroke='%2' stroke-width='1.5' stroke-linecap='round' "
            "stroke-linejoin='round' d='%3'/></svg>")
            .arg(filled ? stroke : "none", stroke, path(glyph));
        QSvgRenderer renderer(svg.toUtf8());
        renderer.render(p, r);
    }

    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap pm(size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        paint(&p, pm.rect(), mode, state);
        return pm;
    }

private:
    Icon glyph;
    QColor color;
};
}

QIcon icon(Icon glyph, QColor color) { return QIcon(new VectorIcon(glyph, color)); }
QIcon logo() { return QIcon(":/assets/AMStudio.svg"); }

QWidget *wordmark(int height, QWidget *parent)
{
    auto *mark = new QWidget(parent);
    auto *row = new QHBoxLayout(mark);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(height / 4);
    auto *badge = new QLabel(mark);
    badge->setPixmap(logo().pixmap(QSize(height, height), mark->devicePixelRatioF()));
    row->addWidget(badge);
    auto *name = new QLabel("<b style='color:white'>AM</b>"
                            "<span style='font-weight:300;color:#A0AAB5'>Studio</span>", mark);
    name->setFont(theme::font(height * 0.64));
    row->addWidget(name);
    mark->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    return mark;
}

QToolButton *tool(Icon glyph, const QString &tip, QWidget *parent, int size)
{
    auto *button = new QToolButton(parent);
    button->setToolTip(tip);
    button->setAccessibleName(tip);
    button->setIcon(icon(glyph));
    button->setFixedSize(size, size);
    button->setIconSize(QSize(size - 7, size - 7));
    button->setFocusPolicy(Qt::ClickFocus);
    return button;
}
}
