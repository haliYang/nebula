#pragma once

#include <nebula/novel/NovelProject.h>

#include <QWidget>

class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QCheckBox;

class NovelWorkbenchPanel final : public QWidget
{
    Q_OBJECT

public:
    explicit NovelWorkbenchPanel(
        Nebula::Novel::Project* project,
        QWidget* parent = nullptr);

    bool openProject(const QString& rootPath);
    void refresh();
    bool autoApplyEnabled() const;
    bool autoContinueEnabled() const;
    void setCanContinue(bool canContinue);
    bool applyActiveRunAutomatically();

signals:
    void projectChanged(const QString& rootPath);
    void noteActivated(const QString& filePath);
    void startRequested(
        const QString& rootPath,
        const QString& runId,
        const QString& brief);
    void continueRequested();
    void statusMessage(const QString& message, int timeout);

private:
    void createProject();
    void chooseProject();
    void startWriting();
    bool applyRun(bool confirm);
    void updateButtons();
    QString currentBrief() const;

    Nebula::Novel::Project* m_project = nullptr;
    QLabel* m_projectLabel = nullptr;
    QLabel* m_summaryLabel = nullptr;
    QLabel* m_stageLabel = nullptr;
    QListWidget* m_notes = nullptr;
    QPlainTextEdit* m_brief = nullptr;
    QListWidget* m_stagedFiles = nullptr;
    QPushButton* m_applyButton = nullptr;
    QPushButton* m_startButton = nullptr;
    QCheckBox* m_autoApply = nullptr;
    QCheckBox* m_autoContinue = nullptr;
    QPushButton* m_continueButton = nullptr;
    bool m_canContinue = false;
};
