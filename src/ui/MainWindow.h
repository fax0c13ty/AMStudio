#pragma once

#include "application/Session.h"
#include <QMainWindow>
#include <array>

namespace am {
class EasyWorkspace;
class Inputs;
class McpServer;
class MainWindow final : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(Session &session);
    bool chooseProject();
    bool openFile(const QString &path);
protected:
    void closeEvent(QCloseEvent *) override;

private:
    void build();
    void togglePanel(int index);
    void resetLayout();
    void restoreProportions();
    void switchMode();
    void choosePlugin();
    void record();
    void updateTitle();
    bool save(bool as = false);
    bool confirm();
    Session &session;
    Inputs *inputs;
    McpServer *mcp;
    EasyWorkspace *easy = nullptr;
    bool simple = true;
    std::array<QDockWidget *, 5> docks{};
    QByteArray initialLayout, studioLayout;
};
}
