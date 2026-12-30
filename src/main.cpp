#include "application/mcp/McpTransport.h"
#include "ui/MainWindow.h"
#include "ui/theme/Icons.h"

#include <QApplication>
#include <QFileInfo>
#include <string_view>

int main(int argc, char *argv[])
{
    QCoreApplication::setOrganizationName("AMStudio");
    QCoreApplication::setApplicationName("AMStudio");
    QCoreApplication::setApplicationVersion(AMSTUDIO_VERSION);
    if (argc == 2 && std::string_view(argv[1]) == "--mcp") {
        QCoreApplication bridge(argc, argv);
        return am::runMcpBridge();
    }
    QApplication app(argc, argv);
    am::theme::install(app);
    app.setWindowIcon(am::logo());
    am::Session session;
    am::MainWindow window(session);
    const QString file = app.arguments().value(1);
    if ((!file.endsWith(".ams", Qt::CaseInsensitive) ||
         !window.openFile(QFileInfo(file).absoluteFilePath())) && !window.chooseProject())
        return 0;
    window.show();
    return QApplication::exec();
}
