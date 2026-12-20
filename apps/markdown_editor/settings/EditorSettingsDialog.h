#pragma once

#include "nebula/settings/AppSettings.h"

#include <QDialog>
#include <QHash>
#include <QStringList>

class AiExtensionsPage;
class QCloseEvent;
class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTimer;
class SettingsDialog;
class UpdateService;
class VersionManagerDialog;

namespace Nebula::Extensions {
class Runtime;
}
namespace Nebula::Mcp {
class Runtime;
}
namespace Nebula::Skills {
class Runtime;
}

class EditorSettingsDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit EditorSettingsDialog(
        const AppConfig& config,
        UpdateService* updateService,
        Nebula::Skills::Runtime* skillRuntime,
        Nebula::Extensions::Runtime* extensionRuntime,
        Nebula::Mcp::Runtime* mcpRuntime,
        QWidget* parent = nullptr);

    AppConfig config() const;
    void showPage(const QString& key);

signals:
    void settingsChanged(const AppConfig& config);
    void themeRequested(const QString& themeId);
    void extensionOpenRequested(const QString& extensionId);
    void updateInstallRequested();
    void statusMessage(const QString& message, int timeout);

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    QWidget* createAboutPage();
    QWidget* createConversationPage(const AppConfig& config);
    QWidget* createExtensionsPage(
        Nebula::Skills::Runtime* skillRuntime,
        Nebula::Extensions::Runtime* extensionRuntime,
        Nebula::Mcp::Runtime* mcpRuntime);
    QWidget* createUpdatePage();
    QWidget* createThemePage();
    QListWidgetItem* addNavigationItem(
        const QString& text,
        const QString& key,
        const QString& iconName,
        const QStringList& keywords = {});
    void addNavigationHeading(const QString& text);
    void applySearch(const QString& query);
    void refreshThemeButtons();
    void refreshThemeButtons(const QString& selectedThemeId);
    void refreshUpdateState();
    void scheduleSettingsChanged();
    void emitSettingsChanged();

    SettingsDialog* m_baseSettings = nullptr;
    UpdateService* m_updateService = nullptr;
    QLineEdit* m_searchEdit = nullptr;
    QListWidget* m_navigation = nullptr;
    QStackedWidget* m_pages = nullptr;
    QHash<QString, QPushButton*> m_themeButtons;
    AiExtensionsPage* m_extensionsPage = nullptr;
    VersionManagerDialog* m_versionManager = nullptr;
    QLabel* m_updateStatus = nullptr;
    QLabel* m_updateVersion = nullptr;
    QProgressBar* m_updateProgress = nullptr;
    QPushButton* m_updateAction = nullptr;
    QTimer* m_applyTimer = nullptr;
    QPlainTextEdit* m_systemPrompt = nullptr;
    QCheckBox* m_stream = nullptr;
    QDoubleSpinBox* m_temperature = nullptr;
    QSpinBox* m_maxTokens = nullptr;
};
