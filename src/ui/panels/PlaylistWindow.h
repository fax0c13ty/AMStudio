#pragma once

#include <QWidget>

namespace am {
class Session;

class PlaylistWindow final : public QWidget {
    Q_OBJECT
public:
    explicit PlaylistWindow(Session &session, QWidget *parent = nullptr);
    QSize sizeHint() const override { return {600, 320}; }
};
}
