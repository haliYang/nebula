#pragma once

#include <nebula/mcp/McpRuntime.h>

#include <QDialog>

class QCheckBox;
class QLineEdit;
class QPlainTextEdit;

class McpServerDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit McpServerDialog(
        const Nebula::Mcp::ServerDefinition& server = {},
        QWidget* parent = nullptr);

    Nebula::Mcp::ServerDefinition server() const;

protected:
    void accept() override;

private:
    Nebula::Mcp::ServerDefinition m_server;
    QLineEdit* m_name = nullptr;
    QLineEdit* m_id = nullptr;
    QLineEdit* m_command = nullptr;
    QLineEdit* m_workingDirectory = nullptr;
    QPlainTextEdit* m_arguments = nullptr;
    QPlainTextEdit* m_environment = nullptr;
    QCheckBox* m_enabled = nullptr;
};
