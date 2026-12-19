#pragma once

#include <QHash>
#include <QObject>
#include <QPair>
#include <QString>

class QAction;
class QActionGroup;

class EditorViewActions final : public QObject
{
    Q_OBJECT

public:
    explicit EditorViewActions(QObject* parent = nullptr);

    QActionGroup* layoutGroup() const;
    QAction* editModeAction() const;
    QAction* previewModeAction() const;
    QAction* splitModeAction() const;
    QAction* liveModeAction() const;

    QActionGroup* renderGroup() const;
    QAction* renderQtAction() const;
    QAction* renderMd4cAction() const;
    QAction* renderWebEngineAction() const;
    QAction* renderQmlAction() const;

    QAction* navigationBarAction() const;
    QAction* rightDockAction() const;
    QAction* outlineAction() const;
    QAction* openDocumentsAction() const;
    QAction* wrapAction() const;
    QAction* settingsAction() const;
    QAction* relationshipGraphAction() const;
    QAction* aiExtensionsAction() const;

    QActionGroup* navigationGroup() const;
    QAction* notebooksNavAction() const;
    QAction* searchNavAction() const;
    QAction* outlineNavAction() const;
    QAction* aiNavAction() const;

    void setLayoutMode(int mode);
    void setRenderBackend(int backend);
    void refreshIcons();

signals:
    void layoutModeRequested(int mode);
    void renderBackendRequested(int backend);
    void navigationDockToggled(bool visible);
    void rightDockToggled(bool visible);
    void outlineToggled(bool visible);
    void outlineNavigationToggled(bool visible);
    void openDocumentsToggled(bool visible);
    void wrapToggled(bool enabled);
    void settingsRequested();
    void relationshipGraphRequested();
    void aiExtensionsRequested();
    void navigationPageRequested(int page);

private:
    QAction* addIconAction(
        const QString& text,
        const QString& iconName,
        int size = 18);
    void bindIcon(
        QAction* action, const QString& iconName, int size);

    QActionGroup* m_layoutGroup = nullptr;
    QAction* m_editModeAction = nullptr;
    QAction* m_previewModeAction = nullptr;
    QAction* m_splitModeAction = nullptr;
    QAction* m_liveModeAction = nullptr;
    QActionGroup* m_renderGroup = nullptr;
    QAction* m_renderQtAction = nullptr;
    QAction* m_renderMd4cAction = nullptr;
    QAction* m_renderWebEngineAction = nullptr;
    QAction* m_renderQmlAction = nullptr;
    QAction* m_navigationBarAction = nullptr;
    QAction* m_rightDockAction = nullptr;
    QAction* m_outlineAction = nullptr;
    QAction* m_openDocumentsAction = nullptr;
    QAction* m_wrapAction = nullptr;
    QAction* m_settingsAction = nullptr;
    QAction* m_relationshipGraphAction = nullptr;
    QAction* m_aiExtensionsAction = nullptr;
    QActionGroup* m_navigationGroup = nullptr;
    QAction* m_notebooksNavAction = nullptr;
    QAction* m_searchNavAction = nullptr;
    QAction* m_outlineNavAction = nullptr;
    QAction* m_aiNavAction = nullptr;
    QHash<QAction*, QPair<QString, int>> m_icons;
};
