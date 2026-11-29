#pragma once

#include <QHash>
#include <QMainWindow>
#include <QObject>
#include <QPair>
#include <QPixmap>
#include <QPointer>
#include <QStringList>
#include <QVector>

#include <functional>

#include <nebula/conversation/Conversation.h>
#include <nebula/markdown/MarkdownRenderer.h>
#include <nebula/settings/AppSettings.h>

class QAction;
class QActionGroup;
class QDockWidget;
class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;
class QEvent;
class QFrame;
class QGridLayout;
class QHBoxLayout;
class QLabel;
class QListWidget;
class MarkdownHighlighter;
class MarkdownRuntime;
class MarkdownTextEdit;
class QMenu;
class QMimeData;
class QPlainTextEdit;
class ConversationStore;
class QCloseEvent;
class QPoint;
class QPushButton;
class QResizeEvent;
class QShowEvent;
class QQuickWidget;
class QStackedWidget;
class QSplitter;
class QTabBar;
class QTextBrowser;
class QTextDocument;
class QTimer;
class QToolBar;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;
class QUrl;
class QWebEngineView;
class QWebEnginePage;
class QWebChannel;
class ProviderRuntime;
class SettingsDialog;
class ThemeBackgroundWidget;
class ThemeTransition;

class MarkdownPreviewBridge final : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

public slots:
    void copyCode(const QString& text);
    void toggleTask(int taskIndex)
    {
        emit taskToggleRequested(taskIndex);
    }
    void exportMermaidSvg(
        const QString& svg, const QString& suggestedName)
    {
        emit mermaidExportRequested(svg, suggestedName);
    }
    void requestMorePreviewContent()
    {
        emit morePreviewContentRequested();
    }

    void reportCurrentHeading(int headingIndex)
    {
        emit currentHeadingChanged(headingIndex);
    }

signals:
    void currentHeadingChanged(int headingIndex);
    void taskToggleRequested(int taskIndex);
    void mermaidExportRequested(
        const QString& svg, const QString& suggestedName);
    void morePreviewContentRequested();
};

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
    void createActions();
    void createMenus();
    void createToolBars();
    void createWorkspace();
    void createOutlineDock();
    void createOpenDocumentsDock();
    void createStatusBar();
    void setupDocumentTabs();
    void showDocumentTabContextMenu(const QPoint& position);
    void showOpenDocumentContextMenu(int row, const QPoint& position);
    void openPathLocation(const QString& path);
    enum class DocumentTabType {
        Markdown,
        AiConversation,
        Settings
    };
    int addDocumentTab(const QString& content,
                       const QString& filePath,
                       const QString& title = QString(),
                       bool activate = true,
                       DocumentTabType type = DocumentTabType::Markdown,
                       const QString& conversationId = QString(),
                       bool loading = false);
    void continueLargeDocumentLoad(quint64 loadSerial);
    void activateDocumentTab(int index);
    void closeDocumentTab(int index);
    void updateDocumentTabPresentation(int index);
    void refreshOpenDocumentsDock();
    void configureDocumentTab(int index);
    void connectDocumentDirtyTracking(QTextDocument* document);
    void refreshDocumentTabIcons();
    void storeActiveDocumentState();
    void applyHighlighterTheme();
    bool maybeSaveAll();
    QString nextUntitledTitle();
    QString sessionFilePath() const;
    bool sessionPersistenceEnabled() const;
    void saveSession();
    bool restoreSession();
    void clearDocumentTabs();
    void loadNotebooks();
    void saveNotebooks();
    void refreshNotebookTree();
    void selectNavigationPage(int index);
    void createNotebook();
    void addExistingNotebook();
    void createNotebookFolder();
    void createNotebookNote();
    void openNotebookItem(QTreeWidgetItem* item);
    void showNotebookContextMenu(const QPoint& position);
    void renameNotebookItem(QTreeWidgetItem* item);
    void deleteNotebookItem(QTreeWidgetItem* item);
    void updateDocumentPathsAfterRename(const QString& oldPath,
                                        const QString& newPath,
                                        bool directory);
    void detachDocumentsUnderPath(const QString& path, bool directory);
    void openDroppedMarkdownFiles(const QMimeData* mimeData);
    void loadAiConversations();
    void saveAiConversations();
    void refreshAiHistoryList();
    void deleteAiConversation(int index);
    int ensureAiConversationTab(
        bool activate,
        const QString& conversationId = QString());
    int ensureSettingsTab(bool activate);
    void createAiConversation();
    void selectAiConversation(int row);
    void showAiConversationInTab(const QString& conversationId);
    void refreshAiTranscript(bool follow);
    QString buildAiTranscript(const Conversation& conversation) const;
    void sendAiMessage();
    void setAiBusy(bool busy);
    void refreshAiSendButtonIcon();
    void finishAiRequest(const QString& status);
    bool ensureAiRequestConfig();
    Conversation* currentAiConversation();
    QString notebookMetadataPath() const;
    QString selectedNotebookDirectory() const;
    void applyTheme();
    void updateWindowTitle();
    void updateWindowChromeIcons();
    void toggleMaximized();
#ifdef Q_OS_WIN
    void applyNativeWindowAppearance();
#endif
    void updateDocumentStatus();
    void updateCursorStatus();
    void bindActionIcon(QAction* action,
                        const QString& iconName,
                        int size = 16);
    void refreshActionIcons();
    void schedulePreview();
    void renderPreview();
    void renderWebPreviewHtml(const QString& html,
                              const QUrl& baseUrl,
                              bool forceFastMode = false,
                              int* nextHeadingIndex = nullptr);
    bool isPreviewVisible() const;
    void showLargeDocumentPreviewHint();
    void showLoadingDocumentPreviewHint(int percentage);
    void exportHtml();
    void exportPdf();
    void renderExportPage(
        const QString& document,
        const QUrl& baseUrl,
        std::function<void(QWebEnginePage*)> onReady);
    QString exportFilePath(const QString& suffix) const;
    void toggleTaskAtIndex(int taskIndex);
    void exportMermaidSvg(
        const QString& svg, const QString& suggestedName);
    void refreshThemeChoices();
    void selectTheme(const QString& themeId);
    enum class LayoutMode { Edit, Preview, Split };
    void applyLayoutMode(LayoutMode mode);
    void applyRenderBackend(MarkdownRenderer::Backend backend);
    void toggleWebEngineDevTools();
    MarkdownRenderer::RenderOptions renderOptions() const;
    QString buildWebPreviewDocument(const QString& html) const;
    QString buildFastWebPreviewDocument(const QString& html) const;
    QString buildQmlPreviewFragment(const QString& html) const;
    QString injectHeadingAnchors(
        const QString& html, int* nextHeadingIndex = nullptr) const;
    QString buildPreviewDocument(const QString& html) const;
    void scheduleFastPreviewAppend();
    void appendNextFastPreviewChunk();
    bool updateFastPreviewSections(
        const QStringList& sections, const QUrl& baseUrl);
    void startFastPreviewFromSource(
        const QString& markdown, bool autoAppend);
    void updateHeadingOutline();
    void jumpToHeading(QTreeWidgetItem* item);
    void jumpPreviewToHeading(int headingIndex, const QString& title);
    void scrollWebPreviewToHeading(int headingIndex);
    void syncPreviewScrollFromEditor();

    void newDocument();
    bool saveDocument();
    bool saveDocumentAs();
    bool writeDocument(const QString& filePath);
    bool maybeSave();

    void wrapSelection(const QString& before,
                       const QString& after,
                       const QString& placeholder);
    void applyLinePrefix(const QString& prefix, bool toggle = true);
    void applyNumberedList();
    void insertCodeBlock();
    void insertLink();
    void insertImage();
    void insertTable();
    void insertHorizontalRule();
    void focusEditorAtEnd();

    MarkdownRuntime* m_runtime = nullptr;
    ProviderRuntime* m_aiClient = nullptr;
    ConversationStore* m_aiStore = nullptr;
    MarkdownTextEdit* m_editor = nullptr;
    MarkdownHighlighter* m_highlighter = nullptr;
    ThemeBackgroundWidget* m_background = nullptr;
    QFrame* m_editorPane = nullptr;
    QFrame* m_previewPane = nullptr;
    QSplitter* m_splitter = nullptr;
    QTextBrowser* m_preview = nullptr;
    QWebEngineView* m_webPreview = nullptr;
    QWebEngineView* m_webDevTools = nullptr;
    QWebChannel* m_webChannel = nullptr;
    MarkdownPreviewBridge* m_previewBridge = nullptr;
    QQuickWidget* m_qmlPreview = nullptr;
    QStackedWidget* m_previewStack = nullptr;
    QWidget* m_previewNoticePage = nullptr;
    QLabel* m_previewNoticeLabel = nullptr;
    QSplitter* m_previewSplitter = nullptr;
    QMenu* m_themeMenu = nullptr;
    QToolButton* m_themeMenuButton = nullptr;
    QMenu* m_renderModeMenu = nullptr;
    QToolButton* m_renderModeMenuButton = nullptr;
    QActionGroup* m_themeGroup = nullptr;
    ThemeTransition* m_themeTransition = nullptr;
    QToolBar* m_formatToolBar = nullptr;
    QHBoxLayout* m_editorHeaderLayout = nullptr;
    QPixmap m_themeSnapshot;
    QTimer* m_renderTimer = nullptr;
    QTimer* m_outlineTimer = nullptr;
    QTimer* m_scrollSyncTimer = nullptr;
    QTimer* m_aiTranscriptTimer = nullptr;

    QAction* m_newAction = nullptr;
    QAction* m_openAction = nullptr;
    QAction* m_saveAction = nullptr;
    QAction* m_saveAsAction = nullptr;
    QAction* m_exportHtmlAction = nullptr;
    QAction* m_exportPdfAction = nullptr;
    QAction* m_closeTabAction = nullptr;
    QAction* m_newNotebookAction = nullptr;
    QAction* m_addNotebookAction = nullptr;
    QAction* m_newNotebookFolderAction = nullptr;
    QAction* m_newNotebookNoteAction = nullptr;
    QAction* m_refreshNotebooksAction = nullptr;
    QAction* m_settingsAction = nullptr;
    QAction* m_devToolsAction = nullptr;
    QAction* m_editModeAction = nullptr;
    QAction* m_previewModeAction = nullptr;
    QAction* m_splitModeAction = nullptr;
    QActionGroup* m_layoutModeGroup = nullptr;
    QActionGroup* m_renderModeGroup = nullptr;
    QAction* m_renderQtAction = nullptr;
    QAction* m_renderMd4cAction = nullptr;
    QAction* m_renderWebEngineAction = nullptr;
    QAction* m_renderQmlAction = nullptr;
    QAction* m_navigationBarAction = nullptr;
    QAction* m_outlineAction = nullptr;
    QAction* m_openDocumentsAction = nullptr;
    QAction* m_toolBarAction = nullptr;
    QAction* m_wrapAction = nullptr;
    QAction* m_boldAction = nullptr;
    QAction* m_italicAction = nullptr;
    QAction* m_strikeAction = nullptr;
    QAction* m_inlineCodeAction = nullptr;
    QAction* m_linkAction = nullptr;
    QAction* m_imageAction = nullptr;
    QAction* m_codeBlockAction = nullptr;
    QHash<QAction*, QPair<QString, int>> m_actionIcons;

    QLabel* m_cursorLabel = nullptr;
    QLabel* m_documentLabel = nullptr;
    QLabel* m_rendererLabel = nullptr;
    QDockWidget* m_outlineDock = nullptr;
    QDockWidget* m_notebookDock = nullptr;
    QDockWidget* m_aiDock = nullptr;
    QActionGroup* m_navigationActionGroup = nullptr;
    QAction* m_notebooksNavAction = nullptr;
    QAction* m_outlineNavAction = nullptr;
    QAction* m_aiNavAction = nullptr;
    QToolBar* m_navigationActivityBar = nullptr;
    QTreeWidget* m_outlineTree = nullptr;
    QTreeWidget* m_notebookTree = nullptr;
    QPushButton* m_aiNewConversationButton = nullptr;
    QListWidget* m_aiHistoryList = nullptr;
    QDockWidget* m_openDocumentsDock = nullptr;
    QGridLayout* m_workspaceLayout = nullptr;
    SettingsDialog* m_settingsPage = nullptr;
    QListWidget* m_openDocumentsList = nullptr;
    QToolBar* m_mainToolBar = nullptr;
    QTabBar* m_documentTabs = nullptr;
    QToolButton* m_editModeButton = nullptr;
    QToolButton* m_previewModeButton = nullptr;
    QToolButton* m_splitModeButton = nullptr;
    QToolButton* m_minimizeButton = nullptr;
    QToolButton* m_maximizeButton = nullptr;
    QToolButton* m_closeButton = nullptr;
    QToolButton* m_notebookButton = nullptr;
    QToolButton* m_fileMenuButton = nullptr;
    QToolButton* m_viewMenuButton = nullptr;
    QMenu* m_fileMenu = nullptr;
    QMenu* m_notebookMenu = nullptr;
    QMenu* m_viewMenu = nullptr;
    QWidget* m_windowBorderOverlay = nullptr;
    QFrame* m_aiComposerPanel = nullptr;
    QPlainTextEdit* m_aiInput = nullptr;
    QToolButton* m_aiSendButton = nullptr;
    struct NotebookInfo {
        QString id;
        QString name;
        QString rootPath;
    };
    QVector<NotebookInfo> m_notebooks;

    struct DocumentTab {
        QTextDocument* document = nullptr;
        MarkdownHighlighter* highlighter = nullptr;
        DocumentTabType type = DocumentTabType::Markdown;
        QString conversationId;
        QString filePath;
        QString savedContent;
        QString title;
        QPointer<QToolButton> closeButton;
        int cursorPosition = 0;
        int scrollValue = 0;
        bool dirty = false;
        bool loading = false;
        quint64 loadSerial = 0;
        QString loadContent;
        int loadOffset = 0;
    };
    QVector<DocumentTab*> m_documents;
    int m_currentDocumentIndex = -1;
    int m_untitledSequence = 1;
    bool m_switchingDocument = false;
    bool m_refreshingOpenDocuments = false;
    bool m_refreshingAiHistory = false;

    QString m_currentFile;
    QString m_savedContent;
    AppConfig m_aiConfig;
    QVector<Conversation> m_aiConversations;
    int m_aiConversationIndex = -1;
    int m_aiAssistantMessageIndex = -1;
    bool m_aiBusy = false;
    MarkdownRenderer::Backend m_backend =
        MarkdownRenderer::Backend::WebEngine;
    LayoutMode m_layoutMode = LayoutMode::Split;
    struct OutlineEntry {
        int line = 0;
        int level = 1;
        int index = 0;
        QString text;

        bool operator==(const OutlineEntry& other) const
        {
            return line == other.line
                && level == other.level
                && index == other.index
                && text == other.text;
        }
    };
    QVector<OutlineEntry> m_outlineEntries;
    bool m_outlineNeedsRefresh = true;
    QString m_qmlPreviewHtml;
    int m_qmlJumpSerial = 0;
    int m_qmlScrollSerial = 0;
    int m_pendingWebHeading = -1;
    bool m_previewStale = true;
    bool m_largePreviewPlaceholderShown = false;
    bool m_largeOutlinePlaceholderShown = false;
    bool m_webPreviewReady = false;
    bool m_webPreviewShellDirty = true;
    bool m_webPreviewFastMode = false;
    QString m_pendingWebPreviewHtml;
    QStringList m_pendingFastPreviewChunks;
    QStringList m_fastPreviewSources;
    quint64 m_fastPreviewSerial = 0;
    int m_nextFastHeadingIndex = 0;
    int m_fastPreviewRenderedCount = 0;
    bool m_fastPreviewComplete = false;
    bool m_fastPreviewAppendScheduled = false;
    bool m_fastPreviewAutoAppend = false;
    int m_fastPreviewAppendBatchRemaining = 0;
    quint64 m_nextLoadSerial = 1;
    bool m_darkTheme = true;
    bool m_themeSwitching = false;
    bool m_dirty = false;
};
