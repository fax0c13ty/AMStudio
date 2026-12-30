#include "ui/McpDialog.h"
#include "application/mcp/McpServer.h"
#include "ui/theme/Icons.h"

#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>

namespace am {
void showMcpDialog(McpServer &server, QWidget *parent)
{
    QDialog dialog(parent);
    dialog.setObjectName("mcpDialog");
    dialog.setWindowTitle("AMStudio MCP");
    dialog.setMinimumWidth(552);
    auto &transport = server.transport;
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(24, 22, 24, 20);
    layout->setSpacing(14);
    auto *heading = new QHBoxLayout;
    auto *status = new QLabel(&dialog);
    status->setFont(theme::font(20, true));
    auto *enable = new QPushButton(&dialog);
    enable->setObjectName("toggleMcp");
    enable->setFixedHeight(34);
    heading->addWidget(status, 1);
    heading->addWidget(enable);
    layout->addLayout(heading);
    auto *detail = new QLabel(&dialog);
    layout->addWidget(detail);
    auto *hint = new QLabel(text(
        "While enabled, local programs running as you can read and edit music in this project and start playback. "
        "Opening another project or quitting closes access.",
        "Пока MCP включён, программы вашей учётной записи могут читать и менять музыку в этом проекте и запускать "
        "воспроизведение. При смене проекта или выходе доступ отключится."), &dialog);
    hint->setWordWrap(true);
    hint->setFont(theme::font(14));
    layout->addWidget(hint);
    const auto update = [&] {
        const bool on = transport.enabled();
        status->setText(on ? text("MCP is on", "MCP включён") : text("MCP is off", "MCP выключен"));
        enable->setIcon(icon(on ? Icon::Stop : Icon::Plugin, on ? theme::red : theme::signal));
        enable->setText(on ? text("Disable MCP", "Выключить MCP") : text("Enable MCP", "Включить MCP"));
        detail->setStyleSheet(on ? "color: #8DDEB6" : "color: #B4BEC7");
        detail->setText(on ? text("Local connections: %1", "Локальных подключений: %1").arg(transport.connections())
                           : text("No access to this project", "Доступ к проекту закрыт"));
    };
    QObject::connect(&transport, &McpTransport::stateChanged, &dialog, update);
    QObject::connect(enable, &QPushButton::clicked, &dialog, [&] {
        if (transport.enabled()) {
            transport.stop();
            return;
        }
        QString error;
        if (!transport.start(error)) {
            detail->setWordWrap(true);
            detail->setStyleSheet("color: #FF9589");
            detail->setText(text("Cannot enable MCP: ", "Не удалось включить MCP: ") + error);
        }
    });
    update();
    auto *title = new QLabel(text("Agent configuration (stdio)", "Настройки агента (stdio)"), &dialog);
    title->setFont(theme::font(14, true));
    layout->addWidget(title);
    const QJsonObject command{{"command", QCoreApplication::applicationFilePath()}, {"args", QJsonArray{"--mcp"}}};
    const QJsonObject config{{"mcpServers", QJsonObject{{"amstudio", command}}}};
    const auto json = QString::fromUtf8(QJsonDocument(config).toJson()).trimmed();
    auto *preview = new QPlainTextEdit(json, &dialog);
    preview->setFont(theme::font(12, false, true));
    preview->setReadOnly(true);
    preview->setAccessibleName(title->text());
    preview->setStyleSheet("background:#11161A; color:#D7E3EA; border:1px solid #363E46; padding:6px");
    preview->setFixedHeight(198);
    layout->addWidget(preview);
    auto *tip = new QLabel(text("Enable MCP, add this server to your client and reconnect. The guide is also available at amstudio://guide.",
        "Включите MCP, добавьте сервер в настройки клиента и переподключитесь. Инструкция доступна и по адресу amstudio://guide."), &dialog);
    tip->setWordWrap(true);
    layout->addWidget(tip);
    auto *row = new QHBoxLayout;
    auto *copy = new QPushButton(text("Copy JSON", "Копировать JSON"), &dialog);
    auto *guide = new QPushButton(text("Copy agent guide", "Копировать инструкцию для ИИ"), &dialog);
    auto *done = new QPushButton(text("Done", "Готово"), &dialog);
    done->setObjectName("primary");
    done->setDefault(true);
    for (auto *button : {copy, guide, done}) {
        button->setFixedHeight(34);
        button->setAutoDefault(false);
        row->addWidget(button);
    }
    row->insertStretch(2);
    layout->addLayout(row);
    QObject::connect(copy, &QPushButton::clicked, &dialog, [json, tip] {
        QApplication::clipboard()->setText(json);
        tip->setText(text("Configuration copied.", "Настройки скопированы."));
    });
    QObject::connect(guide, &QPushButton::clicked, &dialog, [tip] {
        QApplication::clipboard()->setText(McpServer::guide());
        tip->setText(text("Agent guide copied.", "Инструкция для агента скопирована."));
    });
    QObject::connect(done, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.exec();
}
}
