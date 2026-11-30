#pragma once

#include <QDialog>

class QTableWidget;

namespace Nebula::Mcp {
class Runtime;
}

class McpToolPermissionDialog final : public QDialog
{
    Q_OBJECT

public:
    McpToolPermissionDialog(
        Nebula::Mcp::Runtime* runtime,
        const QString& serverId,
        QWidget* parent = nullptr);

protected:
    void accept() override;

private:
    Nebula::Mcp::Runtime* m_runtime = nullptr;
    QString m_serverId;
    QTableWidget* m_table = nullptr;
};
