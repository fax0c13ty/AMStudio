#pragma once

#include <QWidget>
#include <array>

class QMenuBar;
class QToolButton;

namespace am {
class Session;
class TopTransportBar final : public QWidget {
    Q_OBJECT
public:
    explicit TopTransportBar(Session &session, QWidget *parent, bool easy);
    static QWidget *simpleTransport(Session &session, QWidget *parent);
    QMenuBar *menu;
    QToolButton *mcpButton = nullptr;
    std::array<QToolButton *, 5> panels;
signals:
    void hubRequested();
    void saveRequested();
    void languageRequested();
    void modeRequested();
    void exportRequested();
};
}
