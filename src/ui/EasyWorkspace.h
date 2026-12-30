#pragma once

#include <QWidget>
#include <array>

class QStackedWidget;
class QPushButton;

namespace am {
class Session;
enum Panel { Playlist, Piano, Rack, Mixer, Browser };

class EasyWorkspace final : public QWidget {
    Q_OBJECT
public:
    EasyWorkspace(Session &session, QWidget *parent);
    int current() const;
    void navigate(int index, bool user = true);
signals:
    void inputsRequested();
private:
    Session &session;
    QStackedWidget *pages;
    std::array<QPushButton *, 5> navigation;
};
}
