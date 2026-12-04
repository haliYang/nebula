#pragma once

#include <QWidget>

class QLabel;
class QComboBox;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QTextBrowser;
class QTabWidget;
class QToolButton;

namespace Nebula::Skills {
class Runtime;
}

namespace Nebula::Extensions {
class Runtime;
}

namespace Nebula::Mcp {
class Runtime;
}

class AiExtensionsPage final : public QWidget
{
    Q_OBJECT

public:
    explicit AiExtensionsPage(
        Nebula::Skills::Runtime* runtime,
        Nebula::Extensions::Runtime* extensionRuntime,
        Nebula::Mcp::Runtime* mcpRuntime,
        QWidget* parent = nullptr);

    void setWorkspaceSkillDirectories(
        const QStringList& directories);
    void refresh();

signals:
    void statusMessage(const QString& message);
    void openExtensionRequested(const QString& id);

private:
    void refreshSkillList();
    void showSkill(const QString& id);
    void showSkillResource(const QString& path);
    void updateButtons();
    void refreshMcpServers();
    void showMcpServer(const QString& id);
    void updateMcpButtons();
    void addMcpServer();
    void editMcpServer();
    void removeMcpServer();
    void connectMcpServer();
    void callMcpTool();
    void editMcpToolPermissions();

    Nebula::Skills::Runtime* m_runtime = nullptr;
    Nebula::Extensions::Runtime* m_extensionRuntime = nullptr;
    Nebula::Mcp::Runtime* m_mcpRuntime = nullptr;
    QStringList m_workspaceSkillDirectories;
    QListWidget* m_skillList = nullptr;
    QTextBrowser* m_details = nullptr;
    QTabWidget* m_skillDetailTabs = nullptr;
    QComboBox* m_skillResourceCombo = nullptr;
    QTextBrowser* m_skillResourcePreview = nullptr;
    QLabel* m_statusLabel = nullptr;
    QPushButton* m_importButton = nullptr;
    QPushButton* m_removeButton = nullptr;
    QToolButton* m_refreshButton = nullptr;
    bool m_refreshing = false;
    QString m_selectedSkillId;
    QListWidget* m_mcpList = nullptr;
    QTextBrowser* m_mcpDetails = nullptr;
    QPushButton* m_mcpAddButton = nullptr;
    QPushButton* m_mcpEditButton = nullptr;
    QPushButton* m_mcpRemoveButton = nullptr;
    QPushButton* m_mcpConnectButton = nullptr;
    QPushButton* m_mcpCallButton = nullptr;
    QPushButton* m_mcpPermissionButton = nullptr;
    bool m_refreshingMcp = false;
};
