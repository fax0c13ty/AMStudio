#pragma once

#include <QWidget>

namespace am {
class Session;

class ChannelRackWindow final : public QWidget {
    Q_OBJECT
public:
    explicit ChannelRackWindow(Session &session, QWidget *parent = nullptr);
    QSize sizeHint() const override { return {540, 245}; }
};
}
