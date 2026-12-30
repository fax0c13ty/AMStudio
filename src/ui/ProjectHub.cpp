#include "ui/ProjectHub.h"
#include "ui/theme/Icons.h"

#include <QAbstractButton>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QToolButton>
#include <QUrl>

namespace am {
namespace {
// The platter and tonearm share a 480 x 432 drawing surface.
void drawRecord(QPainter &p)
{
    p.save();
    p.translate(214, 217);
    QRadialGradient shadow(0, 6, 210);
    shadow.setColorAt(.88, QColor(0, 0, 0, 200));
    shadow.setColorAt(1, Qt::transparent);
    p.fillRect(-210, -204, 420, 420, shadow);

    QConicalGradient metal(0, 0, 30);
    metal.setStops({{0, theme::dim}, {.2, QColor("#B9C1C6")}, {.43, theme::panel},
                    {.65, QColor("#77838C")}, {.76, theme::panel}, {1, theme::dim}});
    p.setBrush(metal);
    p.setPen(QPen(theme::edge, 2));
    p.drawEllipse(QPoint(), 192, 192);
    p.setBrush(QColor("#0B0D10"));
    p.drawEllipse(QPoint(), 188, 188);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(metal, 3, Qt::DashLine, Qt::FlatCap));
    p.drawEllipse(QPoint(), 185, 185);

    // Opposing reflections across the concentric grooves of the four bands.
    QConicalGradient vinyl(0, 0, 8);
    const QColor black("#0C0E11");
    vinyl.setStops({{0, black}, {.09, QColor("#20232A")}, {.16, black},
                    {.28, QColor("#25282E")}, {.34, QColor("#54595F")},
                    {.39, QColor("#22252B")}, {.47, black}, {.6, QColor("#191D23")},
                    {.7, black}, {.82, QColor("#30353C")}, {.86, QColor("#464C52")},
                    {.92, QColor("#191C21")}, {1, black}});
    p.setPen(QPen(QColor("#50555B"), 1));
    p.setBrush(vinyl);
    p.drawEllipse(QPoint(), 180, 180);
    p.setBrush(Qt::NoBrush);
    for (int r = 72; r <= 176; r += 2) {
        const bool gap = r == 98 || r == 126 || r == 152;
        p.setPen(QPen(QColor(0, 0, 0, gap ? 155 : 92), gap ? 2.4 : .85));
        p.drawEllipse(QPoint(), r, r);
        p.setPen(QPen(QColor(255, 255, 255, gap ? 42 : 17), .6));
        p.drawEllipse(QPoint(), r + 1, r + 1);
    }
    p.setPen(QPen(black, 2));
    p.drawEllipse(QPoint(), 66, 66);

    // A sunset reflected in ripples on the printed centre label.
    QPainterPath label;
    label.addEllipse(QPointF(), 61, 61);
    QLinearGradient dusk(0, -61, 0, 61);
    dusk.setStops({{0, theme::amber}, {.55, theme::orange}, {1, QColor("#DF531F")}});
    p.fillPath(label, dusk);
    p.setClipPath(label);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#FFE199"));
    p.drawEllipse(QPoint(0, -11), 32, 32);
    p.setBrush(theme::edge);
    for (int y = 0; y < 68; y += 6) {
        QPainterPath ripple;
        ripple.moveTo(-64, y - 8);
        ripple.cubicTo(-20, y - 8, 12, y + 17, 64, y - 14);
        ripple.lineTo(64, y - 7);
        ripple.cubicTo(14, y + 15, -20, y - 2, -64, y - 2);
        p.drawPath(ripple);
    }
    p.setPen(QPen(black, 2));
    p.setBrush(metal);
    p.drawEllipse(QPoint(), 6, 6);
    p.restore();
}

void drawTonearm(QPainter &p)
{
    p.save();
    p.translate(422, 92);
    QRadialGradient pivot(-7, -8, 43);
    pivot.setStops({{0, theme::dim}, {.6, theme::surface}, {.63, theme::edge},
                    {.81, theme::stepB}, {1, theme::edge}});
    p.setBrush(pivot);
    p.setPen(QPen(theme::edge, 3));
    p.drawEllipse(QPoint(), 32, 32);
    p.rotate(17);
    QLinearGradient chrome(-6, 0, 6, 0);
    chrome.setStops({{0, theme::edge}, {.18, QColor("#87929D")}, {.38, theme::ink},
                     {.57, QColor("#9DA7AD")}, {.87, theme::dim}, {1, theme::edge}});
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 110));
    p.drawRoundedRect(-8, 16, 14, 165, 5, 5);
    p.setBrush(chrome);
    p.drawRect(-6, -45, 12, 211);
    p.setPen(QPen(QColor("#0C0E10"), 1));
    p.setBrush(theme::stepA);
    p.drawRoundedRect(-12, -54, 24, 26, 3, 3);
    p.drawRoundedRect(-10, -19, 20, 40, 4, 4);
    p.setBrush(theme::edge);
    p.drawEllipse(QPoint(), 8, 8);
    p.setBrush(chrome);
    p.drawEllipse(QPoint(), 5, 5);

    p.translate(0, 162);
    p.rotate(22);
    p.setBrush(QColor(0, 0, 0, 125));
    p.drawRoundedRect(-9, 7, 24, 56, 5, 5);
    p.setBrush(theme::orange);
    p.drawRoundedRect(-10, 38, 20, 17, 2, 2);
    p.setBrush(theme::stepA);
    p.drawRoundedRect(-9, -6, 18, 25, 4, 4);
    p.drawRoundedRect(6, 18, 34, 5, 2, 2);
    p.drawRoundedRect(-13, 9, 26, 34, 3, 3);
    p.setBrush(chrome);
    for (int x : {-6, 6})
        p.drawEllipse(QPoint(x, 18), 2, 2);
    p.setPen(QPen(theme::ink, 2));
    p.drawLine(0, 28, 0, 36);
    p.restore();
}

class DemoCover final : public QAbstractButton {
public:
    explicit DemoCover(QWidget *parent) : QAbstractButton(parent)
    {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::PointingHandCursor);
        setAccessibleName(am::text("Open Afterglow demo", "Открыть демопроект Afterglow"));
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QLinearGradient deck(0, 0, width(), height());
        deck.setStops({{0, theme::stepB}, {.55, theme::panel}, {1, theme::badge}});
        p.fillRect(rect(), deck);
        p.fillRect(0, 0, 1, height(), theme::edge);
        const int sleeve = height() - 148;
        const qreal scale = qMin(width() / 480., sleeve / 432.);
        p.save();
        p.translate((width() - 480 * scale) / 2, (sleeve - 432 * scale) / 2);
        p.scale(scale, scale);
        drawRecord(p);
        drawTonearm(p);
        p.restore();

        p.fillRect(0, sleeve, width(), 1, theme::edge);
        p.fillRect(1, sleeve + 1, width(), 1, theme::line);
        auto caption = theme::font(13, true, true);
        caption.setLetterSpacing(QFont::AbsoluteSpacing, 1.2);
        p.setFont(caption);
        p.setPen(theme::amber);
        p.drawText(32, sleeve + 36, am::text("Demo project", "Демопроект").toUpper());
        auto title = theme::font(40, true);
        title.setLetterSpacing(QFont::AbsoluteSpacing, -1.3);
        p.setFont(title);
        p.setPen(theme::ink);
        p.drawText(30, sleeve + 82, "Afterglow");
        p.setFont(theme::font(13, false, true));
        p.setPen(theme::silver);
        p.drawText(32, sleeve + 118, am::text("112 BPM  /  8 bars", "112 BPM  /  8 тактов"));

        const QRect button(width() - 186, sleeve + 52, 154, 44);
        const bool active = underMouse() || hasFocus();
        p.setBrush(isDown() ? theme::orange : active ? theme::amber : theme::surface);
        p.setPen(theme::amber);
        p.drawRoundedRect(button, 4, 4);
        const QColor ink = active || isDown() ? theme::edge : theme::amber;
        p.setPen(ink);
        p.setFont(theme::font(14, true));
        p.drawText(button.adjusted(4, 0, -19, 0), Qt::AlignCenter,
                   am::text("Open demo", "Открыть демо"));
        am::icon(Icon::Next, ink).paint(&p, button.right() - 28, button.y() + 13, 18, 18);
    }
    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
            click();
        else
            QAbstractButton::keyPressEvent(event);
    }
    void enterEvent(QEnterEvent *) override { update(); }
    void leaveEvent(QEvent *) override { update(); }
};
}

ProjectHub::ProjectHub(QWidget *parent) : QDialog(parent)
{
    setMinimumSize(850, 540);
    resize(932, 584);
    setFont(theme::font(14));
    auto *box = new QHBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    build();
}

void ProjectHub::build()
{
    setWindowTitle(text("AMStudio - Project Hub", "AMStudio - Проекты"));
    if (auto *old = layout()->takeAt(0)) {
        old->widget()->hide();
        old->widget()->deleteLater();
        delete old;
    }
    auto *body = new QWidget(this);
    layout()->addWidget(body);
    auto *row = new QHBoxLayout(body);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    auto *left = new QVBoxLayout;
    row->addLayout(left, 49);
    left->setContentsMargins(30, 24, 30, 18);
    left->setSpacing(0);
    auto *brand = new QHBoxLayout;
    brand->addWidget(wordmark(38, body));
    brand->addStretch();
    auto *guide = new QPushButton(icon(Icon::File, theme::amber),
        text("First track (RU PDF)", "Первый трек (PDF)"), body);
    guide->setFixedHeight(33);
    guide->setShortcut(QKeySequence(Qt::Key_F1));
    guide->setCursor(Qt::PointingHandCursor);
    guide->setAutoDefault(false);
    connect(guide, &QPushButton::clicked, this, [this] { showGuide(this); });
    brand->addWidget(guide);
    left->addLayout(brand);
    left->addSpacing(16);
    left->addStretch(1);
    auto *title = new QLabel(text("New project", "Новый проект"), body);
    title->setFont(theme::font(22, true));
    left->addWidget(title);
    left->addSpacing(10);
    for (bool beat : {true, false}) {
        auto *entry = new QPushButton(body);
        entry->setFixedHeight(62);
        entry->setDefault(beat);
        entry->setObjectName(beat ? "starterBeat" : "emptyProject");
        entry->setCursor(Qt::PointingHandCursor);
        auto *line = new QHBoxLayout(entry);
        line->setContentsMargins(16, 0, 14, 0);
        line->setSpacing(14);
        auto *symbol = new QLabel(entry);
        const QColor ink = beat ? theme::edge : theme::ink;
        symbol->setPixmap(icon(beat ? Icon::Rack : Icon::New, ink)
                          .pixmap(QSize(25, 25), devicePixelRatioF()));
        line->addWidget(symbol);
        auto *copy = new QVBoxLayout;
        copy->setSpacing(2);
        copy->setAlignment(Qt::AlignVCenter);
        const auto name = beat ? text("Starter beat", "Базовый ритм") : text("Empty project", "Пустой проект");
        entry->setAccessibleName(name);
        auto *label = new QLabel(name, entry);
        label->setFont(theme::font(16, true));
        copy->addWidget(label);
        auto *hint = new QLabel(beat ? text("Edit a drum and synth loop", "Измените ритм и мелодию")
                                     : text("Make your own beat from scratch", "Создайте свой ритм с нуля"), entry);
        hint->setFont(theme::font(13));
        if (!beat)
            hint->setStyleSheet("color: #B8C2CD");
        copy->addWidget(hint);
        line->addLayout(copy, 1);
        auto *go = new QLabel(entry);
        go->setPixmap(icon(Icon::Next, ink).pixmap(QSize(18, 18), devicePixelRatioF()));
        line->addWidget(go);
        connect(entry, &QPushButton::clicked, this, [this, beat] {
            preset = beat ? Preset::Beat : Preset::Empty;
            accept();
        });
        left->addWidget(entry);
        if (beat)
            left->addSpacing(8);
    }

    left->addSpacing(14);
    left->addStretch(1);
    auto *recent = new QHBoxLayout;
    auto *heading = new QLabel(text("Recent projects", "Недавние проекты"), body);
    heading->setFont(theme::font(16, true));
    recent->addWidget(heading);
    recent->addStretch();
    auto *browse = new QPushButton(icon(Icon::Open), text("Open project...", "Открыть проект..."), body);
    browse->setFont(theme::font(13, true));
    browse->setCursor(Qt::PointingHandCursor);
    browse->setFixedHeight(36);
    connect(browse, &QPushButton::clicked, this, [this] { open(chooseProject(this)); });
    recent->addWidget(browse);
    left->addLayout(recent);
    left->addSpacing(6);
    int count = 0;
    for (const auto &file : QSettings().value("recent").toStringList()) {
        QFileInfo info(file);
        if (!info.isFile())
            continue;
        auto *entry = new QPushButton(icon(Icon::File, theme::muted),
            fontMetrics().elidedText(info.fileName(), Qt::ElideMiddle, 300).replace("&", "&&"), body);
        entry->setCursor(Qt::PointingHandCursor);
        entry->setFixedHeight(28);
        entry->setStyleSheet("QPushButton { text-align:left; border:0; background:transparent; }"
                             "QPushButton:hover, QPushButton:focus { background:#343B42; }");
        entry->setToolTip(file);
        connect(entry, &QPushButton::clicked, this, [this, file] { open(file); });
        left->addWidget(entry);
        if (++count == 6)
            break;
    }
    if (!count) {
        auto *empty = new QLabel(text("Projects you save or open will appear here.",
                                      "Здесь появятся проекты, которые вы сохраните или откроете."), body);
        empty->setWordWrap(true);
        empty->setStyleSheet("color:#A6B0BC");
        left->addWidget(empty);
    }
    left->addSpacing(10);
    left->addStretch(7);
    auto *language = new QHBoxLayout;
    language->setSpacing(5);
    auto *languageLabel = new QLabel(text("Language", "Язык"), body);
    languageLabel->setStyleSheet("color: #A6B0BC");
    language->addWidget(languageLabel);
    language->addStretch();
    for (bool ru : {false, true}) {
        auto *button = new QToolButton(body);
        button->setText(ru ? "RU" : "EN");
        button->setFont(theme::font(13, true, true));
        button->setFixedSize(44, 30);
        button->setCursor(Qt::PointingHandCursor);
        button->setCheckable(true);
        button->setChecked(ru == theme::russian());
        connect(button, &QToolButton::clicked, this, [this, ru] {
            theme::setRussian(ru);
            build();
        });
        language->addWidget(button);
    }
    left->addLayout(language);

    auto *demo = new DemoCover(body);
    demo->setObjectName("demoProject");
    connect(demo, &QAbstractButton::clicked, this, [this] { preset = Preset::Demo; accept(); });
    row->addWidget(demo, 51);
}

void ProjectHub::showGuide(QWidget *parent)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QFile source(":/docs/FirstTrack-RU.pdf");
    QSaveFile pdf(dir + "/AMStudio-FirstTrack-RU.pdf");
    if (!dir.isEmpty() && QDir().mkpath(dir) && source.open(QIODevice::ReadOnly)
        && pdf.open(QIODevice::WriteOnly) && pdf.write(source.readAll()) == source.size()
        && pdf.commit() && QDesktopServices::openUrl(QUrl::fromLocalFile(pdf.fileName())))
        return;
    QMessageBox::warning(parent, "AMStudio",
        text("Could not open the PDF guide.", "Не удалось открыть руководство PDF."));
}

void ProjectHub::remember(const QString &path)
{
    QSettings prefs;
    auto recent = prefs.value("recent").toStringList();
    recent.removeAll(path);
    recent.prepend(path);
    prefs.setValue("recent", recent.mid(0, 10));
}

QString ProjectHub::chooseProject(QWidget *parent)
{
    return QFileDialog::getOpenFileName(parent, text("Open project", "Открыть проект"), {},
                                        "AMStudio (*.ams)");
}

void ProjectHub::open(const QString &filename)
{
    if (!filename.isEmpty()) {
        path = filename;
        accept();
    }
}
}
