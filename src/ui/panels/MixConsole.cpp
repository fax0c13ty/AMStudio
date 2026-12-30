#include "ui/panels/MixConsole.h"
#include "application/Session.h"
#include "ui/panels/AutomationEditor.h"
#include "ui/panels/MixerWindow.h"
#include "ui/theme/Icons.h"
#include "ui/widgets/Controls.h"

#include <QBoxLayout>
#include <QComboBox>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QToolButton>
#include <algorithm>
#include <cmath>

namespace am {
namespace {
class ChannelStrip final : public QWidget {
public:
    ChannelStrip(Session &s, int index, QWidget *parent)
        : QWidget(parent), insert(index), accent(index ? theme::channel(index - 1) : theme::amber)
    {
        constexpr Icon symbols[]{Icon::Speaker, Icon::Kick, Icon::Clap, Icon::Hat, Icon::Snare, Icon::Piano};
        symbol = icon(symbols[index], accent);
        const auto name = index ? channelLabel(index - 1) : mixerTrackName(0);
        setAccessibleName(name);
        auto *strip = new QVBoxLayout(this);
        strip->setContentsMargins(8, 46, 8, 10);
        strip->setSpacing(8);

        auto *effect = new QComboBox(this);
        effect->setObjectName(QString("effect%1").arg(index));
        effect->setAccessibleName(name + text(": First effect", ": Первый эффект"));
        effect->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        effect->setFixedHeight(28);
        effect->setCursor(Qt::PointingHandCursor);
        effect->addItem(text("No effect", "Без эффекта"), "");
        for (const auto *value : Effects)
            effect->addItem(mixerEffectName(value), value);
        strip->addWidget(effect);

        auto *bank = new QHBoxLayout;
        bank->setContentsMargins(30, 8, 0, 8);
        bank->setSpacing(12);
        meter = new AMLevelMeter(this);
        meter->setAccessibleName(name + text(": Stereo level", ": Уровень стереосигнала"));
        meter->setToolTip(meter->accessibleName() + text(" (dB)", " (дБ)"));
        meter->setMaximumWidth(34);
        bank->addWidget(meter, 2);
        gain = new AMFader(this);
        gain->setObjectName(QString("gain%1").arg(index));
        gain->setLabel(name + text(": Volume", ": Громкость"));
        bank->addWidget(gain, 5);
        strip->addLayout(bank, 1);

        auto *readout = new QHBoxLayout;
        readout->setSpacing(6);
        auto *mute = tool(Icon::Mute, name + text(": Mute", ": Заглушить"), this, 30);
        mute->setObjectName(QString("mute%1").arg(index));
        mute->setCheckable(true);
        mute->setFocusPolicy(Qt::StrongFocus);
        mute->setIconSize({17, 17});
        mute->setCursor(Qt::PointingHandCursor);
        readout->addWidget(mute);
        auto *db = new QLabel(this);
        db->setFont(theme::font(12, true, true));
        db->setAlignment(Qt::AlignCenter);
        db->setFixedHeight(30);
        db->setToolTip(gain->accessibleName());
        readout->addWidget(db, 1);
        strip->addLayout(readout);

        auto *automation = new QPushButton(text("Automation", "Автоматизация"), this);
        automation->setObjectName(QString("automation%1").arg(index));
        automation->setAccessibleName(name + text(": Edit volume curve", ": Изменить кривую громкости"));
        automation->setToolTip(automation->accessibleName());
        automation->setFixedHeight(29);
        automation->setIconSize({15, 15});
        automation->setCursor(Qt::PointingHandCursor);
        strip->addWidget(automation);

        connect(effect, &QComboBox::activated, this, [=, &s](int row) {
            s.edit(effect->accessibleName(), [=](Project &p) {
                p.mixer[index].effects.front() = effect->itemData(row).toString().toStdString();
            });
        });
        connect(gain, &AMValueControl::valueEdited, this, [this, index, &s](double value) {
            s.edit(gain->accessibleName(), [=](Project &p) { p.mixer[index].gain = value; },
                   QString("gain:%1").arg(index));
        });
        connect(mute, &QToolButton::clicked, this, [=, &s](bool checked) {
            s.edit(mute->accessibleName(), [=](Project &p) { p.mixer[index].mute = checked; });
        });
        connect(automation, &QPushButton::clicked, this, [this, &s] { editAutomation(s, insert, window()); });
        connect(&s, &Session::frame, this, [this, &s] {
            meter->setLevels(s.level(insert, 0), s.level(insert, 1));
        });
        const auto refresh = [=, &s, this] {
            const auto &track = s.project().mixer[index];
            effect->setCurrentIndex(effect->findData(QString::fromStdString(track.effects.front())));
            effect->setToolTip(effect->accessibleName() + "\n" + effect->currentText());
            gain->setValue(track.gain);
            mute->setChecked(track.mute);
            const QString level = track.gain > 0 ? QString::number(20 * std::log10(track.gain), 'f', 1) : "−∞";
            db->setText(level + text(" dB", " дБ"));
            const bool automated = std::ranges::any_of(s.project().automation, [index](const auto &clip) {
                return clip.insert == index;
            });
            automation->setIcon(icon(Icon::Wave, automated ? theme::signal : theme::silver));
        };
        connect(&s, &Session::changed, this, refresh);
        refresh();
    }

private:
    const int insert;
    const QColor accent;
    QIcon symbol;
    AMLevelMeter *meter;
    AMFader *gain;

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const int left = insert ? 1 : 4;
        p.fillRect(rect(), QColor("#15191D"));
        p.fillRect(left, 1, width() - left - 1, height() - 2, theme::console);
        p.fillRect(left, 1, 1, height() - 2, theme::hairline);
        p.fillRect(left + 1, 3, width() - left - 2, 34, theme::panel);
        p.fillRect(left, 1, width() - left - 1, 3, accent);
        p.fillRect(left, 37, width() - left - 1, 1, theme::inset);
        symbol.paint(&p, QRect(10, 11, 18, 18));
        p.setFont(theme::font(width() < 146 ? 13 : 14, true));
        p.setPen(theme::ink);
        p.drawText(QRect(34, 4, width() - 40, 33), Qt::AlignVCenter, accessibleName());
        if (width() >= 158) {
            p.setFont(theme::font(11, true, true));
            p.setPen(theme::muted);
            p.drawText(QRect(0, 4, width() - 11, 33), Qt::AlignRight | Qt::AlignVCenter,
                       insert ? QString("0%1").arg(insert) : "LR");
        }

        const int rail = gain->x() + gain->width() / 2;
        p.setPen(theme::hairline);
        p.setBrush(theme::inset);
        p.drawRoundedRect(QRect(rail - 5, gain->y() + 5, 10, gain->height() - 11), 4, 4);

        const auto well = meter->geometry();
        p.fillRect(well.adjusted(-3, -3, 3, 4), theme::hairline);
        p.fillRect(well.adjusted(-3, -3, 3, 3), theme::inset);
        p.setFont(theme::font(10, false, true));
        int previous = -20;
        for (int db : {0, -3, -6, -9, -12, -18, -24, -36, -48}) {
            // The meter maps linear amplitude to height using its square root.
            const int y = well.bottom() - qRound((well.height() - 2) * std::pow(10., db / 40.));
            if (y - previous < 13)
                continue;
            previous = y;
            p.setPen(db == 0 ? theme::amber : theme::muted);
            p.drawLine(well.left() - 9, y, well.left() - 5, y);
            p.drawText(QRect(0, y - 7, well.left() - 12, 14), Qt::AlignRight | Qt::AlignVCenter,
                       QString::number(db));
        }
    }
};
}

MixConsole::MixConsole(Session &s, QWidget *parent) : QWidget(parent)
{
    setObjectName("mixConsole");
    setStyleSheet(R"(
        QComboBox {
            background:#191F24; border:1px solid #11161A; border-bottom-color:#414951;
            border-radius:3px; padding:0 16px 0 5px; font-size:11px;
        }
        QComboBox::drop-down { width:16px; }
        QComboBox:hover { background:#30373E; }
        QComboBox:focus { border-color:#FFB84D; }
        QToolButton:checked { background:#A53E39; border-color:#EF6763; }
        QLabel {
            color:#FFB84D; background:#11161A; border:1px solid #11161A;
            border-bottom-color:#414951; border-radius:3px;
        }
        QPushButton { font-size:11px; padding:0 2px; border-radius:3px; }
    )");
    auto *rack = new QHBoxLayout(this);
    rack->setContentsMargins(0, 0, 0, 0);
    rack->setSpacing(0);
    for (int i = 1; i <= ChannelCount; ++i)
        rack->addWidget(new ChannelStrip(s, i, this), 1);
    rack->addWidget(new ChannelStrip(s, 0, this), 1);
}
}
