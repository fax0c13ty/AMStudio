#pragma once

class QWidget;

namespace am {
class McpServer;
void showMcpDialog(McpServer &server, QWidget *parent);
}
