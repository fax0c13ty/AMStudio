#pragma once

#include "core/Project.h"
#include <QWidget>

class QAbstractButton;

namespace am {
class Session;

class BeatEditor final : public QWidget {
public:
    explicit BeatEditor(Session &session, QWidget *parent);
private:
    bool eventFilter(QObject *target, QEvent *event) override;
    Session &session;
    std::array<std::array<QAbstractButton *, 16>, ChannelCount> cells{};
    std::array<bool, 16> initial{};
    int lane = -1, start = 0, end = 0;
    bool drawing = false;
    int page = 0;
};

QWidget *instrumentStrip(Session &session, QWidget *parent);
void editInstrument(Session &session, QWidget *parent);
}
