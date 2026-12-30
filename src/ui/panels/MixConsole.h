#pragma once

#include <QWidget>

namespace am {
class Session;

class MixConsole final : public QWidget {
    Q_OBJECT
public:
    explicit MixConsole(Session &s, QWidget *parent = nullptr);
};
}
