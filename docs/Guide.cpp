#include "application/Export.h"
#include "application/ProjectFile.h"
#include "ui/ExportDialog.h"
#include "ui/MainWindow.h"
#include "ui/ProjectHub.h"
#include "ui/theme/Icons.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QImage>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

using namespace am;

namespace {
void require(bool ok, const QString &message)
{
    if (!ok)
        qFatal("%s", qPrintable(message));
}

void capture(QWidget &w, const QString &name)
{
    w.show();
    w.setFocus();
    QTest::qWait(80);
    require(w.grab().save(name + ".png"), name);
}

void lesson()
{
    ProjectHub hub;
    capture(hub, "start");
    hub.findChild<QPushButton *>("emptyProject")->click();
    Session s;
    s.reset(hub.preset);
    MainWindow window(s);
    window.resize(1200, 750);
    capture(window, "blank");
    const auto click = [&window](const QString &name) {
        auto *button = window.findChild<QAbstractButton *>(name);
        require(button && button->isVisible(), name);
        QTest::mouseClick(button, Qt::LeftButton);
    };
    for (const int step : {1, 5, 9, 13})
        click(QString("pad0_%1").arg(step - 1));
    for (const int step : {5, 13})
        click(QString("pad1_%1").arg(step - 1));
    for (const int step : {3, 7, 11, 15})
        click(QString("pad2_%1").arg(step - 1));
    capture(window, "drums");
    for (const int step : {7, 15})
        s.setStepVelocity(step - 1, 60);
    capture(window, "accents");
    click("appendPattern");
    click("page2");
    QTest::keyClick(&window, Qt::Key_D, Qt::ControlModifier);
    require(s.currentPattern() == 1, "Duplicate pattern");
    click("page1");
    const auto choose = [&window](const QString &name, int index) {
        auto *combo = window.findChild<QComboBox *>(name);
        require(combo && combo->isVisible(), name);
        combo->setCurrentIndex(index);
        emit combo->activated(index);
    };
    choose("voices", 5);
    s.edit("Melody", [](Project &p) {
        p.patterns[1].notes[4] = {{60, 0, Step, 100}, {64, 4 * Step, Step, 100},
                                 {67, 8 * Step, Step, 100}, {64, 12 * Step, Step, 100}};
    });
    capture(window, "notes");
    click("appendPattern");
    click("appendPattern");
    click("page2");
    choose("patterns", 0);
    click("appendPattern");
    s.stop();
    capture(window, "song");
    click("page3");
    choose("effect5", window.findChild<QComboBox *>("effect5")->findData("Reverb"));
    s.edit("Mix", [](Project &p) {
        p.mixer[3].gain = .50;
        p.mixer[5].gain = .71;
    });
    const auto &p = s.project();
    require(p.clips.size() == 4 && p.clips[0].pattern == 0 && p.clips[1].pattern == 1
            && p.clips[2].pattern == 1 && p.clips[3].pattern == 0 && p.loopEnd == 4 * Bar
            && p.channels[4].voice == 5 && p.mixer[5].effects[0] == "Reverb", "Lesson mismatch");
    QString error;
    require(s.save("FirstTrack.ams", error), error);
    Project saved;
    require(loadProject(saved, "FirstTrack.ams", error) && saved == p, "Lesson round trip: " + error);
    s.playPause();
    QTest::qWait(2180);
    capture(window, "mix");
    s.stop();
    QTimer::singleShot(40, &window, [] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        require(dialog, "Export dialog");
        capture(*dialog, "export");
        dialog->reject();
    });
    exportAudio(s, &window);
    ExportOptions options{QDir::current().absoluteFilePath("FirstTrack.wav"), 0, true, true};
    require(options.frameCount(p) == 8 * ExportOptions::SampleRate, "Expected eight seconds");
    ExportJob job(p, options);
    job.start();
    job.wait();
    require(job.errorString().isEmpty(), job.errorString());
}

// The layout uses 1440 x 960 design units. Source crops are in logical widget pixels.
void printGuide()
{
    QPdfWriter pdf("FirstTrack-RU.pdf");
    pdf.setTitle("AMStudio 0.4  /  Первый трек");
    pdf.setCreator("AMStudio");
    pdf.setResolution(144);
    pdf.setPageSize(QPageSize(QSizeF(900, 600), QPageSize::Point));
    pdf.setPageMargins(QMarginsF());
    QPainter p(&pdf);
    require(p.isActive(), "PDF writer");
    p.scale(pdf.width() / 1440., pdf.height() / 960.);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform | QPainter::LosslessImageRendering);
    const QColor paper("#F2F1EA"), ink("#151B20"), gray("#43505A"), rule("#C6CAC6"),
        orange("#FF9E3F"), copper("#A43C06"), white("#FCFCF8");
    const auto bodyFont = [](int size) {
        auto font = theme::font(size);
        // Use a separate regular face: some PDF readers merge variable font weights.
        font.setFamilies({"Helvetica Neue", "Inter", "DejaVu Sans"});
        return font;
    };
    const auto label = [&](int x, int y, QString text, int size, QColor color, bool bold = false, bool mono = false) {
        p.setFont(bold || mono ? theme::font(size, bold, mono) : bodyFont(size));
        p.setPen(color);
        const QFontMetricsF fm(p.font(), p.device());
        require(x + fm.horizontalAdvance(text) <= 1430, "Text overflow: " + text);
        p.drawText(QPointF(x, y), text);
    };
    const auto copy = [&](int x, int y, int width, int height, QString text, int size = 23) {
        p.setFont(bodyFont(size));
        p.setPen(gray);
        QRectF used;
        p.drawText(QRectF(x, y, width, height), Qt::AlignLeft | Qt::TextWordWrap | Qt::TextDontClip, text, &used);
        require(used.height() <= height + 1 && used.width() <= width + 1, "Body overflow: " + text);
    };
    const auto photo = [&](QString file, QRect crop, int x, int y, int width) {
        const QImage image(file + ".png");
        require(!image.isNull(), file);
        const int ratio = qRound(qApp->devicePixelRatio());
        const QRect src(crop.topLeft() * ratio, crop.size() * ratio);
        require(image.rect().contains(src), "Crop outside " + file);
        const double scale = double(width) / crop.width();
        p.drawImage(QRectF(x, y, width, crop.height() * scale), image.copy(src));
    };
    const auto mark = [&](QRectF area, int number) {
        p.setPen(QPen(orange, 3));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(area, 4, 4);
        const auto center = area.topRight();
        p.setPen(Qt::NoPen);
        p.setBrush(orange);
        p.drawEllipse(center, 16, 16);
        p.setPen(ink);
        p.setFont(theme::font(19, true, true));
        p.drawText(QRectF(center.x() - 15, center.y() - 16, 30, 32), Qt::AlignCenter, QString::number(number));
    };
    const auto page = [&](int num, QString section, QString title, QString footer) {
        require(pdf.newPage(), "New page");
        p.fillRect(0, 0, 1440, 960, paper);
        p.fillRect(0, 0, 1440, 66, ink);
        label(60, 43, "AMStudio", 26, white, true);
        label(230, 42, "ПЕРВЫЙ ТРЕК     /     " + section.toUpper(), 18, orange, true, true);
        label(1278, 42, QString("0%1 / 08").arg(num), 19, white, true, true);
        label(58, 148, title, 58, ink, true);
        p.fillRect(60, 875, 1320, 2, rule);
        p.fillRect(60, 875, 165 * num, 3, orange);
        label(60, 920, footer, 21, gray);
    };
    const auto block = [&](int x, int y, int width, QString title, QString body, int height = 134) {
        label(x, y, title, 26, ink, true);
        copy(x, y + 15, width, height, body);
    };

    p.fillRect(0, 0, 1440, 960, ink);
    photo("start", {459, 0, 473, 435}, 683, 0, 757);
    p.fillRect(0, 697, 1440, 263, orange);
    label(62, 88, "AMStudio", 42, white, true);
    label(64, 147, "ПРАКТИКУМ    /    0.4    /    macOS", 21, orange, true, true);
    label(54, 365, "Первый", 124, white, true);
    label(54, 486, "трек", 124, white, true);
    label(62, 596, "От пустой сетки до WAV", 35, white);
    label(62, 642, "на встроенных инструментах", 35, white);
    label(60, 778, "120 BPM    /    4 ТАКТА    /    8 СЕКУНД", 25, ink, true, true);
    label(60, 847, "Сначала зададим ритм. В середине добавим четыре ноты,", 32, ink, true);
    label(60, 894, "а в финале снова оставим только ударные.", 32, ink, true);

    page(2, "Старт", "Откройте пустой проект",
         "Хотите сначала послушать результат? В меню «Справка» выберите «Открыть учебный проект».");
    photo("start", {0, 0, 932, 584}, 60, 194, 804);
    mark({81, 373, 353, 61}, 1);
    block(914, 230, 465, "1   Начните с нуля",
          "Выберите RU внизу окна и нажмите «Пустой проект». Если открылись сразу пять панелей, нажмите «Простой режим».");
    block(914, 432, 465, "2   Оставьте 120 BPM",
          "BPM показывает темп в ударах в минуту. Чтобы изменить его, дважды нажмите число, введите 120 и нажмите Enter.");
    block(914, 638, 465, "3   Включите «Паттерн»",
          "Паттерн — короткий фрагмент музыки. Пока он пустой. На следующем шаге заполним один такт.");
    photo("blank", {0, 51, 748, 72}, 60, 749, 804);
    mark({394, 760, 90, 54}, 3);
    mark({705, 757, 116, 61}, 2);

    page(3, "Ритм", "Поставьте десять ударов",
         "Пробел — играть или поставить на паузу. Shift + пробел — остановить и вернуться к началу цикла.");
    copy(60, 180, 1320, 73, "Откройте «Ритм». В такте 16 шагов. Нажмите клетки в трёх рядах по схеме ниже. "
        "Кнопка «Добавить ударные» здесь не нужна: она создаёт другой, готовый рисунок.");
    photo("drums", {12, 176, 1176, 350}, 60, 264, 1320);
    const QString names[]{"Бочка", "Хлопок", "Хай-хэт"};
    const QString steps[]{"1   5   9   13", "5   13", "3   7   11   15"};
    const QString roles[]{"Отбивает каждую долю.", "Подчёркивает вторую и четвёртую.", "Звучит между ударами бочки."};
    for (int i = 0; i < 3; ++i) {
        const int x = 60 + i * 450;
        p.fillRect(x, 693, 405, 5, theme::channel(i));
        label(x, 741, names[i], 26, ink, true);
        label(x, 790, steps[i], 31, ink, true, true);
        copy(x, 803, 430, 58, roles[i], 21);
    }

    page(4, "Динамика", "Сделайте каждый второй хэт тише",
         "M выключает инструмент, S оставляет его солировать. Перед продолжением отключите обе кнопки.");
    photo("accents", {12, 125, 1176, 466}, 60, 191, 1320);
    mark({69, 448, 164, 62}, 1);
    mark({695, 642, 56, 64}, 2);
    mark({1233, 642, 56, 64}, 2);
    mark({1190, 194, 184, 39}, 3);
    block(60, 762, 412, "1   Выберите хай-хэт",
          "Нажмите название, не клетку. Внизу появятся четыре столбика силы удара.", 94);
    block(508, 762, 412, "2   Шаги 7 и 15",
          "Опустите оба столбика примерно до 60. На шагах 3 и 11 оставьте 100.", 94);
    block(958, 762, 421, "3   Добавьте вступление",
          "Нажмите «Добавить в песню». В такте 1 появится Pattern 1.", 94);

    page(5, "Мелодия", "Сыграйте до, ми, соль, ми",
         "Слева можно прослушать клавиши. Ошиблись? Перетащите ноту или удалите её правой кнопкой.");
    copy(60, 179, 1320, 95,
        "Вернитесь в «Ритм». Выберите «Правка → Дублировать паттерн» (Cmd + D). "
        "В копии Pattern 2 остались все ударные, а вступление не изменится. Теперь нажмите «Мелодия».");
    photo("notes", {12, 124, 1176, 325}, 60, 262, 1320);
    mark({968, 264, 172, 40}, 1);
    mark({514, 321, 170, 34}, 2);
    photo("notes", {12, 605, 375, 105}, 60, 673, 528);
    mark({79, 761, 229, 52}, 3);
    label(632, 682, "1   Pattern 2      2   Синтезатор      3   Клавиши", 25, ink, true);
    copy(632, 706, 748, 100,
         "Выберите звук «Клавиши» внизу. С инструментом «Рисовать» и привязкой «Шаг» щёлкните четыре раза на пересечениях строки и шага:");
    label(632, 841, "C4 / 1     E4 / 5     G4 / 9     E4 / 13", 27, copper, true, true);

    page(6, "Песня", "Соберите четыре такта",
         "Перетаскивание двигает клип, правая кнопка удаляет его. Cmd + Z отменяет последнее изменение.");
    photo("song", {0, 122, 572, 188}, 60, 189, 893);
    photo("song", {942, 122, 258, 101}, 974, 189, 406);
    mark({1104, 197, 260, 59}, 1);
    copy(974, 379, 406, 94, "Четыре клипа в первом ряду. Порядок слева направо:");
    label(974, 493, "1   2   2   1", 45, copper, true, true);
    block(60, 547, 632, "1   Добавьте середину",
          "В «Мелодии» с выбранным Pattern 2 нажмите «Добавить в песню». Откроется «Песня». Нажмите эту кнопку ещё раз. Теперь после вступления два такта с мелодией.");
    block(741, 547, 639, "2   Верните ритм в финале",
          "На вкладке «Ритм» выберите Pattern 1 справа вверху. Нажмите «Добавить в песню» один раз. Нажмите квадрат «Стоп», затем «Играть», чтобы услышать всё с начала.");
    p.fillRect(60, 730, 1320, 111, ink);
    label(84, 774, "Два клипа Pattern 2 ссылаются на одну партию.", 26, orange, true);
    label(84, 815, "Если изменить ноту в ней, мелодия изменится сразу в обоих средних тактах.", 24, white);

    page(7, "Сведение", "Сбалансируйте ритм и мелодию",
         "Тяните фейдер вверх или вниз. Shift даёт точную настройку, двойной щелчок возвращает 0 дБ.");
    photo("mix", {403, 174, 790, 541}, 60, 193, 873);
    mark({101, 694, 166, 40}, 1);
    mark({502, 244, 204, 39}, 2);
    mark({539, 694, 169, 40}, 2);
    block(982, 222, 398, "1   Хай-хэт",
          "Нажмите «Сведение». В полосе хай-хэта опустите фейдер до −6 дБ. Цифра под ползунком показывает усиление.", 165);
    block(982, 442, 398, "2   Синтезатор",
          "Поставьте −3 дБ. В списке над фейдером выберите «Реверберация». Сравните с «Без эффекта»: ноты станут объёмнее.", 173);
    block(982, 671, 398, "3   Мастер",
          "Оставьте 0 дБ. Если пики часто доходят до красной зоны, немного опустите общий уровень.", 138);

    page(8, "Экспорт", "Сохраните проект и запишите WAV",
         "Попробуйте в Pattern 2 заменить последнюю ноту E4 на C4. Сохраните проект под новым именем.");
    photo("mix", {962, 0, 238, 51}, 60, 200, 461);
    block(60, 356, 500, "Сначала проект",
          "Нажмите «Сохранить» (Cmd + S). Укажите имя FirstTrack.ams. В этом файле останутся ноты, ритм и настройки микшера.", 163);
    block(60, 564, 500, "Затем аудио",
          "Нажмите «Экспорт» (Cmd + E). Выберите «Весь трек» и WAV. Проверьте длительность 0:08 и нажмите «Сохранить как…». Укажите имя FirstTrack.wav.", 205);
    photo("export", {0, 0, 440, 286}, 597, 204, 783);
    mark({817, 314, 533, 63}, 1);
    mark({817, 389, 533, 63}, 2);
    mark({1080, 620, 273, 64}, 3);
    p.fillRect(598, 735, 781, 108, orange);
    label(622, 777, "Получилось только две секунды?", 26, ink, true);
    label(622, 818, "Вместо «Текущий паттерн» выберите «Весь трек».", 23, ink);
    require(p.end(), "Finalising PDF");
}
}

int main(int argc, char **argv)
{
    qputenv("AMSTUDIO_SILENT", "1");
    qputenv("QT_SCALE_FACTOR", "2");
    QApplication app(argc, argv);
    QTemporaryDir settings;
    require(settings.isValid(), "Temporary settings");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    app.setOrganizationName("AMStudioGuide");
    theme::install(app);
    theme::setRussian(true);
    const QDir output(QCoreApplication::applicationDirPath() + "/lesson");
    require(output.mkpath(".") && QDir::setCurrent(output.path()), "Output directory");
    if (!app.arguments().contains("--layout-only"))
        lesson();
    printGuide();
}
