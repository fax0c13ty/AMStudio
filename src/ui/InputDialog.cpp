#include "InputDialog.h"
#include "application/Inputs.h"
#include "core/Project.h"
#include "ui/theme/Icons.h"

#include <QApplication>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QFileDialog>
#include <QLabel>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>
#if QT_CONFIG(permissions)
#include <QPermissions>
#endif

namespace am {
void showInputs(Inputs &inputs, QWidget *parent)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(text("Inputs & recording", "Входы и запись"));
    dialog.setMinimumWidth(420);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(10);
    const auto section = [&](Icon glyph, const QString &name) {
        auto *row = new QHBoxLayout;
        auto *picture = new QLabel;
        picture->setPixmap(icon(glyph, theme::orange).pixmap(20));
        auto *title = new QLabel(name);
        title->setFont(theme::title());
        row->addWidget(picture);
        row->addWidget(title, 1);
        layout->addLayout(row);
    };
    const auto hint = [&](const QString &message) {
        auto *label = new QLabel(message);
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        label->setStyleSheet("color: " + theme::muted.name());
        layout->addWidget(label);
        return label;
    };
    section(Icon::Piano, text("MIDI & keys", "MIDI и клавиатура"));
#ifdef Q_OS_MACOS
    auto *row = new QHBoxLayout;
    auto *midi = new QComboBox;
    midi->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    auto *refresh = tool(Icon::Loop, text("Refresh devices", "Обновить устройства"), &dialog, 28);
    row->addWidget(midi, 1);
    row->addWidget(refresh);
    layout->addLayout(row);
    const auto reload = [&] {
        const auto sources = inputs.sources();
        midi->clear();
        midi->addItem(sources.isEmpty() ? text("No MIDI sources", "Нет MIDI-устройств")
                                        : text("MIDI off", "MIDI отключён"), 0u);
        for (const auto &source : sources)
            midi->addItem(icon(Icon::Music, theme::green), source.name, source.id);
        if (midi->findData(inputs.selectedSource()) < 0)
            inputs.selectSource(0);
        midi->setCurrentIndex(midi->findData(inputs.selectedSource()));
    };
    reload();
    QObject::connect(refresh, &QToolButton::clicked, &dialog, reload);
#endif
    hint(text("Close this window and play MIDI or A W S E D F T G Y H U J K (C4–C5). "
              "Choose a channel, arm REC and press Play to record notes into the current pattern.",
              "Закройте окно и играйте на MIDI или клавишах A W S E D F T G Y H U J K (C4–C5). "
              "Для записи нот в текущий паттерн выберите канал, включите REC и запустите воспроизведение."));
    layout->addSpacing(8);
    section(Icon::Wave, text("Default microphone", "Микрофон по умолчанию"));
    hint(text("Choose a new WAV file. Stop adds the take at the playhead. "
              "Recording ends automatically after 2 minutes or at the end of the playlist.",
              "Выберите новый WAV-файл. Стоп добавит запись в позицию курсора. "
              "Автостоп через 2 минуты или в конце плейлиста."));
    auto *actions = new QHBoxLayout;
    auto *track = new QComboBox;
    for (int i = 1; i <= TrackCount; ++i)
        track->addItem(icon(Icon::Playlist), text("Track %1", "Трек %1").arg(i));
    auto *record = new QPushButton;
    auto *close = new QPushButton;
    for (auto *button : {record, close}) {
        button->setAutoDefault(false);
        button->setMinimumHeight(28);
    }
    actions->addWidget(track);
    actions->addWidget(record, 1);
    actions->addWidget(close);
    layout->addLayout(actions);
    auto *status = hint({});
    const auto message = [status](const QString &value, QColor colour) {
        status->setStyleSheet("color: " + colour.name());
        status->setText(value);
    };
    const auto recording = [&](bool on) {
        track->setEnabled(!on);
        record->setEnabled(true);
        record->setIcon(icon(on ? Icon::Stop : Icon::Record, theme::red));
        record->setText(on ? text("Stop and add", "Стоп и добавить") : text("Record WAV…", "Записать WAV…"));
        close->setText(on ? text("Discard", "Отменить") : text("Done", "Готово"));
#ifdef Q_OS_MACOS
        midi->setEnabled(!on);
        refresh->setEnabled(!on);
#endif
    };
    recording(false);
#ifdef Q_OS_MACOS
    QObject::connect(midi, &QComboBox::activated, &dialog, [&] {
        if (!inputs.selectSource(midi->currentData().toUInt())) {
            reload();
            message(text("Cannot connect MIDI input.", "Не удалось подключить MIDI-вход."), theme::red);
        } else {
            status->clear();
        }
    });
#endif
    QObject::connect(close, &QPushButton::clicked, &dialog, &QDialog::reject);
    QObject::connect(&inputs, &Inputs::takeFinished, &dialog, [&](const QString &error) {
        recording(false);
        if (error.isEmpty())
            message(text("Take added to the playlist.", "Запись добавлена в плейлист."), theme::green);
        else
            message(error, theme::red);
    });
    QObject::connect(&inputs, &Inputs::progress, &dialog, [&](int seconds, int limit) {
        status->setText(text("Recording  %1 / %2 s", "Запись  %1 / %2 с").arg(seconds).arg(limit));
    });
    QObject::connect(record, &QPushButton::clicked, &dialog, [&] {
        if (!track->isEnabled()) {
            inputs.stopTake();
            return;
        }
        auto path = QFileDialog::getSaveFileName(&dialog, text("New recording", "Новая запись"),
            "AMStudio-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".wav",
            "WAV (*.wav)", nullptr, QFileDialog::DontConfirmOverwrite);
        if (path.isEmpty())
            return;
        if (!path.endsWith(".wav", Qt::CaseInsensitive))
            path += ".wav";
        const auto begin = [&, path](bool granted) {
            if (!dialog.isVisible())
                return;
            recording(false);
            if (!granted) {
                message(text("Allow microphone access in system privacy settings.",
                             "Разрешите доступ к микрофону в настройках конфиденциальности."), theme::red);
                return;
            }
            const auto error = inputs.startTake(path, track->currentIndex());
            if (!error.isEmpty())
                message(error, theme::red);
            else {
                recording(true);
                message(text("Recording…", "Идёт запись…"), theme::red);
            }
        };
#if QT_CONFIG(permissions)
        const QMicrophonePermission permission;
        const auto access = qApp->checkPermission(permission);
        if (access == Qt::PermissionStatus::Undetermined) {
            record->setEnabled(false);
            qApp->requestPermission(permission, &dialog, [begin](const QPermission &result) {
                begin(result.status() == Qt::PermissionStatus::Granted);
            });
        } else {
            begin(access == Qt::PermissionStatus::Granted);
        }
#elif defined(Q_OS_MACOS)
        begin(false);
#else
        begin(true);
#endif
    });
    dialog.exec();
    inputs.cancelTake();
}
}
