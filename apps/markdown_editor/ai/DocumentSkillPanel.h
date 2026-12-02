#pragma once

#include <nebula/settings/AppSettings.h>
#include <nebula/skills/SkillRuntime.h>

#include <QWidget>
#include <QUrl>
#include <QVector>

class DocumentSkillController;
class MarkdownRuntime;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTabWidget;
class QTextBrowser;
class QTimer;
class QVBoxLayout;
namespace Nebula::WebEngineSuite {
class PreviewBackend;
}

class DocumentSkillPanel final : public QWidget
{
    Q_OBJECT

public:
    explicit DocumentSkillPanel(
        const QString& applicationDirectory,
        QWidget* parent = nullptr);

    void configure(
        const AppConfig& config,
        QVector<Nebula::Skills::Skill> skills,
        const QString& documentName,
        const QString& documentText,
        const QString& selectionText,
        const QUrl& baseUrl = QUrl());
    void cancelTask();
    void markApplied();

signals:
    void applyRequested(
        const QString& scope, const QString& markdown);
    void closeRequested();
    void statusMessage(const QString& message);

private:
    QString selectedScope() const;
    const Nebula::Skills::Skill* selectedSkill() const;
    const Nebula::Skills::EditorAction* selectedAction() const;
    void refreshActions();
    void updateOriginalPreview();
    void startOrCancel();
    void finishTask();
    void updateButtons();
    void requestApply();
    void ensureWebPreview();
    void renderWebResult();
    void restoreResultView();

    AppConfig m_config;
    QVector<Nebula::Skills::Skill> m_skills;
    QString m_documentName;
    QString m_documentText;
    QString m_selectionText;
    QString m_result;
    DocumentSkillController* m_controller = nullptr;
    QComboBox* m_skillCombo = nullptr;
    QComboBox* m_scopeCombo = nullptr;
    QComboBox* m_actionCombo = nullptr;
    QLabel* m_heading = nullptr;
    QLabel* m_status = nullptr;
    QTabWidget* m_resultTabs = nullptr;
    QWidget* m_webResultPage = nullptr;
    QVBoxLayout* m_webResultLayout = nullptr;
    QPlainTextEdit* m_original = nullptr;
    QPlainTextEdit* m_resultEdit = nullptr;
    QTextBrowser* m_diff = nullptr;
    MarkdownRuntime* m_markdownRuntime = nullptr;
    Nebula::WebEngineSuite::PreviewBackend* m_webPreview = nullptr;
    QTimer* m_webRenderTimer = nullptr;
    QUrl m_baseUrl;
    QPushButton* m_startButton = nullptr;
    QPushButton* m_applyButton = nullptr;
    QPushButton* m_copyButton = nullptr;
    bool m_refreshing = false;
    bool m_busy = false;
    bool m_finished = false;
};
