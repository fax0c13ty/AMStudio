#pragma once

#include <QWidget>

namespace am {
class Session;

class BrowserPanel final : public QWidget {
    Q_OBJECT
public:
    explicit BrowserPanel(Session &session, QWidget *parent = nullptr);
    QSize sizeHint() const override { return {215, 400}; }
};
}
