#include "EditorViewActions.h"

#include <nebula/icons/IconCatalog.h>
#include <nebula/theme/widget/DesignThemeManager.h>

#include <QAction>
#include <QActionGroup>
#include <QColor>
#include <QKeySequence>
#include <QSignalBlocker>

EditorViewActions::EditorViewActions(QObject* parent)
    : QObject(parent)
{
    m_layoutGroup = new QActionGroup(this);
    m_layoutGroup->setExclusive(true);
    auto addLayoutAction = [this](
                               const QString& text,
                               const QString& objectName,
                               const QString& tip,
                               const QKeySequence& shortcut,
                               int mode) {
        auto* action = new QAction(text, this);
        action->setIconText(text);
        action->setObjectName(objectName);
        action->setCheckable(true);
        action->setData(mode);
        action->setToolTip(tip);
        action->setShortcut(shortcut);
        m_layoutGroup->addAction(action);
        connect(action, &QAction::triggered, this,
                [this, mode] { emit layoutModeRequested(mode); });
        return action;
    };
    m_editModeAction = addLayoutAction(
        tr("编辑"), QStringLiteral("EditModeAction"),
        tr("只显示源码栏 (Ctrl+Alt+S)"),
        QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_S), 0);
    m_previewModeAction = addLayoutAction(
        tr("预览"), QStringLiteral("PreviewModeAction"),
        tr("只显示预览栏 (Ctrl+Alt+P)"),
        QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_P), 1);
    m_splitModeAction = addLayoutAction(
        tr("分屏"), QStringLiteral("SplitModeAction"),
        tr("同时显示源码栏和预览栏 (Ctrl+Alt+L)"),
        QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_L), 2);
    m_splitModeAction->setChecked(true);
    m_liveModeAction = addLayoutAction(
        tr("所见即所得"), QStringLiteral("LiveModeAction"),
        tr("在 CodeMirror 中直接编辑并预览 Markdown (Ctrl+Alt+W)"),
        QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_W), 3);
    bindIcon(m_editModeAction,
             QStringLiteral("ic_fluent_edit_20_regular"), 16);
    bindIcon(m_previewModeAction,
             QStringLiteral("ic_fluent_eye_20_regular"), 16);
    bindIcon(m_splitModeAction,
             QStringLiteral("ic_fluent_layout_column_two_20_regular"), 16);
    bindIcon(m_liveModeAction,
             QStringLiteral("ic_fluent_window_edit_20_regular"), 16);

    m_renderGroup = new QActionGroup(this);
    m_renderGroup->setObjectName(QStringLiteral("RenderModeGroup"));
    m_renderGroup->setExclusive(true);
    auto addRenderAction = [this](
                               const QString& text, int backend) {
        auto* action = new QAction(text, this);
        action->setCheckable(true);
        action->setData(backend);
        m_renderGroup->addAction(action);
        connect(action, &QAction::triggered, this,
                [this, backend] {
                    emit renderBackendRequested(backend);
                });
        return action;
    };
    m_renderQtAction = addRenderAction(tr("Qt 原生"), 1);
    m_renderMd4cAction = addRenderAction(tr("md4c + Qt"), 0);
    m_renderWebEngineAction =
        addRenderAction(tr("md4c + WebEngine"), 2);
    m_renderQmlAction = addRenderAction(tr("QML 增强"), 3);
#ifdef NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW
    m_liveModeAction->setVisible(false);
    m_renderWebEngineAction->setVisible(false);
    m_renderQmlAction->setVisible(false);
    m_renderMd4cAction->setChecked(true);
#else
    m_renderWebEngineAction->setChecked(true);
#endif

    m_navigationBarAction = addIconAction(
        tr("显示或隐藏左侧停靠窗"),
        QStringLiteral("ic_fluent_panel_left_20_regular"), 16);
    m_navigationBarAction->setObjectName(
        QStringLiteral("LeftDockToggleAction"));
    m_navigationBarAction->setCheckable(true);
    m_navigationBarAction->setChecked(true);
    connect(m_navigationBarAction, &QAction::toggled,
            this, &EditorViewActions::navigationDockToggled);

    m_rightDockAction = addIconAction(
        tr("显示或隐藏右侧停靠窗"),
        QStringLiteral("ic_fluent_panel_right_20_regular"), 16);
    m_rightDockAction->setObjectName(
        QStringLiteral("RightDockToggleAction"));
    m_rightDockAction->setCheckable(true);
    connect(m_rightDockAction, &QAction::toggled,
            this, &EditorViewActions::rightDockToggled);

    m_outlineAction = addIconAction(
        tr("左侧导航"),
        QStringLiteral("ic_fluent_text_bullet_list_ltr_20_regular"), 16);
    m_outlineAction->setCheckable(true);
    m_outlineAction->setChecked(true);
    m_outlineAction->setToolTip(
        tr("显示或隐藏左侧导航 (Ctrl+Shift+O)"));
    m_outlineAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O));
    connect(m_outlineAction, &QAction::toggled,
            this, &EditorViewActions::outlineToggled);

    m_openDocumentsAction = addIconAction(
        tr("打开的标签"),
        QStringLiteral("ic_fluent_tab_20_regular"), 16);
    m_openDocumentsAction->setCheckable(true);
    m_openDocumentsAction->setChecked(true);
    m_openDocumentsAction->setToolTip(
        tr("显示或隐藏打开的标签列表"));
    connect(m_openDocumentsAction, &QAction::toggled,
            this, &EditorViewActions::openDocumentsToggled);

    m_navigationGroup = new QActionGroup(this);
    m_navigationGroup->setExclusive(true);
    auto addNavigationAction = [this](
                                   const QString& text,
                                   const QString& objectName,
                                   const QString& tip,
                                   int page) {
        const QString iconName = page == 0
            ? QStringLiteral("ic_fluent_notebook_20_regular")
            : (page == 1
                   ? QStringLiteral(
                         "ic_fluent_text_bullet_list_ltr_20_regular")
                   : (page == 2
                          ? QStringLiteral(
                                "ic_fluent_sparkle_20_regular")
                          : QStringLiteral(
                                "ic_fluent_search_20_regular")));
        auto* action = addIconAction(text, iconName);
        action->setObjectName(objectName);
        action->setCheckable(true);
        action->setToolTip(tip);
        m_navigationGroup->addAction(action);
        connect(action, &QAction::triggered, this,
                [this, page] { emit navigationPageRequested(page); });
        return action;
    };
    m_notebooksNavAction = addNavigationAction(
        tr("知识库"), QStringLiteral("NotebooksNavAction"),
        tr("显示知识库结构"), 0);
    m_notebooksNavAction->setChecked(true);
    m_searchNavAction = addNavigationAction(
        tr("搜索"), QStringLiteral("SearchNavAction"),
        tr("搜索知识库中的内容和文件 (Ctrl+Shift+F)"), 3);
    m_searchNavAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F));
    m_outlineNavAction = addIconAction(
        tr("大纲"),
        QStringLiteral("ic_fluent_text_bullet_list_ltr_20_regular"));
    m_outlineNavAction->setObjectName(
        QStringLiteral("OutlineNavAction"));
    m_outlineNavAction->setCheckable(true);
    m_outlineNavAction->setChecked(false);
    m_outlineNavAction->setToolTip(
        tr("在右侧显示或隐藏当前文档大纲"));
    connect(
        m_outlineNavAction, &QAction::toggled,
        this, &EditorViewActions::outlineNavigationToggled);
    m_aiNavAction = addNavigationAction(
        tr("AI 对话"), QStringLiteral("AiNavAction"),
        tr("显示 AI 对话与会话历史"), 2);

    m_settingsAction = addIconAction(
        tr("设置"), QStringLiteral("ic_fluent_settings_20_regular"));
    m_settingsAction->setObjectName(QStringLiteral("SettingsAction"));
    m_settingsAction->setToolTip(tr("打开程序设置"));
    connect(m_settingsAction, &QAction::triggered,
            this, &EditorViewActions::settingsRequested);

    m_relationshipGraphAction = addIconAction(
        tr("关系图谱"),
        QStringLiteral("ic_fluent_flowchart_20_regular"), 18);
    m_relationshipGraphAction->setObjectName(
        QStringLiteral("RelationshipGraphAction"));
    m_relationshipGraphAction->setToolTip(
        tr("打开当前笔记的关系图谱"));
    connect(m_relationshipGraphAction, &QAction::triggered,
            this, &EditorViewActions::relationshipGraphRequested);

    m_aiExtensionsAction = addIconAction(
        tr("扩展中心"),
        QStringLiteral("ic_fluent_puzzle_piece_20_regular"), 18);
    m_aiExtensionsAction->setObjectName(
        QStringLiteral("AiExtensionsAction"));
    m_aiExtensionsAction->setToolTip(
        tr("管理 Skills、Web 插件与 MCP 扩展"));
    connect(m_aiExtensionsAction, &QAction::triggered,
            this, &EditorViewActions::aiExtensionsRequested);

    m_wrapAction = new QAction(tr("自动换行"), this);
    m_wrapAction->setCheckable(true);
    m_wrapAction->setChecked(true);
    connect(m_wrapAction, &QAction::toggled,
            this, &EditorViewActions::wrapToggled);
}

QActionGroup* EditorViewActions::layoutGroup() const { return m_layoutGroup; }
QAction* EditorViewActions::editModeAction() const { return m_editModeAction; }
QAction* EditorViewActions::previewModeAction() const { return m_previewModeAction; }
QAction* EditorViewActions::splitModeAction() const { return m_splitModeAction; }
QAction* EditorViewActions::liveModeAction() const { return m_liveModeAction; }
QActionGroup* EditorViewActions::renderGroup() const { return m_renderGroup; }
QAction* EditorViewActions::renderQtAction() const { return m_renderQtAction; }
QAction* EditorViewActions::renderMd4cAction() const { return m_renderMd4cAction; }
QAction* EditorViewActions::renderWebEngineAction() const { return m_renderWebEngineAction; }
QAction* EditorViewActions::renderQmlAction() const { return m_renderQmlAction; }
QAction* EditorViewActions::navigationBarAction() const { return m_navigationBarAction; }
QAction* EditorViewActions::rightDockAction() const { return m_rightDockAction; }
QAction* EditorViewActions::outlineAction() const { return m_outlineAction; }
QAction* EditorViewActions::openDocumentsAction() const { return m_openDocumentsAction; }
QAction* EditorViewActions::wrapAction() const { return m_wrapAction; }
QAction* EditorViewActions::settingsAction() const { return m_settingsAction; }
QAction* EditorViewActions::relationshipGraphAction() const { return m_relationshipGraphAction; }
QAction* EditorViewActions::aiExtensionsAction() const { return m_aiExtensionsAction; }
QActionGroup* EditorViewActions::navigationGroup() const { return m_navigationGroup; }
QAction* EditorViewActions::notebooksNavAction() const { return m_notebooksNavAction; }
QAction* EditorViewActions::searchNavAction() const { return m_searchNavAction; }
QAction* EditorViewActions::outlineNavAction() const { return m_outlineNavAction; }
QAction* EditorViewActions::aiNavAction() const { return m_aiNavAction; }

void EditorViewActions::setLayoutMode(int mode)
{
    for (QAction* action : m_layoutGroup->actions()) {
        const QSignalBlocker blocker(action);
        action->setChecked(action->data().toInt() == mode);
    }
}

void EditorViewActions::setRenderBackend(int backend)
{
    for (QAction* action : m_renderGroup->actions()) {
        const QSignalBlocker blocker(action);
        action->setChecked(
            action->data().toInt() == backend);
    }
}

void EditorViewActions::refreshIcons()
{
    for (auto it = m_icons.cbegin(); it != m_icons.cend(); ++it) {
        it.key()->setIcon(Nebula::Icons::icon(
            it.value().first, it.value().second,
            DesignThemeManager::instance()->color(
                QStringLiteral("appTextMuted"),
                QColor(QStringLiteral("#9AA7B8")))));
    }
}

QAction* EditorViewActions::addIconAction(
    const QString& text,
    const QString& iconName,
    int size)
{
    auto* action = new QAction(text, this);
    bindIcon(action, iconName, size);
    return action;
}

void EditorViewActions::bindIcon(
    QAction* action, const QString& iconName, int size)
{
    m_icons.insert(action, {iconName, size});
    action->setIcon(Nebula::Icons::icon(
        iconName, size,
        DesignThemeManager::instance()->color(
            QStringLiteral("appTextMuted"),
            QColor(QStringLiteral("#9AA7B8")))));
}
