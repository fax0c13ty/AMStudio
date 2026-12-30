#include "ExportDialog.h"
#include "application/Export.h"
#include "application/PluginHost.h"
#include "application/Session.h"
#include "ui/theme/Icons.h"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace am {
namespace {
class ExportDialog final : public QDialog {
public:
    explicit ExportDialog(Session &session, QWidget *parent)
        : QDialog(parent), session(session)
    {
        setWindowTitle(text("Export audio", "Экспорт аудио"));
        setMinimumWidth(440);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(22, 20, 22, 18);
        layout->setSpacing(14);
        auto *heading = new QHBoxLayout;
        auto *wave = new QLabel;
        wave->setPixmap(icon(Icon::Wave, theme::orange).pixmap(32, 32));
        heading->addWidget(wave);
        auto *title = new QLabel(windowTitle());
        title->setFont(theme::font(19, true));
        heading->addWidget(title, 1);
        auto *rate = new QLabel(text("48 kHz stereo", "Стерео, 48 кГц"));
        rate->setStyleSheet("color: #8F98A3");
        heading->addWidget(rate);
        layout->addLayout(heading);

        scope->addItem(icon(Icon::Pattern), text("Current pattern", "Текущий паттерн"));
        scope->addItem(icon(Icon::Song), text("Full song", "Весь трек"));
        scope->setCurrentIndex(session.transport().song && !session.project().clips.empty());
        format->addItem(text("WAV (16-bit PCM)", "WAV (PCM, 16 бит)"), "wav");
        format->addItem(text("FLAC (16-bit)", "FLAC (16 бит)"), "flac");
        format->addItem(text("MP3 (320 kbps)", "MP3 (320 кбит/с)"), "mp3");
        auto *form = new QFormLayout;
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->setHorizontalSpacing(20);
        form->setVerticalSpacing(10);
        form->addRow(text("Export", "Что сохранить"), scope);
        form->addRow(text("Format", "Формат"), format);
        layout->addLayout(form);
        hint->setTextFormat(Qt::PlainText);
        hint->setWordWrap(true);
        hint->setMinimumHeight(68);
        hint->setStyleSheet("background: #282E34; color: #E2E6EA; padding: 10px; border-radius: 5px");
        layout->addWidget(hint);
        progress->setStyleSheet("QProgressBar { background: #15181B; text-align: center; }"
                                "QProgressBar::chunk { background: #4A90E2; }");
        progress->hide();
        layout->addWidget(progress);
        auto *actions = new QHBoxLayout;
        actions->addStretch();
        actions->addWidget(cancel);
        save->setObjectName("primary");
        save->setDefault(true);
        save->setIcon(icon(Icon::Save, theme::edge));
        actions->addWidget(save);
        layout->addLayout(actions);
        QWidget *controls[] = {scope, format, cancel, save};
        for (auto *widget : controls)
            widget->setMinimumHeight(32);
        connect(scope, &QComboBox::currentIndexChanged, this, &ExportDialog::refresh);
        connect(format, &QComboBox::currentIndexChanged, this, &ExportDialog::refresh);
        connect(cancel, &QPushButton::clicked, this, &ExportDialog::reject);
        connect(save, &QPushButton::clicked, this, &ExportDialog::start);
        refresh();
    }

private:
    Session &session;
    QComboBox *scope = new QComboBox;
    QComboBox *format = new QComboBox;
    QLabel *hint = new QLabel;
    QProgressBar *progress = new QProgressBar;
    QPushButton *cancel = new QPushButton(text("Cancel", "Отмена"));
    QPushButton *save = new QPushButton(text("Save as…", "Сохранить как…"));
    std::unique_ptr<ExportJob> job;

    void refresh()
    {
        const bool song = scope->currentIndex() == 1;
        const auto frames = ExportOptions{{}, session.currentPattern(), song}.frameCount(session.project());
        const bool missing = format->currentIndex() && ExportJob::ffmpegPath().isEmpty();
        save->setEnabled(frames && !missing);
        if (!frames) {
            hint->setText(text("Add clips to the playlist or select Current pattern.",
                               "Добавьте клипы в плейлист или выберите текущий паттерн."));
            return;
        }
        if (missing) {
            hint->setText(text("This format needs FFmpeg. Install it or choose WAV.",
                               "Для этого формата нужен FFmpeg. Установите его или выберите WAV."));
            return;
        }
        const int seconds = qRound(double(frames) / ExportOptions::SampleRate);
        const auto duration = QString("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QChar('0'));
        const auto range = song ? text("Start to last clip", "От начала до последнего клипа")
                                : QString::fromStdString(session.pattern().name);
        const QString tips[] = {
            text("Full quality. Best for editing and mixing.", "Без потерь. Для монтажа и сведения."),
            text("Smaller file without quality loss.", "Меньший размер без потери качества."),
            text("Compact and easy to share.", "Небольшой файл, удобно отправить друзьям.")
        };
        hint->setText(range + " (" + duration + ")\n" + tips[format->currentIndex()]);
    }

    void reject() override
    {
        if (!job)
            return QDialog::reject();
        cancel->setEnabled(false);
        hint->setText(text("Cancelling…", "Отмена экспорта…"));
        job->requestInterruption();
    }

    void start()
    {
        const auto ext = format->currentData().toString();
        auto name = QString::fromStdString(session.project().name);
        name.replace(QRegularExpression(R"([\\/:*?"<>|])"), "_");
        auto path = QFileDialog::getSaveFileName(this, windowTitle(),
            QDir(QStandardPaths::writableLocation(QStandardPaths::MusicLocation)).filePath(name + "." + ext),
            ext.toUpper() + " (*." + ext + ")", nullptr, QFileDialog::DontConfirmOverwrite);
        if (path.isEmpty())
            return;
        if (!path.endsWith("." + ext, Qt::CaseInsensitive))
            path += "." + ext;
        const bool overwrite = QFileInfo::exists(path);
        if (overwrite && QMessageBox::question(this, windowTitle(),
            text("Replace this file?\n%1", "Заменить этот файл?\n%1").arg(path),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return;

        ExportOptions options{path, session.currentPattern(), scope->currentIndex() == 1, overwrite};
        const auto id = session.externalEffect();
        if (!id.isEmpty()) {
            QString error;
            options.effect = PluginHost::create(id, ExportOptions::SampleRate, error);
            if (!options.effect) {
                QMessageBox::warning(this, windowTitle(), error);
                return;
            }
        }
        job = std::make_unique<ExportJob>(session.project(), std::move(options));
        scope->setEnabled(false);
        format->setEnabled(false);
        save->hide();
        progress->setValue(0);
        progress->show();
        hint->setText(text("Exporting…\n%1", "Экспорт…\n%1").arg(QFileInfo(path).fileName()));
        connect(job.get(), &ExportJob::progress, progress, &QProgressBar::setValue);
        connect(job.get(), &QThread::finished, this, [this, path] {
            const bool stopped = job->cancelled();
            const QString error = job->errorString();
            job.reset();
            if (stopped)
                return reject();
            if (error.isEmpty()) {
                emit session.status(text("Audio saved: %1", "Аудио сохранено: %1").arg(path));
                return accept();
            }
            scope->setEnabled(true);
            format->setEnabled(true);
            cancel->setEnabled(true);
            progress->hide();
            save->show();
            refresh();
            QMessageBox::warning(this, windowTitle(), error);
        });
        job->start();
    }
};
}

void exportAudio(Session &session, QWidget *parent)
{
    ExportDialog(session, parent).exec();
}
}
