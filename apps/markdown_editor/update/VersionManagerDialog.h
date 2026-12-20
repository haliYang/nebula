#pragma once

#include <QDialog>

class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class UpdateService;

class VersionManagerDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit VersionManagerDialog(
        UpdateService* service,
        QWidget* parent = nullptr);
    void setEmbeddedMode(bool embedded);

private:
    void loadReleases();
    void populateReleases();
    void updateSelection(
        QListWidgetItem* current,
        QListWidgetItem* previous);
    void applySelectedVersion();

    UpdateService* m_service = nullptr;
    QLabel* m_currentLabel = nullptr;
    QLabel* m_statusLabel = nullptr;
    QListWidget* m_versionList = nullptr;
    QPushButton* m_retryButton = nullptr;
    QPushButton* m_applyButton = nullptr;
};
