#pragma once

#include <QByteArray>
#include <QHash>
#include <QMainWindow>
#include <QPair>
#include <QPixmap>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QVector>

#include <functional>

#include <nebula/conversation/Conversation.h>
#include <nebula/markdown/MarkdownRenderer.h>
#include <nebula/settings/AppSettings.h>

#include "preview/OutlineParser.h"
#include "notebooks/NotebookRepository.h"
#include "document/DocumentSessionStore.h"
#include "document/DocumentWorkspace.h"
#include "document/TabNavigationHistory.h"

class QAction;
class QActionGroup;
class QImage;
class QDockWidget;
class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;
class QEvent;
class QFrame;
class QGridLayout;
class QHBoxLayout;
class QLabel;
class MarkdownHighlighter;
class NotebookPanel;
class NotebookWorkflow;
class SearchPanel;
class ConversationPanel;
class AiExtensionsPage;
class DocumentSkillPanel;
class McpToolBridge;
class DocumentTabsController;
class DockVisibilityAnimator;
class WindowChromeController;
class FormattingToolBar;
enum class FormattingCommand;
class EditorSettingsDialog;
class EditorViewActions;
class MarkdownEditorCommands;
class MarkdownPreviewBridge;
class WebPreviewController;
class PreviewCoordinator;
class MarkdownRuntime;
class MarkdownTextEdit;
class QMenu;
class QMimeData;
class QPlainTextEdit;
class QProgressBar;
class QProgressDialog;
class ConversationController;
class MarkdownExportService;
class QCloseEvent;
class QPoint;
class QPushButton;
class QResizeEvent;
class QShowEvent;
class QSplitter;
class QStackedWidget;
class QTabBar;
class QTextDocument;
class QTimer;
class QToolBar;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;
class QUrl;
class QWebChannel;
class HtmlHighlighter;
class StructuredDataHighlighter;
namespace Nebula::DocxExport {
class Exporter;
}
class SettingsDialog;
class ThemeBackgroundWidget;
class ThemeTransition;
class LiveEditorController;
class RelationshipGraphPageController;
class UpdateService;
class VersionManagerDialog;
class LinkRelationsPanel;
class MarkdownRelationsController;
class SelectionTranslationController;
class WebExtensionPage;
struct MarkdownRelationsResult;
namespace Nebula::Skills {
class Runtime;
}
namespace Nebula::Extensions {
class Runtime;
}
namespace Nebula::Mcp {
class Runtime;
}

class MarkdownEditorWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit MarkdownEditorWindow(QWidget* parent = nullptr);
    ~MarkdownEditorWindow() override;

    bool openMarkdownFile(const QString& filePath);
    bool exportCurrentDocumentToHtml(const QString& filePath);
    bool exportCurrentDocumentToPdf(const QString& filePath);
    Q_INVOKABLE void openPreviewLink(const QUrl& url);
    Q_INVOKABLE void copyPreviewText(const QString& text);
    Q_INVOKABLE void togglePreviewTask(int taskIndex);
    void startBackgroundInitialization();
    void finishStartupPresentation();

protected:
    void changeEvent(QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
#ifdef Q_OS_WIN
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    bool nativeEvent(const QByteArray& eventType, void* message,
                     qintptr* result) override;
#else
    bool nativeEvent(const QByteArray& eventType, void* message,
                     long* result) override;
#endif
#endif

private:
    using DocumentTab = DocumentWorkspace::Tab;
    using DocumentTabType = DocumentWorkspace::Type;
    enum class DocumentView {
        Primary,
        Secondary
    };
    void createActions();
    void createMenus();
    void createToolBars();
    void createWorkspace();
    void createOutlineDock();
    void createSearchDock();
    void createDocumentSkillDock();
    void setupUpdateService();
    void handleUpdateButtonClicked();
    void refreshUpdateButton();
    void installPreparedUpdate();
    void showVersionManager();
    void createRelationDocks();
    void showBacklinksDock(bool visible);
    void showOutlinksDock(bool visible);
    void scheduleLinkRelations();
    void updateLinkRelationAvailability();
    void handleLinkRelations(
        const MarkdownRelationsResult& result);
    void navigateRelationReference(
        const QString& path,
        const QString& fragment,
        int line,
        bool backlink);
    void setLeftNavigationVisible(bool visible);
    void activateLeftNavigationDock(QDockWidget* dock);
    void showRightDock(QDockWidget* dock, bool visible);
    void syncLeftNavigationAction();
    void setRightDocksVisible(bool visible);
    void syncRightDockAction();
    void createStatusBar();
    void createSecondaryView();
    void refreshSecondaryTabs(quint64 preferredTabId = 0);
    void rebuildSecondaryTabBar(quint64 preferredTabId = 0);
    void rebuildSecondaryOverflowMenu();
    void populateSecondaryTabContextMenu(
        QMenu& menu, int secondaryIndex);
    void activateSecondaryTab(int visibleIndex);
    void moveTabToSecondaryView(int index);
    void moveSecondaryTabToPrimaryView(int visibleIndex);
    void closeSecondaryTab(int visibleIndex);
    bool maybeSaveSecondaryTab(int workspaceIndex);
    void refreshPrimaryTabMembership();
    void setActiveDocumentView(DocumentView view);
    void refreshActiveViewInformationDocks();
    int secondaryTabIndexForId(quint64 tabId) const;
    DocumentTab* activeDocumentTab() const;
    DocumentTab* documentTabForView(DocumentView view) const;
    void activateDocumentTabForCommand(int index);
    MarkdownTextEdit* activeTextEditor() const;
    void setupDocumentTabs();
    void updateDocumentTabAlignment();
    void scheduleDocumentTabAlignmentUpdate();
    void initializeInitialWorkspace(bool sessionRestored);
    void initializeDeferredServices();
    void showEmptyWorkspace();
    void openPathLocation(const QString& path);
    void openSearchResult(
        const QString& filePath,
        int line,
        int column,
        int length);
    void openWikiLink(
        const QString& target,
        const QString& fragment);
    void openDocumentLink(const QString& target);
    void revealWikiLinkHeading(const QString& fragment);
    QString notebookRootForPath(const QString& path) const;
    void configureDocumentHighlighter(DocumentTab* tab);
    int addDocumentTab(const QString& content,
                       const QString& filePath,
                       const QString& title = QString(),
                       bool activate = true,
                       DocumentTabType type = DocumentTabType::Markdown,
                       const QString& conversationId = QString(),
                       bool loading = false,
                       const QString& extensionId = QString());
    void continueLargeDocumentLoad(quint64 loadSerial);
    void activateDocumentTab(int index);
    void closeDocumentTab(int index);
    void connectDocumentDirtyTracking(QTextDocument* document);
    void storeActiveDocumentState();
    void applyHighlighterTheme();
    enum class CloseApplicationDecision {
        Cancel,
        Close,
        CloseWithoutSaving
    };
    CloseApplicationDecision confirmCloseApplication();
    bool saveAllModifiedDocuments();
    bool maybeSaveAll();
    bool sessionPersistenceEnabled() const;
    void insertClipboardImage(const QImage& image);
    void saveSession(bool persistUnsavedChanges = true);
    bool restoreSession();
    void clearDocumentTabs();
    void loadNotebooks();
    void saveNotebooks();
    void refreshNotebookTree();
    void selectNavigationPage(int index);
    void updateDocumentPathsAfterRename(const QString& oldPath,
                                        const QString& newPath,
                                        bool directory);
    void detachDocumentsUnderPath(const QString& path, bool directory);
    void openDroppedMarkdownFiles(const QMimeData* mimeData);
    void loadAiConversations();
    void saveAiConversations();
    void deleteAiConversation(int index);
    int ensureAiConversationTab(
        bool activate,
        const QString& conversationId = QString());
    void showEditorSettings();
    int ensureRelationshipGraphTab(bool activate);
    int ensureAiExtensionsTab(bool activate);
    int openWebExtension(
        const QString& id,
        const QString& commandId = QString());
    int openOfficeDocument(const QString& filePath);
    int openPluginDocument(
        const QString& extensionId,
        const QString& filePath);
    void insertExtensionMarkdown(
        quint64 anchorTabId,
        const QString& markdown);
    void replaceExtensionDocumentRange(
        quint64 anchorTabId,
        int start,
        int end,
        const QString& expectedSha256,
        const QString& replacement);
    void refreshRelationshipGraph();
    void setRelationshipGraphViewMode(int mode);
    void refreshAiExtensions();
    void applyAiExtensionContext();
    void applySkillToCurrentDocument();
    void applyDocumentSkillOutput(
        const QString& scope, const QString& markdown);
    QStringList notebookRootPaths() const;
    QStringList workspaceSkillDirectories() const;
    void createAiConversation();
    void showAiConversationInTab(const QString& conversationId);
    void refreshAiTranscript(bool follow);
    QString buildAiTranscript(const Conversation& conversation) const;
    void sendAiMessage();
    bool ensureAiRequestConfig();
    Conversation* currentAiConversation();
    void applyTheme(bool renderContent = true);
    void updateWindowTitle();
    void updateDocumentStatus();
    void showStatusMessage(
        const QString& message,
        int timeout = 0);
    void setRendererStatus(
        const QString& description,
        const QString& tooltip = QString());
    void bindActionIcon(QAction* action,
                        const QString& iconName,
                        int size = 16);
    void refreshActionIcons();
    void schedulePreview();
    void renderPreview();
    bool isPreviewVisible() const;
    void showLargeDocumentPreviewHint();
    void showLoadingDocumentPreviewHint(int percentage);
    void exportHtml();
    void exportPdf();
    void exportWord();
    QString exportFilePath(const QString& suffix) const;
    void toggleTaskAtIndex(int taskIndex);
    void exportMermaidSvg(
        const QString& svg, const QString& suggestedName);
    void refreshThemeChoices();
    void selectTheme(const QString& themeId);
    enum class LayoutMode { Edit, Preview, Split, Live };
    void applyLayoutMode(LayoutMode mode);
    void applySecondaryLayoutMode(LayoutMode mode);
    void updateViewModeButtons();
    void updateSecondaryLayout();
    void updateSecondaryViewModeButtons();
    bool isSecondaryPreviewVisible() const;
    void scheduleSecondaryPreview();
    void renderSecondaryPreview();
    void activateRelativeSecondaryTab(int offset);
    void updateActiveDocumentLayout();
    void updateFormattingToolBarVisibility();
    void rebuildMoreOptionsMenu(DocumentView view);
    void applyRenderBackend(MarkdownRenderer::Backend backend);
    void toggleWebEngineDevTools(
        DocumentView view, bool visible);
    void syncDevToolsActionState();
    MarkdownRenderer::RenderOptions renderOptions() const;
    void updateHeadingOutline();
    void jumpToHeading(QTreeWidgetItem* item);
    void jumpPreviewToHeading(int headingIndex, const QString& title);
    void syncPreviewScrollFromEditor();
    bool ensureLiveEditor();
    void syncLiveEditorFromSource();
    void handleLiveEditorText(
        const QString& stateId, const QString& text);
    bool handleLiveFormattingCommand(
        FormattingCommand command, const QVariant& argument);
    void syncLiveSelectionToSource();

    void newDocument();
    bool saveDocument();
    bool saveDocumentAs();
    bool writeDocument(const QString& filePath);
    bool maybeSave();
    void renameDocumentFile(int index);
    void deleteDocumentFile(int index);
    void activateRelativeTab(int offset);
    void recordTabHistory(quint64 tabId);
    void pruneTabHistory();
    void resetTabHistory();
    void updateTabHistoryActions();
    void updateToolbarDocumentName();

    MarkdownRuntime* m_runtime = nullptr;
    ConversationController* m_conversationController = nullptr;
    MarkdownExportService* m_exportService = nullptr;
    Nebula::DocxExport::Exporter* m_docxExporter = nullptr;
    DocumentWorkspace* m_documentWorkspace = nullptr;
    MarkdownTextEdit* m_editor = nullptr;
    MarkdownTextEdit* m_secondaryEditor = nullptr;
    MarkdownEditorCommands* m_editorCommands = nullptr;
    MarkdownHighlighter* m_highlighter = nullptr;
    HtmlHighlighter* m_htmlHighlighter = nullptr;
    StructuredDataHighlighter* m_structuredHighlighter = nullptr;
    ThemeBackgroundWidget* m_background = nullptr;
    QFrame* m_editorPane = nullptr;
    QFrame* m_previewPane = nullptr;
    QStackedWidget* m_editorStack = nullptr;
    QSplitter* m_splitter = nullptr;
    QSplitter* m_documentViewSplitter = nullptr;
    QWidget* m_secondaryView = nullptr;
    QWidget* m_documentViewTitleBarSeparator = nullptr;
    QWidget* m_secondaryTabStrip = nullptr;
    QTabBar* m_secondaryTabs = nullptr;
    QToolButton* m_secondaryTabsOverflowButton = nullptr;
    QMenu* m_secondaryTabsOverflowMenu = nullptr;
    QWidget* m_primaryViewContainer = nullptr;
    QWidget* m_secondaryCommandBar = nullptr;
    QLabel* m_secondaryToolbarDocumentLabel = nullptr;
    QToolButton* m_secondaryPreviousTabButton = nullptr;
    QToolButton* m_secondaryNextTabButton = nullptr;
    QVector<QToolButton*> m_secondaryViewModeButtons;
    QToolButton* m_secondaryMoreOptionsButton = nullptr;
    QFrame* m_secondaryEditorPane = nullptr;
    QFrame* m_secondaryPreviewPane = nullptr;
    QSplitter* m_secondarySurfaceSplitter = nullptr;
    PreviewCoordinator* m_previewCoordinator = nullptr;
    PreviewCoordinator* m_secondaryPreviewCoordinator = nullptr;
    SelectionTranslationController*
        m_secondarySelectionTranslationController = nullptr;
    LiveEditorController* m_liveEditor = nullptr;
    int m_liveSelectionAnchor = 0;
    int m_liveSelectionHead = 0;
    bool m_liveSizeFallbackPending = false;
    QMenu* m_themeMenu = nullptr;
    QToolButton* m_themeMenuButton = nullptr;
    QMenu* m_renderModeMenu = nullptr;
    QMenu* m_secondaryRenderModeMenu = nullptr;
    QActionGroup* m_themeGroup = nullptr;
    ThemeTransition* m_themeTransition = nullptr;
    FormattingToolBar* m_formatToolBar = nullptr;
    EditorViewActions* m_viewActions = nullptr;
    QPixmap m_themeSnapshot;
    QTimer* m_renderTimer = nullptr;
    QTimer* m_secondaryRenderTimer = nullptr;
    QTimer* m_outlineTimer = nullptr;
    QTimer* m_scrollSyncTimer = nullptr;
    QTimer* m_aiTranscriptTimer = nullptr;
    QTimer* m_documentTabAlignmentTimer = nullptr;

    QAction* m_newAction = nullptr;
    QAction* m_openAction = nullptr;
    QAction* m_saveAction = nullptr;
    QAction* m_saveAsAction = nullptr;
    QAction* m_exportHtmlAction = nullptr;
    QAction* m_exportPdfAction = nullptr;
    QAction* m_exportWordAction = nullptr;
    QAction* m_closeTabAction = nullptr;
    QAction* m_nextTabAction = nullptr;
    QAction* m_previousTabAction = nullptr;
    QAction* m_newNotebookAction = nullptr;
    QAction* m_addNotebookAction = nullptr;
    QAction* m_newNotebookFolderAction = nullptr;
    QAction* m_newNotebookNoteAction = nullptr;
    QAction* m_refreshNotebooksAction = nullptr;
    QAction* m_devToolsAction = nullptr;
    QAction* m_selectionTranslationAction = nullptr;
    QHash<QAction*, QPair<QString, int>> m_actionIcons;
    QProgressDialog* m_docxProgressDialog = nullptr;
    bool m_docxPreparing = false;

    QLabel* m_documentLabel = nullptr;
    QDockWidget* m_outlineDock = nullptr;
    QDockWidget* m_notebookDock = nullptr;
    QDockWidget* m_searchDock = nullptr;
    QDockWidget* m_aiDock = nullptr;
    DockVisibilityAnimator* m_dockAnimator = nullptr;
    QFrame* m_dockSeparatorHighlight = nullptr;
    QWidget* m_statusActionBar = nullptr;
    QLabel* m_statusMessageLabel = nullptr;
    QTimer* m_statusMessageTimer = nullptr;
    QPointer<QDockWidget> m_activeRightDock;
    QWidget* m_updateButtonHost = nullptr;
    QToolButton* m_updateButton = nullptr;
    QLabel* m_updateBadge = nullptr;
    QProgressBar* m_updateProgress = nullptr;
    QToolButton* m_versionButton = nullptr;
    QToolButton* m_backlinksButton = nullptr;
    QToolButton* m_outlinksButton = nullptr;
    QToolButton* m_outlineStatusButton = nullptr;
    UpdateService* m_updateService = nullptr;
    QPointer<VersionManagerDialog> m_versionManagerDialog;
    QDockWidget* m_backlinksDock = nullptr;
    QDockWidget* m_outlinksDock = nullptr;
    LinkRelationsPanel* m_backlinksPanel = nullptr;
    LinkRelationsPanel* m_outlinksPanel = nullptr;
    MarkdownRelationsController* m_relationsController = nullptr;
    SelectionTranslationController* m_selectionTranslationController = nullptr;
    QTreeWidget* m_outlineTree = nullptr;
    NotebookPanel* m_notebookPanel = nullptr;
    NotebookWorkflow* m_notebookWorkflow = nullptr;
    SearchPanel* m_searchPanel = nullptr;
    ConversationPanel* m_conversationPanel = nullptr;
    QGridLayout* m_workspaceLayout = nullptr;
    QWidget* m_emptyWorkspacePage = nullptr;
    SettingsDialog* m_settingsPage = nullptr;
    QPointer<EditorSettingsDialog> m_editorSettingsDialog;
    RelationshipGraphPageController* m_relationshipGraphPage = nullptr;
    QString m_relationshipGraphSourcePath;
    Nebula::Skills::Runtime* m_skillRuntime = nullptr;
    Nebula::Extensions::Runtime* m_extensionRuntime = nullptr;
    Nebula::Mcp::Runtime* m_mcpRuntime = nullptr;
    McpToolBridge* m_mcpToolBridge = nullptr;
    AiExtensionsPage* m_aiExtensionsPage = nullptr;
    QHash<quint64, WebExtensionPage*> m_extensionPages;
    QDockWidget* m_documentSkillDock = nullptr;
    DocumentSkillPanel* m_documentSkillPanel = nullptr;
    quint64 m_documentSkillTabId = 0;
    QByteArray m_documentSkillSnapshotHash;
    QString m_documentSkillSelectionText;
    int m_documentSkillSelectionStart = -1;
    int m_documentSkillSelectionEnd = -1;
    QToolBar* m_mainToolBar = nullptr;
    QWidget* m_workspaceCommandBar = nullptr;
    QWidget* m_documentTabsLeftSpacer = nullptr;
    QVector<QToolButton*> m_viewModeButtons;
    QToolButton* m_moreOptionsButton = nullptr;
    QMenu* m_moreOptionsMenu = nullptr;
    QMenu* m_secondaryMoreOptionsMenu = nullptr;
    QLabel* m_toolbarDocumentLabel = nullptr;
    QMenu* m_viewMenu = nullptr;
    QMenu* m_viewModeMenu = nullptr;
    WindowChromeController* m_windowChrome = nullptr;
    NotebookRepository m_notebookRepository;
    DocumentSessionStore m_sessionStore;

    bool m_switchingDocument = false;
    TabNavigationHistory m_tabHistory;
    bool m_navigatingTabHistory = false;
    DocumentTabsController* m_documentTabsController = nullptr;
    QSet<quint64> m_secondaryOnlyTabIds;
    QVector<quint64> m_secondaryTabIds;
    QVector<quint64> m_secondaryVisibleTabIds;
    quint64 m_secondaryActiveTabId = 0;

    AppConfig m_aiConfig;
    LayoutMode m_layoutMode = LayoutMode::Split;
    LayoutMode m_secondaryLayoutMode = LayoutMode::Split;
    QVector<MarkdownOutline::Entry> m_outlineEntries;
    bool m_outlineNeedsRefresh = true;
    bool m_previewStale = true;
    bool m_secondaryPreviewStale = true;
    bool m_startupWebEngineFallback = false;
    bool m_startupWebEngineUpgradePending = false;
    bool m_startupPresentationComplete = false;
    bool m_largePreviewPlaceholderShown = false;
    bool m_largeOutlinePlaceholderShown = false;
    bool m_darkTheme = true;
    bool m_themeSwitching = false;
    bool m_deferredServicesInitialized = false;
    bool m_notebooksLoaded = false;
    bool m_updateRestartPending = false;
    bool m_switchingSecondaryDocument = false;
    bool m_rebuildingSecondaryTabs = false;
    bool m_primaryDevToolsVisible = false;
    bool m_secondaryDevToolsVisible = false;
    int m_secondaryTabAvailableWidth = 0;

    DocumentView m_activeView = DocumentView::Primary;
};
