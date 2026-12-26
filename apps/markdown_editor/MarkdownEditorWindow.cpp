#include "MarkdownEditorWindow.h"

#include "MarkdownHighlighter.h"
#include "StructuredDataHighlighter.h"
#include "HtmlHighlighter.h"
#include "MarkdownTextEdit.h"
#include "HeadingTreeWidget.h"
#include "ThemeBackgroundWidget.h"
#include "app/StartupTrace.h"
#include "ai/ConversationController.h"
#include "ai/ConversationPanel.h"
#include "ai/AiExtensionsPage.h"
#include "ai/DocumentSkillPanel.h"
#include "ai/McpToolBridge.h"
#include "ai/SharedAiConfig.h"
#include "editor/MarkdownEditorCommands.h"
#include "editor/LiveEditorController.h"
#include "document/DocumentTabsController.h"
#include "document/DocumentLimits.h"
#include "document/DocumentDropTarget.h"
#include "document/DocumentTypes.h"
#include "document/StructuredSourceFormatter.h"
#include "export/MarkdownExportService.h"
#include "extensions/WebExtensionPage.h"
#include "graph/RelationshipGraphPageController.h"
#include "notebooks/NotebookPanel.h"
#include "notebooks/NotebookWorkflow.h"
#include "notebooks/NewNoteDialog.h"
#include "preview/MarkdownPreviewWidgets.h"
#include "preview/OutlineParser.h"
#include "preview/PreviewCoordinator.h"
#include "preview/PreviewDocumentBuilder.h"
#include "preview/PreviewThemeStyle.h"
#include "search/SearchPanel.h"
#include "ui/DockChrome.h"
#include "ui/DockVisibilityAnimator.h"
#include "ui/EditorThemeStyle.h"
#include "ui/ContentZoom.h"
#include "ui/EditorViewActions.h"
#include "ui/WindowChrome.h"
#include "ui/WindowChromeController.h"
#include "ui/FormattingToolBar.h"
#include "translation/SelectionTranslationController.h"
#include "update/UpdateService.h"
#include "update/VersionManagerDialog.h"
#include "settings/EditorSettingsDialog.h"

#include <nebula/icons/IconCatalog.h>
#include <nebula/extensions/ExtensionRuntime.h>
#include <nebula/mcp/McpRuntime.h>
#include <nebula/markdown/MarkdownRuntime.h>
#include <nebula/relationship_graph/RelationshipGraph.h>
#include <nebula/docx_export/DocxExporter.h>
#include <nebula/skills/SkillRuntime.h>
#include <nebula/settings/widget/SettingsDialog.h>
#include <nebula/theme/widget/DesignThemeManager.h>
#include <nebula/theme/widget/Theme.h>

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QColor>
#include <QCloseEvent>
#include <QClipboard>
#include <QCryptographicHash>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QCursor>
#include <QDesktopServices>
#include <QDir>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QImage>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QPlainTextEdit>
#include <QPlainTextDocumentLayout>
#include <QPixmap>
#include <QProgressBar>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QSaveFile>
#include <QScrollBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSplitter>
#include <QSplitterHandle>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabBar>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextStream>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTreeWidgetItemIterator>
#include <QWidgetAction>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>
#include <QResizeEvent>
#include <QSet>
#include <QShowEvent>
#include <QWindow>

#include <algorithm>
#include <functional>

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QStringConverter>
#endif

namespace {
constexpr int kMediumDocumentCharacters =
    DocumentLimits::MediumDocumentCharacters;
constexpr int kAutomaticPreviewCharacterLimit =
    DocumentLimits::AutomaticPreviewCharacters;
constexpr int kChunkedLoadCharacterLimit =
    DocumentLimits::ChunkedLoadCharacters;
constexpr int kSyntaxHighlightCharacterLimit =
    DocumentLimits::SyntaxHighlightCharacters;
constexpr int kInitialLoadChunkCharacters =
    DocumentLimits::InitialLoadChunkCharacters;
constexpr int kDefaultEditorPaneWidth = 560;
constexpr int kDefaultPreviewPaneWidth = 720;
constexpr int kSecondaryTabHorizontalInset = 6;
QString loadTextResource(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    return QString::fromUtf8(file.readAll());
}

constexpr auto kInitialReadmeShownKey =
    "markdownEditor.initialReadmeShown";

QString editorReadmeDocument()
{
    return loadTextResource(
        QStringLiteral(":/markdown-editor/README.md"));
}

QString fileDisplayName(const QString& filePath)
{
    return filePath.isEmpty()
        ? QStringLiteral("未命名.md")
        : QFileInfo(filePath).fileName();
}

QString formatDocumentSize(qint64 byteCount)
{
    constexpr qint64 kKiB = 1024;
    constexpr qint64 kMiB = kKiB * 1024;
    constexpr qint64 kGiB = kMiB * 1024;
    byteCount = qMax<qint64>(0, byteCount);
    if (byteCount < kKiB) {
        return QStringLiteral("%1 B").arg(byteCount);
    }

    qint64 divisor = kKiB;
    const char* unit = "KB";
    if (byteCount >= kGiB) {
        divisor = kGiB;
        unit = "GB";
    } else if (byteCount >= kMiB) {
        divisor = kMiB;
        unit = "MB";
    }
    const qreal value = static_cast<qreal>(byteCount) / divisor;
    const int precision = value >= 100.0 ? 0 : 1;
    return QStringLiteral("%1 %2")
        .arg(QString::number(value, 'f', precision),
             QString::fromLatin1(unit));
}

QColor themeColor(const QString& token, const char* fallback)
{
    return DesignThemeManager::instance()->color(
        token, QColor(QString::fromLatin1(fallback)));
}

QColor themeColor(const QString& token, const QColor& fallback)
{
    return DesignThemeManager::instance()->color(token, fallback);
}

bool isDarkTheme()
{
    return themeColor(
        QStringLiteral("appBackground"),
        "#0F1217").lightnessF() < 0.5;
}

QIcon themedIcon(const QString& name, int size)
{
    return Nebula::Icons::icon(
        name, size, themeColor(
            QStringLiteral("appTextMuted"),
            "#9AA7B8"));
}

QIcon markdownEditorApplicationIcon()
{
    return DesignThemeManager::instance()->applicationIcon();
}

struct SecondaryOverflowButtons {
    QToolButton* select = nullptr;
    QToolButton* close = nullptr;
};

SecondaryOverflowButtons addSecondaryOverflowTabAction(
    QMenu& menu,
    const QIcon& icon,
    const QString& title,
    const QIcon& closeIcon,
    bool current)
{
    auto* action = new QWidgetAction(&menu);
    action->setObjectName(QStringLiteral("TabOverflowItemAction"));
    action->setText(title);
    action->setIcon(icon);
    action->setCheckable(true);
    action->setChecked(current);

    auto* row = new QWidget(&menu);
    row->setObjectName(QStringLiteral("TabOverflowMenuItem"));
    row->setFixedWidth(330);
    row->setFixedHeight(32);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(2, 1, 2, 1);
    layout->setSpacing(2);

    auto* selectButton = new QToolButton(row);
    selectButton->setObjectName(
        QStringLiteral("TabOverflowSelectButton"));
    selectButton->setAutoRaise(true);
    selectButton->setCheckable(true);
    selectButton->setChecked(current);
    selectButton->setIcon(icon);
    selectButton->setIconSize(QSize(16, 16));
    selectButton->setText(title);
    selectButton->setToolTip(title);
    selectButton->setAccessibleName(title);
    selectButton->setToolButtonStyle(
        Qt::ToolButtonTextBesideIcon);
    selectButton->setSizePolicy(
        QSizePolicy::Expanding, QSizePolicy::Fixed);
    selectButton->setFixedHeight(28);

    auto* closeButton = new QToolButton(row);
    closeButton->setObjectName(
        QStringLiteral("TabOverflowCloseButton"));
    closeButton->setAutoRaise(true);
    closeButton->setIcon(closeIcon);
    closeButton->setIconSize(QSize(12, 12));
    closeButton->setFixedSize(28, 28);
    closeButton->setToolTip(QCoreApplication::translate(
        "MarkdownEditorWindow", "关闭标签页"));
    QString accessibleTitle = title;
    if (accessibleTitle.endsWith(QStringLiteral(" *"))) {
        accessibleTitle.chop(2);
    }
    closeButton->setAccessibleName(QCoreApplication::translate(
        "MarkdownEditorWindow", "关闭 %1").arg(accessibleTitle));

    layout->addWidget(selectButton, 1);
    layout->addWidget(closeButton);
    action->setDefaultWidget(row);
    menu.addAction(action);
    return {selectButton, closeButton};
}

QWidgetAction* addSecondaryDangerAction(
    QMenu& menu,
    const QString& text,
    const QString& objectName,
    const QIcon& icon)
{
    auto* action = new QWidgetAction(&menu);
    action->setObjectName(objectName);
    action->setText(text);
    action->setIcon(icon);
    auto* button = new QToolButton(&menu);
    button->setObjectName(QStringLiteral("TabDangerMenuItem"));
    button->setAutoRaise(true);
    button->setText(text);
    button->setIcon(icon);
    button->setIconSize(QSize(16, 16));
    button->setToolButtonStyle(
        Qt::ToolButtonTextBesideIcon);
    button->setMinimumHeight(30);
    button->setSizePolicy(
        QSizePolicy::Expanding, QSizePolicy::Fixed);
    action->setDefaultWidget(button);
    menu.addAction(action);
    QObject::connect(
        button, &QToolButton::clicked,
        &menu, [&menu, action] {
            menu.close();
            action->trigger();
        });
    return action;
}

}

MarkdownEditorWindow::MarkdownEditorWindow(QWidget* parent)
    : QMainWindow(parent)
    , m_runtime(new MarkdownRuntime(QCoreApplication::applicationDirPath(), this))
    , m_renderTimer(new QTimer(this))
    , m_secondaryRenderTimer(new QTimer(this))
    , m_outlineTimer(new QTimer(this))
    , m_scrollSyncTimer(new QTimer(this))
    , m_aiTranscriptTimer(new QTimer(this))
{
    StartupTrace::mark(QStringLiteral("window.ctor.begin"));
    m_aiConfig = SharedAiConfig::load();
    m_exportService =
        new MarkdownExportService(m_runtime, this, this);
    connect(m_exportService, &MarkdownExportService::completed,
            this, [this](const QString& path) {
                showStatusMessage(
                    tr("导出完成：%1").arg(path), 3500);
            });
    connect(m_exportService, &MarkdownExportService::failed,
            this, [this](const QString& path,
                         const QString& message) {
                QMessageBox::warning(
                    this, tr("导出失败"),
                    path.isEmpty()
                        ? message
                        : tr("%1\n\n%2").arg(path, message));
            });
    m_docxExporter = new Nebula::DocxExport::Exporter(this);
    m_docxProgressDialog = new QProgressDialog(this);
    m_docxProgressDialog->setWindowTitle(tr("导出 Word"));
    m_docxProgressDialog->setLabelText(tr("正在生成 Word 文档..."));
    m_docxProgressDialog->setCancelButtonText(tr("取消"));
    m_docxProgressDialog->setRange(0, 0);
    m_docxProgressDialog->setMinimumDuration(0);
    m_docxProgressDialog->setAutoClose(false);
    m_docxProgressDialog->setAutoReset(false);
    m_docxProgressDialog->setWindowModality(Qt::WindowModal);
    // QProgressDialog starts its auto-show timer when it is constructed.
    // Disarm it here; the export workflow shows the dialog explicitly once
    // Word export (or diagram preparation) actually begins.
    m_docxProgressDialog->reset();
    connect(
        m_docxProgressDialog,
        &QProgressDialog::canceled,
        this,
        [this] {
            if (m_docxExporter->isRunning()) {
                m_docxExporter->cancel();
                return;
            }
            if (m_docxPreparing) {
                m_docxPreparing = false;
                m_docxProgressDialog->hide();
                updateDocumentStatus();
                showStatusMessage(
                    tr("已取消 Word 导出准备。"), 4000);
            }
        });
    connect(
        m_docxExporter,
        &Nebula::DocxExport::Exporter::started,
        this,
        [this](const QString& path) {
            m_docxPreparing = false;
            if (m_exportWordAction) {
                m_exportWordAction->setEnabled(false);
            }
            showStatusMessage(
                tr("正在生成 Word 文档：%1").arg(path));
            m_docxProgressDialog->setLabelText(
                tr("正在生成 Word 文档...\n\n%1").arg(path));
            m_docxProgressDialog->show();
        });
    connect(
        m_docxExporter,
        &Nebula::DocxExport::Exporter::completed,
        this,
        [this](const QString& path, const QStringList& warnings) {
            m_docxPreparing = false;
            m_docxProgressDialog->hide();
            showStatusMessage(
                tr("Word 导出完成：%1").arg(path), 5000);
            updateDocumentStatus();
            if (!warnings.isEmpty()) {
                QMessageBox messageBox(
                    QMessageBox::Information,
                    tr("Word 导出完成"),
                    tr("文件已生成，但部分内容按要求保留了原始文本。"),
                    QMessageBox::Ok,
                    this);
                messageBox.setInformativeText(
                    QStringLiteral("\n\n") + path);
                messageBox.setDetailedText(warnings.join(QLatin1Char('\n')));
                messageBox.exec();
            }
        });
    connect(
        m_docxExporter,
        &Nebula::DocxExport::Exporter::canceled,
        this,
        [this](const QString& path) {
            m_docxPreparing = false;
            m_docxProgressDialog->hide();
            updateDocumentStatus();
            showStatusMessage(
                tr("已取消 Word 导出：%1").arg(path), 4000);
        });
    connect(
        m_docxExporter,
        &Nebula::DocxExport::Exporter::failed,
        this,
        [this](const QString& path, const QString& message) {
            m_docxPreparing = false;
            m_docxProgressDialog->hide();
            updateDocumentStatus();
            QMessageBox::warning(
                this,
                tr("Word 导出失败"),
                path.isEmpty()
                    ? message
                    : tr("%1\n\n%2").arg(path, message));
        });
    m_conversationController = new ConversationController(
        QCoreApplication::applicationDirPath(),
        SharedAiConfig::conversationPath(), this);
    m_conversationController->setConfig(m_aiConfig);
    m_conversationPanel = new ConversationPanel(
        m_conversationController, this);
    connect(m_conversationPanel,
            &ConversationPanel::newConversationRequested,
            this, &MarkdownEditorWindow::createAiConversation);
    connect(m_conversationPanel,
            &ConversationPanel::conversationSelected,
            this, &MarkdownEditorWindow::showAiConversationInTab);
    connect(m_conversationPanel,
            &ConversationPanel::deleteConversationRequested,
            this, &MarkdownEditorWindow::deleteAiConversation);
    connect(m_conversationPanel,
            &ConversationPanel::sendRequested,
            this, &MarkdownEditorWindow::sendAiMessage);
    m_documentWorkspace = new DocumentWorkspace(this);
    const QString skillDataDirectory =
        QStandardPaths::writableLocation(
            QStandardPaths::AppDataLocation)
        + QStringLiteral("/skills");
    m_skillRuntime = new Nebula::Skills::Runtime(
        QStringLiteral(":/markdown-editor/resources/skills"),
        skillDataDirectory,
        skillDataDirectory + QStringLiteral("/enabled.json"),
        this);
    const QString extensionRoot =
        QStandardPaths::writableLocation(
            QStandardPaths::AppDataLocation)
        + QStringLiteral("/extensions/web");
    m_extensionRuntime =
        new Nebula::Extensions::Runtime(
            QStringLiteral(
                ":/markdown-editor/resources/extensions"),
            extensionRoot,
            extensionRoot + QStringLiteral("/data"),
            extensionRoot + QStringLiteral("/extensions.json"),
            this);
    m_extensionRuntime->addBuiltInDirectory(
        QDir(QCoreApplication::applicationDirPath()).filePath(
            QStringLiteral("extensions/official")));
    m_extensionRuntime->refresh();
    const auto refreshPluginFileTypes = [this] {
        QStringList suffixes;
        for (const Nebula::Extensions::Extension& extension :
             m_extensionRuntime->extensions()) {
            if (!extension.enabled) {
                continue;
            }
            for (const Nebula::Extensions::ExtensionFileType& fileType :
                 extension.fileTypes) {
                if (!suffixes.contains(fileType.extension)) {
                    suffixes.append(fileType.extension);
                }
            }
        }
        DocumentTypes::registerPluginFileTypes(suffixes);
    };
    refreshPluginFileTypes();
    connect(
        m_extensionRuntime,
        &Nebula::Extensions::Runtime::extensionsChanged,
        this, refreshPluginFileTypes);
    const QString mcpConfigurationFile =
        QStandardPaths::writableLocation(
            QStandardPaths::AppDataLocation)
        + QStringLiteral("/extensions/mcp.json");
    m_mcpRuntime =
        new Nebula::Mcp::Runtime(mcpConfigurationFile, this);
    m_mcpToolBridge = new McpToolBridge(
        m_mcpRuntime, this, m_skillRuntime);
    StartupTrace::mark(QStringLiteral("window.primary_services"));
    setObjectName(QStringLiteral("MarkdownEditorWindow"));
    m_dockAnimator = new DockVisibilityAnimator(this);
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint
                   | Qt::WindowMinMaxButtonsHint);
    const QIcon applicationIcon = markdownEditorApplicationIcon();
    setWindowIcon(applicationIcon);
    qApp->setWindowIcon(applicationIcon);
    setMinimumSize(900, 600);
    setAcceptDrops(true);
    setMouseTracking(true);
    qApp->installEventFilter(this);

    connect(DesignThemeManager::instance(),
            &DesignThemeManager::themeChanged,
            this,
            [this](const QString&) {
                m_darkTheme = isDarkTheme();
                refreshThemeChoices();
                applyTheme();
                showStatusMessage(
                    tr("已切换主题：%1")
                        .arg(DesignThemeManager::instance()->currentThemeName()),
                    2500);
            });

    createWorkspace();
    StartupTrace::mark(QStringLiteral("window.workspace_created"));
    m_editorCommands =
        new MarkdownEditorCommands(m_editor, this, this);
    connect(m_editorCommands, &MarkdownEditorCommands::imageInserted,
            this, [this](const QString& alt) {
                renderPreview();
                showStatusMessage(
                    tr("已插入图片：%1").arg(alt), 2500);
            });
    m_formatToolBar = new FormattingToolBar(
        m_editorCommands,
        [this] { return m_documentWorkspace->currentFilePath(); },
        m_editorPane,
        [this](
            FormattingCommand command,
            const QVariant& argument) {
            return handleLiveFormattingCommand(
                command, argument);
        });
    connect(
        m_formatToolBar, &FormattingToolBar::aiDocumentRequested,
        this, &MarkdownEditorWindow::applySkillToCurrentDocument);
    m_viewActions = new EditorViewActions(this);
    setupUpdateService();
    connect(m_viewActions, &EditorViewActions::layoutModeRequested,
            this, [this](int mode) {
                applyLayoutMode(static_cast<LayoutMode>(mode));
            });
    connect(m_viewActions, &EditorViewActions::renderBackendRequested,
            this, [this](int backend) {
                applyRenderBackend(
                    static_cast<MarkdownRenderer::Backend>(backend));
            });
    connect(m_viewActions, &EditorViewActions::navigationDockToggled,
            this, &MarkdownEditorWindow::setLeftNavigationVisible);
    connect(m_viewActions, &EditorViewActions::rightDockToggled,
            this, &MarkdownEditorWindow::setRightDocksVisible);
    connect(m_viewActions, &EditorViewActions::outlineToggled,
            this, &MarkdownEditorWindow::setLeftNavigationVisible);
    connect(m_viewActions, &EditorViewActions::openDocumentsToggled,
            this, [this](bool visible) {
                if (m_documentTabsController) {
                    showRightDock(
                        m_documentTabsController->openDocumentsDock(),
                        visible);
                }
            });
    connect(m_viewActions, &EditorViewActions::wrapToggled,
            this, [this](bool enabled) {
                m_editor->setLineWrapMode(
                    enabled ? QPlainTextEdit::WidgetWidth
                            : QPlainTextEdit::NoWrap);
            });
    connect(m_viewActions, &EditorViewActions::settingsRequested,
            this, &MarkdownEditorWindow::showEditorSettings);
    connect(m_viewActions,
            &EditorViewActions::relationshipGraphRequested,
            this, [this] { ensureRelationshipGraphTab(true); });
    connect(m_viewActions,
            &EditorViewActions::aiExtensionsRequested,
            this, [this] { ensureAiExtensionsTab(true); });
    connect(m_viewActions, &EditorViewActions::navigationPageRequested,
            this, &MarkdownEditorWindow::selectNavigationPage);
    connect(
        m_viewActions, &EditorViewActions::outlineNavigationToggled,
        this, [this](bool visible) {
            if (!m_outlineDock) {
                return;
            }
            showRightDock(m_outlineDock, visible);
            if (visible) {
                updateHeadingOutline();
            }
        });
#ifdef NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW
    const MarkdownRenderer::Backend startupBackend =
        MarkdownRenderer::Backend::Md4c;
#else
    const MarkdownRenderer::Backend startupBackend =
        MarkdownRenderer::backendFromId(
            m_aiConfig.markdownRenderer);
#endif
    m_startupWebEngineFallback =
        startupBackend
        == MarkdownRenderer::Backend::WebEngine;
    m_previewCoordinator->setBackend(startupBackend);
    MarkdownRenderer::setActiveBackend(startupBackend);
    m_viewActions->setRenderBackend(
        static_cast<int>(startupBackend));
    createActions();
    m_selectionTranslationController =
        new SelectionTranslationController(
            m_editor,
            this,
            [this] {
                const AppConfig config =
                    SharedAiConfig::load();
                return Nebula::Translation::
                    SelectionTranslationConfig{
                        config.endpoint,
                        config.apiKey,
                        config.model
                    };
            },
            this);
    m_selectionTranslationController->setEnabled(
        m_selectionTranslationAction->isChecked());
    m_secondarySelectionTranslationController =
        new SelectionTranslationController(
            m_secondaryEditor,
            this,
            [this] {
                const AppConfig config =
                    SharedAiConfig::load();
                return Nebula::Translation::
                    SelectionTranslationConfig{
                        config.endpoint,
                        config.apiKey,
                        config.model
                    };
            },
            this);
    m_secondarySelectionTranslationController->setEnabled(
        m_selectionTranslationAction->isChecked());
    connect(
        m_previewCoordinator,
        &PreviewCoordinator::textSelectionChanged,
        this, [this](
                  const QString& text,
                  const QPoint& globalPosition) {
            if (!m_selectionTranslationController) {
                return;
            }
            if (text.isEmpty()) {
                m_selectionTranslationController->dismiss();
                return;
            }
            m_selectionTranslationController->showPopupForText(
                text, globalPosition, false);
        });
    connect(
        m_secondaryPreviewCoordinator,
        &PreviewCoordinator::textSelectionChanged,
        this, [this](
                  const QString& text,
                  const QPoint& globalPosition) {
            if (!m_secondarySelectionTranslationController) {
                return;
            }
            if (text.isEmpty()) {
                m_secondarySelectionTranslationController
                    ->dismiss();
                return;
            }
            m_secondarySelectionTranslationController
                ->showPopupForText(
                    text, globalPosition, false);
        });
    connect(
        m_selectionTranslationAction, &QAction::toggled,
        this, [this](bool enabled) {
            QSettings settings(
                QStringLiteral("Nebula"),
                QStringLiteral("Nebula Markdown Editor"));
            settings.setValue(
                QStringLiteral(
                    "translation/selectionPopupEnabled"),
                enabled);
            settings.sync();
            if (m_selectionTranslationController) {
                m_selectionTranslationController->setEnabled(
                    enabled);
            }
            if (m_secondarySelectionTranslationController) {
                m_secondarySelectionTranslationController
                    ->setEnabled(enabled);
            }
            showStatusMessage(
                enabled
                    ? tr("选中文本翻译浮窗已启用")
                    : tr("选中文本翻译浮窗已关闭"),
                2200);
        });
    createMenus();
    createToolBars();
    createOutlineDock();
    createSearchDock();
    createStatusBar();
    setupDocumentTabs();
    createDocumentSkillDock();
    createRelationDocks();
    StartupTrace::mark(QStringLiteral("window.shell_created"));

    m_renderTimer->setSingleShot(true);
    m_renderTimer->setInterval(120);
    connect(m_renderTimer, &QTimer::timeout,
            this, &MarkdownEditorWindow::renderPreview);
    m_secondaryRenderTimer->setSingleShot(true);
    m_secondaryRenderTimer->setInterval(120);
    connect(
        m_secondaryRenderTimer, &QTimer::timeout,
        this, &MarkdownEditorWindow::renderSecondaryPreview);
    m_outlineTimer->setSingleShot(true);
    m_outlineTimer->setInterval(600);
    connect(m_outlineTimer, &QTimer::timeout,
            this, &MarkdownEditorWindow::updateHeadingOutline);
    m_scrollSyncTimer->setSingleShot(true);
    m_scrollSyncTimer->setInterval(16);
    connect(m_scrollSyncTimer, &QTimer::timeout,
            this, &MarkdownEditorWindow::syncPreviewScrollFromEditor);
    m_aiTranscriptTimer->setSingleShot(true);
    m_aiTranscriptTimer->setInterval(33);
    connect(m_aiTranscriptTimer, &QTimer::timeout, this, [this] {
        refreshAiTranscript(true);
    });
    connect(m_conversationController,
            &ConversationController::contentChanged, this, [this] {
                if (!m_aiTranscriptTimer->isActive()) {
                    m_aiTranscriptTimer->start();
                }
            });
    connect(m_conversationController,
            &ConversationController::requestFinished,
            this, [this](const QString& status) {
                m_mcpToolBridge->cancel();
                m_aiTranscriptTimer->stop();
                refreshAiTranscript(true);
                showStatusMessage(
                    tr("NEBULA：%1").arg(status), 2500);
                m_conversationPanel->focusInput();
            });
    connect(
        m_conversationController,
        &ConversationController::toolCallsRequested,
        m_mcpToolBridge, &McpToolBridge::execute);
    connect(
        m_mcpToolBridge, &McpToolBridge::approvalRequested,
        this,
        [this](
            const ChatToolCall& call,
            const QJsonObject& arguments,
            const McpToolBinding& binding) {
            QMessageBox dialog(this);
            dialog.setWindowTitle(tr("MCP 工具调用审批"));
            dialog.setIcon(
                binding.readOnly
                    ? QMessageBox::Information
                    : QMessageBox::Warning);
            dialog.setText(
                tr("模型请求调用工具：%1").arg(binding.toolName));
            dialog.setInformativeText(
                tr("MCP Server：%1\n工具：%2\n%3\n\n"
                   "只有点击“允许一次”后才会执行。")
                    .arg(
                        binding.serverName,
                        binding.toolName,
                        binding.readOnly
                            ? tr("工具声明为只读，但该声明不能替代宿主审批。")
                            : tr("工具可能产生写入或其他副作用。")));
            dialog.setDetailedText(QString::fromUtf8(
                QJsonDocument(arguments)
                    .toJson(QJsonDocument::Indented)));
            QPushButton* allowButton = dialog.addButton(
                tr("允许一次"), QMessageBox::AcceptRole);
            dialog.addButton(
                tr("拒绝"), QMessageBox::RejectRole);
            dialog.exec();
            m_mcpToolBridge->resolveApproval(
                call.id, dialog.clickedButton() == allowButton);
        });
    connect(
        m_mcpToolBridge, &McpToolBridge::finished,
        m_conversationController,
        &ConversationController::submitToolResults);
    connect(m_conversationController,
            &ConversationController::errorOccurred,
            this, [this](const QString& context,
                         const QString& message) {
                showStatusMessage(
                    tr("%1：%2").arg(context, message), 5000);
            });
    connect(m_editor, &QPlainTextEdit::textChanged, this, [this] {
        if (m_switchingDocument) {
            return;
        }
        bool needsPreviewRefresh = false;
        if (m_documentWorkspace->currentIndex() >= 0) {
            DocumentTab* tab = m_documentWorkspace->at(m_documentWorkspace->currentIndex());
            needsPreviewRefresh =
                tab->type == DocumentTabType::Markdown
                || tab->type == DocumentTabType::Html
                || tab->type == DocumentTabType::Text
                || DocumentTypes::isStructuredSource(tab->type);
            if (tab->type == DocumentTabType::Markdown) {
                tab->filePath = m_documentWorkspace->currentFilePath();
            }
            m_documentTabsController->updateTab(m_documentWorkspace->currentIndex());
        }
        updateWindowTitle();
        updateDocumentStatus();
        scheduleLinkRelations();
        if (needsPreviewRefresh) {
            schedulePreview();
            scheduleSecondaryPreview();
        }
    });

    applyTheme(false);
    refreshThemeChoices();
    updateWindowTitle();
    updateDocumentStatus();
    if (qApp->property(
            "nebula.markdownEditor.hasStartupDocuments").toBool()) {
        initializeInitialWorkspace(restoreSession());
    } else {
        QTimer::singleShot(0, this, [this] {
            initializeInitialWorkspace(restoreSession());
        });
    }
    QTimer::singleShot(2500, this, [this] {
        if (qApp->arguments().contains(
                QStringLiteral("--no-update-check"))) {
            return;
        }
        m_updateService->checkForUpdates(false, false);
    });
    StartupTrace::mark(QStringLiteral("window.ctor.end"));
}

MarkdownEditorWindow::~MarkdownEditorWindow()
{
    if (m_editor) {
        QTextDocument* blank = new QTextDocument(m_editor);
        blank->setDocumentLayout(new QPlainTextDocumentLayout(blank));
        m_editor->setDocument(blank);
    }
}

void MarkdownEditorWindow::createActions()
{
    m_newAction = new QAction(style()->standardIcon(QStyle::SP_FileIcon),
                              tr("新建"), this);
    m_newAction->setObjectName(QStringLiteral("NewDocumentAction"));
    m_newAction->setShortcut(QKeySequence::New);
    m_newAction->setToolTip(tr("新建文档 (Ctrl+N)"));
    connect(m_newAction, &QAction::triggered,
            this, &MarkdownEditorWindow::newDocument);

    m_openAction = new QAction(style()->standardIcon(QStyle::SP_DialogOpenButton),
                               tr("打开..."), this);
    m_openAction->setShortcut(QKeySequence::Open);
    connect(m_openAction, &QAction::triggered, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this,
            tr("打开文档"),
            m_documentWorkspace->currentFilePath().isEmpty() ? QString() : QFileInfo(m_documentWorkspace->currentFilePath()).path(),
            DocumentTypes::fileFilter());
        if (!path.isEmpty()) {
            const QString previousFile = m_documentWorkspace->currentFilePath();
            if (!openMarkdownFile(path)) {
                m_documentWorkspace->setCurrentFilePath(previousFile);
            }
        }
    });

    m_saveAction = new QAction(style()->standardIcon(QStyle::SP_DialogSaveButton),
                               tr("保存"), this);
    m_saveAction->setShortcut(QKeySequence::Save);
    connect(m_saveAction, &QAction::triggered,
            this, &MarkdownEditorWindow::saveDocument);

    m_saveAsAction = new QAction(tr("另存为..."), this);
    m_saveAsAction->setShortcut(QKeySequence::SaveAs);
    connect(m_saveAsAction, &QAction::triggered,
            this, &MarkdownEditorWindow::saveDocumentAs);

    m_exportHtmlAction = new QAction(tr("导出 HTML..."), this);
    m_exportHtmlAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_H));
    connect(m_exportHtmlAction, &QAction::triggered,
            this, &MarkdownEditorWindow::exportHtml);
    m_exportPdfAction = new QAction(tr("导出 PDF..."), this);
    m_exportPdfAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P));
    connect(m_exportPdfAction, &QAction::triggered,
            this, &MarkdownEditorWindow::exportPdf);
    m_exportWordAction = new QAction(tr("导出 Word..."), this);
    m_exportWordAction->setObjectName(
        QStringLiteral("ExportWordAction"));
    m_exportWordAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_D));
    connect(m_exportWordAction, &QAction::triggered,
            this, &MarkdownEditorWindow::exportWord);

    m_closeTabAction = new QAction(tr("关闭标签页"), this);
    m_closeTabAction->setObjectName(QStringLiteral("CloseTabAction"));
    m_closeTabAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::Key_W));
    m_closeTabAction->setShortcutContext(Qt::ApplicationShortcut);
    connect(m_closeTabAction, &QAction::triggered, this, [this] {
        if (m_activeView == DocumentView::Secondary) {
            const int secondaryIndex =
                m_secondaryTabIds.indexOf(
                    m_secondaryActiveTabId);
            if (secondaryIndex >= 0) {
                closeSecondaryTab(secondaryIndex);
            }
        } else {
            closeDocumentTab(
                m_documentWorkspace->currentIndex());
        }
    });
    addAction(m_closeTabAction);

    m_nextTabAction = new QAction(tr("前进到下一个标签页"), this);
    m_nextTabAction->setObjectName(QStringLiteral("NextTabAction"));
    m_nextTabAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::Key_Tab));
    m_nextTabAction->setShortcutContext(Qt::ApplicationShortcut);
    connect(m_nextTabAction, &QAction::triggered, this, [this] {
        activateRelativeTab(1);
    });
    addAction(m_nextTabAction);

    m_previousTabAction = new QAction(tr("返回上一个标签页"), this);
    m_previousTabAction->setObjectName(
        QStringLiteral("PreviousTabAction"));
    m_previousTabAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab));
    m_previousTabAction->setShortcutContext(Qt::ApplicationShortcut);
    connect(m_previousTabAction, &QAction::triggered, this, [this] {
        activateRelativeTab(-1);
    });
    addAction(m_previousTabAction);

    m_newNotebookAction = new QAction(tr("新建知识库..."), this);
    connect(m_newNotebookAction, &QAction::triggered,
            this, [this] { m_notebookWorkflow->createNotebook(); });
    m_addNotebookAction = new QAction(tr("从文件夹添加知识库..."), this);
    connect(m_addNotebookAction, &QAction::triggered,
            this, [this] { m_notebookWorkflow->addExistingNotebook(); });
    m_newNotebookFolderAction = new QAction(tr("新建文件夹..."), this);
    connect(m_newNotebookFolderAction, &QAction::triggered,
            this, [this] { m_notebookWorkflow->createFolder(); });
    m_newNotebookNoteAction = new QAction(tr("新建笔记..."), this);
    m_newNotebookNoteAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_N));
    connect(m_newNotebookNoteAction, &QAction::triggered,
            this, [this] { m_notebookWorkflow->createNote(); });
    m_refreshNotebooksAction = new QAction(tr("刷新知识库结构"), this);
    connect(m_refreshNotebooksAction, &QAction::triggered,
            this, &MarkdownEditorWindow::refreshNotebookTree);
    m_devToolsAction = new QAction(tr("WebEngine 开发者工具"), this);
    m_devToolsAction->setCheckable(true);
    m_devToolsAction->setShortcut(QKeySequence(Qt::Key_F12));
    m_devToolsAction->setToolTip(
        tr("在预览区下方显示或隐藏 WebEngine 开发者工具 (F12)"));
    connect(
        m_devToolsAction, &QAction::triggered,
        this, [this](bool checked) {
            toggleWebEngineDevTools(
                m_activeView, checked);
        });

    m_selectionTranslationAction = new QAction(
        tr("选中文本时显示翻译"), this);
    m_selectionTranslationAction->setObjectName(
        QStringLiteral("SelectionTranslationToggleAction"));
    m_selectionTranslationAction->setCheckable(true);
    {
        QSettings settings(
            QStringLiteral("Nebula"),
            QStringLiteral("Nebula Markdown Editor"));
        m_selectionTranslationAction->setChecked(
            settings.value(
                QStringLiteral(
                    "translation/selectionPopupEnabled"),
                false).toBool());
    }
    m_selectionTranslationAction->setToolTip(
        tr("选中英文时显示“翻译成中文”浮窗"));

    bindActionIcon(m_newAction,
                   QStringLiteral("ic_fluent_add_20_regular"));
    bindActionIcon(m_openAction,
                   QStringLiteral("ic_fluent_folder_open_20_regular"));
    bindActionIcon(m_saveAction,
                   QStringLiteral("ic_fluent_save_20_regular"));
    bindActionIcon(m_exportHtmlAction,
                   QStringLiteral("ic_fluent_document_20_regular"));
    bindActionIcon(m_exportPdfAction,
                   QStringLiteral("ic_fluent_print_20_regular"));
    bindActionIcon(m_exportWordAction,
                   QStringLiteral("ic_fluent_document_20_regular"));
    bindActionIcon(m_closeTabAction,
                   QStringLiteral("ic_fluent_dismiss_20_regular"));
    bindActionIcon(m_previousTabAction,
                   QStringLiteral("ic_fluent_arrow_left_20_regular"));
    bindActionIcon(m_nextTabAction,
                   QStringLiteral("ic_fluent_arrow_right_20_regular"));
    bindActionIcon(m_newNotebookAction,
                   QStringLiteral("ic_fluent_notebook_add_20_regular"));
    bindActionIcon(m_addNotebookAction,
                   QStringLiteral("ic_fluent_folder_open_20_regular"));
    bindActionIcon(m_newNotebookFolderAction,
                   QStringLiteral("ic_fluent_folder_add_20_regular"));
    bindActionIcon(m_newNotebookNoteAction,
                   QStringLiteral("ic_fluent_document_add_20_regular"));
    bindActionIcon(m_refreshNotebooksAction,
                   QStringLiteral("ic_fluent_arrow_clockwise_20_regular"));
    bindActionIcon(m_devToolsAction,
                   QStringLiteral("ic_fluent_window_dev_tools_20_regular"));
    bindActionIcon(
        m_selectionTranslationAction,
        QStringLiteral("ic_fluent_translate_20_regular"));
}

void MarkdownEditorWindow::createMenus()
{
    QMenu* fileMenu = new QMenu(tr("文件"), this);
    fileMenu->addAction(m_openAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_saveAction);
    fileMenu->addAction(m_saveAsAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_exportHtmlAction);
    fileMenu->addAction(m_exportPdfAction);
    fileMenu->addAction(m_exportWordAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_closeTabAction);
    fileMenu->addSeparator();
    QAction* exitAction = fileMenu->addAction(tr("退出"));
    exitAction->setShortcut(QKeySequence::Quit);
    connect(exitAction, &QAction::triggered, this, &QWidget::close);

    auto* formatMenu = new QMenu(tr("格式"), this);
    formatMenu->addAction(m_formatToolBar->boldAction());
    formatMenu->addAction(m_formatToolBar->italicAction());
    formatMenu->addAction(m_formatToolBar->strikeAction());
    formatMenu->addAction(m_formatToolBar->inlineCodeAction());
    formatMenu->addAction(m_formatToolBar->highlightAction());
    formatMenu->addAction(m_formatToolBar->linkAction());
    formatMenu->addAction(m_formatToolBar->imageAction());
    formatMenu->addSeparator();

    QMenu* headingMenu = formatMenu->addMenu(tr("标题"));
    for (int level = 1; level <= 3; ++level) {
        headingMenu->addAction(
            m_formatToolBar->headingAction(level));
    }
    formatMenu->addAction(m_formatToolBar->quoteAction());
    formatMenu->addAction(m_formatToolBar->bulletAction());
    formatMenu->addAction(m_formatToolBar->orderedAction());
    formatMenu->addAction(m_formatToolBar->taskAction());
    formatMenu->addSeparator();
    formatMenu->addAction(m_formatToolBar->codeBlockAction());
    formatMenu->addAction(m_formatToolBar->tableAction());
    formatMenu->addAction(m_formatToolBar->ruleAction());
    formatMenu->addSeparator();
    formatMenu->addAction(m_formatToolBar->aiDocumentAction());

    m_renderModeMenu = new QMenu(tr("渲染模式"), this);
    m_renderModeMenu->setObjectName(QStringLiteral("RenderModeMenu"));
    m_renderModeMenu->addAction(m_viewActions->renderQtAction());
    m_renderModeMenu->addAction(m_viewActions->renderMd4cAction());
    m_renderModeMenu->addAction(
        m_viewActions->renderWebEngineAction());
    m_renderModeMenu->addAction(m_viewActions->renderQmlAction());
    m_secondaryRenderModeMenu =
        new QMenu(tr("渲染模式"), this);
    m_secondaryRenderModeMenu->setObjectName(
        QStringLiteral("SecondaryRenderModeMenu"));
    m_secondaryRenderModeMenu->addAction(
        m_viewActions->renderQtAction());
    m_secondaryRenderModeMenu->addAction(
        m_viewActions->renderMd4cAction());
    m_secondaryRenderModeMenu->addAction(
        m_viewActions->renderWebEngineAction());
    m_secondaryRenderModeMenu->addAction(
        m_viewActions->renderQmlAction());

    m_viewMenu = new QMenu(tr("视图"), this);
    QMenu* viewMenu = m_viewMenu;
    viewMenu->addAction(m_viewActions->outlineAction());
    viewMenu->addAction(m_viewActions->outlineNavAction());
    viewMenu->addAction(m_viewActions->openDocumentsAction());
    viewMenu->addSeparator();
    viewMenu->addAction(m_nextTabAction);
    viewMenu->addAction(m_previousTabAction);
    viewMenu->addSeparator();
    m_viewModeMenu = viewMenu->addMenu(tr("查看模式"));
    m_viewModeMenu->setObjectName(
        QStringLiteral("ViewModeMenu"));
    m_viewModeMenu->addAction(m_viewActions->editModeAction());
    m_viewModeMenu->addAction(m_viewActions->previewModeAction());
    m_viewModeMenu->addAction(m_viewActions->splitModeAction());
    m_viewModeMenu->addAction(m_viewActions->liveModeAction());
    viewMenu->addSeparator();
    viewMenu->addAction(m_viewActions->wrapAction());
    viewMenu->addAction(m_selectionTranslationAction);
    m_themeMenu = new QMenu(tr("主题"), this);
    m_themeMenu->setObjectName(QStringLiteral("ThemeMenu"));
    connect(m_themeMenu, &QMenu::aboutToShow, this, [this] {
        m_themeSnapshot = grab();
    });
    m_themeGroup = new QActionGroup(this);
    m_themeGroup->setExclusive(true);
    for (const UiThemeDefinition& theme :
         DesignThemeManager::instance()->themes()) {
        QAction* themeAction = m_themeMenu->addAction(theme.name);
        themeAction->setCheckable(true);
        themeAction->setData(theme.id);
        themeAction->setToolTip(theme.description);
        m_themeGroup->addAction(themeAction);
        connect(themeAction, &QAction::triggered, this,
                [this, themeId = theme.id] { selectTheme(themeId); });
    }
    viewMenu->addSeparator();
    QAction* refreshAction = viewMenu->addAction(tr("立即刷新预览"));
    refreshAction->setShortcut(QKeySequence(Qt::Key_F5));
    connect(refreshAction, &QAction::triggered,
            this, &MarkdownEditorWindow::renderPreview);
    viewMenu->addAction(m_devToolsAction);
    addAction(m_newAction);
    menuBar()->setVisible(false);
}

void MarkdownEditorWindow::createToolBars()
{
    auto* fileToolBar = new MarkdownWindowTitleBar(this);
    addToolBar(Qt::TopToolBarArea, fileToolBar);
    m_mainToolBar = fileToolBar;
    connect(
        fileToolBar, &MarkdownWindowTitleBar::windowRestoreStarted,
        this, [this] {
            if (m_documentTabsController) {
                m_documentTabsController->setAvailableWidth(180);
            }
            if (m_documentTabsLeftSpacer) {
                m_documentTabsLeftSpacer->setFixedWidth(0);
            }
            if (m_mainToolBar) {
                m_mainToolBar->show();
            }
        });
    connect(
        fileToolBar, &MarkdownWindowTitleBar::windowGeometrySettled,
        this, [this] {
            updateDocumentTabAlignment();
            QTimer::singleShot(
                0, this,
                &MarkdownEditorWindow::updateDocumentTabAlignment);
            QTimer::singleShot(
                60, this,
                &MarkdownEditorWindow::updateDocumentTabAlignment);
        });
    fileToolBar->setObjectName(QStringLiteral("FileToolBar"));
    fileToolBar->toggleViewAction()->setVisible(false);
    fileToolBar->toggleViewAction()->setEnabled(false);
    fileToolBar->show();
    fileToolBar->setMovable(false);
    fileToolBar->setFloatable(false);
    fileToolBar->setFixedHeight(36);
    fileToolBar->setIconSize(QSize(16, 16));
    fileToolBar->setToolButtonStyle(Qt::ToolButtonTextOnly);

    auto createApplicationIcon =
        [fileToolBar](const QString& objectName) {
            auto* icon = new QLabel(fileToolBar);
            icon->setObjectName(objectName);
            icon->setFixedSize(28, 28);
            icon->setAlignment(Qt::AlignCenter);
            icon->setPixmap(
                markdownEditorApplicationIcon().pixmap(18, 18));
            icon->setToolTip(QCoreApplication::translate(
                "MarkdownEditorWindow", "Nebula Markdown Editor"));
            icon->setAccessibleName(QCoreApplication::translate(
                "MarkdownEditorWindow", "Nebula Markdown Editor"));
            icon->setAttribute(
                Qt::WA_TransparentForMouseEvents);
            return icon;
        };
    fileToolBar->addWidget(createApplicationIcon(
        QStringLiteral("TitleBarLeftApplicationIcon")));

    m_documentTabsLeftSpacer = new QWidget(fileToolBar);
    m_documentTabsLeftSpacer->setObjectName(
        QStringLiteral("DocumentTabsLeftSpacer"));
    m_documentTabsLeftSpacer->setAttribute(
        Qt::WA_TransparentForMouseEvents);
    m_documentTabsLeftSpacer->setSizePolicy(
        QSizePolicy::Fixed, QSizePolicy::Preferred);
    fileToolBar->addWidget(m_documentTabsLeftSpacer);

    if (m_documentTabsController) {
        QTabBar* documentTabs = m_documentTabsController->tabBar();
        QWidget* documentTabStrip =
            m_documentTabsController->tabStrip();
        documentTabStrip->setSizePolicy(
            QSizePolicy::Fixed, QSizePolicy::Preferred);
        fileToolBar->addWidget(documentTabStrip);

    }

    auto* titleBarSpacer = new QWidget(fileToolBar);
    titleBarSpacer->setObjectName(
        QStringLiteral("TitleBarDragSpacer"));
    titleBarSpacer->setAttribute(
        Qt::WA_TransparentForMouseEvents);
    titleBarSpacer->setSizePolicy(
        QSizePolicy::Expanding, QSizePolicy::Preferred);
    fileToolBar->addWidget(titleBarSpacer);

    // 标签栏内嵌的“新建标签页”按钮继续隐藏，统一由文件菜单和 Ctrl+N 新建。
    m_documentTabsController->newTabButton()->hide();

    auto createWindowButton = [fileToolBar](
                                  const QString& objectName,
                                  const QString& toolTip) {
        auto* button = new QToolButton(fileToolBar);
        button->setObjectName(objectName);
        button->setAutoRaise(true);
        button->setFixedSize(40, 34);
        button->setIconSize(QSize(7, 7));
        button->setToolTip(toolTip);
        return button;
    };
    auto* minimizeButton = createWindowButton(
        QStringLiteral("windowControlButton"), tr("最小化"));
    auto* maximizeButton = createWindowButton(
        QStringLiteral("windowControlButton"), tr("最大化"));
    auto* closeButton = createWindowButton(
        QStringLiteral("windowCloseButton"), tr("关闭"));
    fileToolBar->addWidget(minimizeButton);
    fileToolBar->addWidget(maximizeButton);
    fileToolBar->addWidget(closeButton);
    m_windowChrome = new WindowChromeController(
        this, minimizeButton, maximizeButton, closeButton, this);
    m_windowChrome->initialize();

    if (!m_workspaceCommandBar) {
        return;
    }
    auto* commandBarLayout =
        new QHBoxLayout(m_workspaceCommandBar);
    commandBarLayout->setContentsMargins(8, 2, 8, 2);
    commandBarLayout->setSpacing(4);

    auto createNavigationButton = [this](
                                      QAction* action,
                                      const QString& objectName) {
        auto* button =
            new QToolButton(m_workspaceCommandBar);
        button->setDefaultAction(action);
        button->setObjectName(objectName);
        button->setAutoRaise(true);
        button->setFixedSize(28, 26);
        button->setIconSize(QSize(16, 16));
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        return button;
    };
    commandBarLayout->addWidget(createNavigationButton(
        m_previousTabAction,
        QStringLiteral("PreviousTabToolbarButton")));
    commandBarLayout->addWidget(createNavigationButton(
        m_nextTabAction,
        QStringLiteral("NextTabToolbarButton")));
    commandBarLayout->addSpacing(4);
    m_toolbarDocumentLabel =
        new QLabel(m_workspaceCommandBar);
    m_toolbarDocumentLabel->setObjectName(
        QStringLiteral("ToolbarDocumentName"));
    m_toolbarDocumentLabel->setSizePolicy(
        QSizePolicy::Preferred, QSizePolicy::Preferred);
    m_toolbarDocumentLabel->setMinimumWidth(0);
    m_toolbarDocumentLabel->setMaximumWidth(300);
    m_toolbarDocumentLabel->setAlignment(
        Qt::AlignLeft | Qt::AlignVCenter);
    commandBarLayout->addWidget(m_toolbarDocumentLabel);
    updateToolbarDocumentName();
    commandBarLayout->addStretch(1);
    m_formatToolBar->setSaveAction(m_saveAction);
    m_formatToolBar->setSizePolicy(
        QSizePolicy::Preferred, QSizePolicy::Preferred);
    commandBarLayout->addWidget(
        m_formatToolBar, 0, Qt::AlignVCenter);
    commandBarLayout->addStretch(1);

    auto* viewModeSwitcher = new QWidget(m_workspaceCommandBar);
    viewModeSwitcher->setObjectName(
        QStringLiteral("ViewModeSwitcher"));
    viewModeSwitcher->setFixedHeight(28);
    viewModeSwitcher->setSizePolicy(
        QSizePolicy::Fixed, QSizePolicy::Fixed);
    auto* viewModeLayout = new QHBoxLayout(viewModeSwitcher);
    viewModeLayout->setContentsMargins(2, 2, 2, 2);
    viewModeLayout->setSpacing(2);
    const auto addViewModeButton =
        [this, viewModeSwitcher, viewModeLayout](
            QAction* action,
            const QString& iconName,
            const QString& objectName) {
            auto* button = new QToolButton(viewModeSwitcher);
            button->setObjectName(objectName);
            button->setProperty("viewModeButton", true);
            button->setProperty("viewModeIcon", iconName);
            button->setCheckable(true);
            button->setAutoExclusive(true);
            button->setAutoRaise(true);
            button->setFixedSize(30, 24);
            button->setIconSize(QSize(17, 17));
            button->setToolButtonStyle(
                Qt::ToolButtonIconOnly);
            connect(button, &QToolButton::clicked,
                    this, [this, action] {
                        action->trigger();
                        updateViewModeButtons();
                    });
            connect(action, &QAction::changed,
                    this, &MarkdownEditorWindow::updateViewModeButtons);
            m_viewModeButtons.append(button);
            viewModeLayout->addWidget(button);
        };
    addViewModeButton(
        m_viewActions->editModeAction(),
        QStringLiteral("ic_fluent_edit_20_regular"),
        QStringLiteral("EditModeToolbarButton"));
    addViewModeButton(
        m_viewActions->previewModeAction(),
        QStringLiteral("ic_fluent_eye_20_regular"),
        QStringLiteral("PreviewModeToolbarButton"));
    addViewModeButton(
        m_viewActions->splitModeAction(),
        QStringLiteral("ic_fluent_layout_column_two_20_regular"),
        QStringLiteral("SplitModeToolbarButton"));
    addViewModeButton(
        m_viewActions->liveModeAction(),
        QStringLiteral("ic_fluent_window_edit_20_regular"),
        QStringLiteral("LiveModeToolbarButton"));
    updateViewModeButtons();
    commandBarLayout->addWidget(viewModeSwitcher);

    m_moreOptionsButton =
        new QToolButton(m_workspaceCommandBar);
    m_moreOptionsButton->setObjectName(
        QStringLiteral("MoreOptionsToolbarButton"));
    m_moreOptionsButton->setAutoRaise(true);
    m_moreOptionsButton->setIcon(themedIcon(
        QStringLiteral("ic_fluent_more_vertical_20_regular"), 16));
    m_moreOptionsButton->setIconSize(QSize(16, 16));
    m_moreOptionsButton->setFixedSize(28, 26);
    m_moreOptionsButton->setToolButtonStyle(
        Qt::ToolButtonIconOnly);
    m_moreOptionsButton->setPopupMode(
        QToolButton::InstantPopup);
    m_moreOptionsMenu = new QMenu(m_moreOptionsButton);
    m_moreOptionsMenu->setObjectName(
        QStringLiteral("MoreOptionsMenu"));
    connect(
        m_moreOptionsMenu, &QMenu::aboutToShow,
        this, [this] {
            rebuildMoreOptionsMenu(
                DocumentView::Primary);
        });
    m_moreOptionsButton->setMenu(m_moreOptionsMenu);
    m_moreOptionsButton->setAccessibleName(tr("更多选项"));
    m_moreOptionsButton->setToolTip(tr("更多操作"));
    commandBarLayout->addWidget(m_moreOptionsButton);
    connect(
        m_moreOptionsButton, &QToolButton::pressed,
        this, [this] {
            setActiveDocumentView(DocumentView::Primary);
        });
    if (m_secondaryMoreOptionsButton) {
        m_secondaryMoreOptionsMenu =
            new QMenu(m_secondaryMoreOptionsButton);
        m_secondaryMoreOptionsMenu->setObjectName(
            QStringLiteral("SecondaryMoreOptionsMenu"));
        connect(
            m_secondaryMoreOptionsMenu, &QMenu::aboutToShow,
            this, [this] {
                rebuildMoreOptionsMenu(
                    DocumentView::Secondary);
            });
        m_secondaryMoreOptionsButton->setMenu(
            m_secondaryMoreOptionsMenu);
        connect(
            m_secondaryMoreOptionsButton, &QToolButton::pressed,
            this, [this] {
                setActiveDocumentView(DocumentView::Secondary);
            });
    }

    for (QWidget* child : fileToolBar->findChildren<QWidget*>()) {
        child->installEventFilter(fileToolBar);
    }
    for (QWidget* dragSurface :
         {m_secondaryTabStrip,
          static_cast<QWidget*>(m_secondaryTabs)}) {
        if (!dragSurface) {
            continue;
        }
        dragSurface->setProperty(
            "nebulaTitleBarDragSurface", true);
        dragSurface->installEventFilter(fileToolBar);
    }

    updateFormattingToolBarVisibility();
}

void MarkdownEditorWindow::syncLeftNavigationAction()
{
    QAction* outlineAction = m_viewActions
        ? m_viewActions->outlineAction() : nullptr;
    QAction* dockAction = m_viewActions
        ? m_viewActions->navigationBarAction() : nullptr;
    if (!dockAction) {
        return;
    }
    const bool visible =
        (m_notebookDock
         && m_dockAnimator->targetVisible(m_notebookDock))
        || (m_searchDock
            && m_dockAnimator->targetVisible(m_searchDock))
        || (m_aiDock
            && m_dockAnimator->targetVisible(m_aiDock));
    {
        const QSignalBlocker blocker(dockAction);
        dockAction->setChecked(visible);
    }
    if (outlineAction) {
        const QSignalBlocker blocker(outlineAction);
        outlineAction->setChecked(visible);
    }
}

void MarkdownEditorWindow::activateLeftNavigationDock(
    QDockWidget* dock)
{
    if (!dock) {
        return;
    }
    const QVector<QDockWidget*> docks = {
        m_notebookDock,
        m_searchDock,
        m_aiDock
    };
    QDockWidget* displayedDock = nullptr;
    for (QDockWidget* candidate : docks) {
        if (candidate
            && candidate->isVisible()
            && m_dockAnimator->targetVisible(candidate)) {
            displayedDock = candidate;
            break;
        }
    }

    // Switching pages in an already-open tab stack should not collapse and
    // reopen the whole side panel. Only the open/close group transition is
    // animated.
    for (QDockWidget* candidate : docks) {
        if (!candidate || candidate == dock) {
            continue;
        }
        if (displayedDock
            || m_dockAnimator->targetVisible(candidate)
            || m_dockAnimator->isAnimating(candidate)) {
            m_dockAnimator->setVisible(
                candidate, false, false);
        }
    }
    const bool switchingOpenTabs =
        displayedDock && displayedDock != dock;
    m_dockAnimator->setVisible(
        dock, true, !switchingOpenTabs);
    dock->raise();
}

void MarkdownEditorWindow::setLeftNavigationVisible(bool visible)
{
    if (!visible) {
        const QVector<QDockWidget*> docks = {
            m_notebookDock,
            m_searchDock,
            m_aiDock
        };
        for (QDockWidget* dock : docks) {
            if (dock) {
                m_dockAnimator->setVisible(
                    dock, false, true);
            }
        }
        syncLeftNavigationAction();
        QTimer::singleShot(
            0, this,
            &MarkdownEditorWindow::updateDocumentTabAlignment);
        return;
    }

    QDockWidget* dock = m_notebookDock;
    if (m_viewActions->searchNavAction()->isChecked()) {
        dock = m_searchDock;
    } else if (m_viewActions->aiNavAction()->isChecked()) {
        dock = m_aiDock;
    }
    if (!dock) {
        return;
    }
    activateLeftNavigationDock(dock);
    if (dock == m_searchDock && m_searchPanel) {
        QTimer::singleShot(
            0, m_searchPanel, &SearchPanel::focusSearchInput);
    }
    QTimer::singleShot(
        0, this,
        &MarkdownEditorWindow::updateDocumentTabAlignment);
}

void MarkdownEditorWindow::showRightDock(
    QDockWidget* dock,
    bool visible)
{
    if (!dock) {
        return;
    }
    QDockWidget* openDocuments =
        m_documentTabsController
        ? m_documentTabsController->openDocumentsDock() : nullptr;
    const QVector<QDockWidget*> docks = {
        openDocuments,
        m_outlineDock,
        m_documentSkillDock,
        m_backlinksDock,
        m_outlinksDock
    };
    if (!visible) {
        m_dockAnimator->setVisible(dock, false, true);
        syncRightDockAction();
        scheduleDocumentTabAlignmentUpdate();
        return;
    }

    QDockWidget* displayedDock = nullptr;
    for (QDockWidget* candidate : docks) {
        if (candidate
            && candidate->isVisible()
            && m_dockAnimator->targetVisible(candidate)) {
            displayedDock = candidate;
            break;
        }
    }

    if (displayedDock && displayedDock != dock) {
        for (QDockWidget* candidate : docks) {
            if (!candidate || candidate == dock) {
                continue;
            }
            if (m_dockAnimator->targetVisible(candidate)
                || m_dockAnimator->isAnimating(candidate)) {
                m_dockAnimator->setVisible(
                    candidate, false, false);
            }
        }
        m_dockAnimator->setVisible(dock, true, false);
    } else if (!displayedDock) {
        for (QDockWidget* candidate : docks) {
            if (candidate
                && candidate != dock
                && m_dockAnimator->isAnimating(candidate)) {
                m_dockAnimator->setVisible(
                    candidate, false, false);
            }
        }
        m_dockAnimator->setVisible(dock, true, true);
    }
    m_activeRightDock = dock;
    dock->raise();
    syncRightDockAction();
    scheduleDocumentTabAlignmentUpdate();
}

void MarkdownEditorWindow::setRightDocksVisible(bool visible)
{
    QDockWidget* openDocuments =
        m_documentTabsController
        ? m_documentTabsController->openDocumentsDock() : nullptr;
    const QVector<QDockWidget*> docks = {
        openDocuments,
        m_outlineDock,
        m_documentSkillDock,
        m_backlinksDock,
        m_outlinksDock
    };

    if (!visible) {
        for (QDockWidget* dock : docks) {
            if (dock) {
                m_dockAnimator->setVisible(
                    dock, false, true);
            }
        }
        syncRightDockAction();
        scheduleDocumentTabAlignmentUpdate();
        return;
    }

    for (QDockWidget* dock : docks) {
        if (dock
            && m_dockAnimator->targetVisible(dock)) {
            dock->raise();
            syncRightDockAction();
            return;
        }
    }

    QDockWidget* dock = m_activeRightDock;
    if (!dock || !docks.contains(dock)) {
        dock = docks.first();
    }
    if (dock) {
        showRightDock(dock, true);
    }
    syncRightDockAction();
}

void MarkdownEditorWindow::syncRightDockAction()
{
    QAction* action = m_viewActions
        ? m_viewActions->rightDockAction() : nullptr;
    if (!action) {
        return;
    }

    QDockWidget* openDocuments =
        m_documentTabsController
        ? m_documentTabsController->openDocumentsDock() : nullptr;
    const QVector<QDockWidget*> docks = {
        openDocuments,
        m_outlineDock,
        m_documentSkillDock,
        m_backlinksDock,
        m_outlinksDock
    };
    QDockWidget* visibleDock = nullptr;
    for (QDockWidget* dock : docks) {
        if (!dock
            || !m_dockAnimator->targetVisible(dock)) {
            continue;
        }
        if (!visibleDock || dock == m_activeRightDock) {
            visibleDock = dock;
        }
    }
    if (visibleDock) {
        m_activeRightDock = visibleDock;
    }
    const QSignalBlocker blocker(action);
    action->setChecked(visibleDock != nullptr);
}

void MarkdownEditorWindow::createOutlineDock()
{
    setDockOptions(QMainWindow::AnimatedDocks
                   | QMainWindow::AllowTabbedDocks);

    auto createNavigationDock = [this](
                                    const QString& title,
                                    const QString& objectName) {
        auto* dock = new QDockWidget(title, this);
        dock->setObjectName(objectName);
        dock->setAllowedAreas(
            Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea
            | Qt::TopDockWidgetArea | Qt::BottomDockWidgetArea);
        dock->setFeatures(
            QDockWidget::DockWidgetClosable
            | QDockWidget::DockWidgetMovable
            | QDockWidget::DockWidgetFloatable);
        dock->setMinimumWidth(210);
        hideDockTitleBar(dock);
        return dock;
    };
    m_notebookDock = createNavigationDock(
        tr("知识库"), QStringLiteral("NotebookDock"));
    m_dockSeparatorHighlight = new QFrame(this);
    m_dockSeparatorHighlight->setObjectName(
        QStringLiteral("DockSeparatorHighlight"));
    m_dockSeparatorHighlight->setAttribute(
        Qt::WA_TransparentForMouseEvents);
    m_dockSeparatorHighlight->hide();
    m_outlineDock = createNavigationDock(
        tr("大纲"), QStringLiteral("OutlineDock"));
    m_outlineDock->setAllowedAreas(
        Qt::RightDockWidgetArea);
    m_aiDock = createNavigationDock(
        tr("AI 对话"), QStringLiteral("AIConversationDock"));

    m_notebookPanel = new NotebookPanel(m_notebookDock);
    m_notebookPanel->setActions({
        m_newNotebookAction,
        m_addNotebookAction,
        m_newNotebookFolderAction,
        m_newNotebookNoteAction,
        m_refreshNotebooksAction
    });
    m_notebookDock->setWidget(m_notebookPanel);

    m_outlineTree = new HeadingTreeWidget(m_outlineDock);
    m_outlineTree->setObjectName(QStringLiteral("HeadingOutline"));
    m_outlineTree->setHeaderHidden(true);
    m_outlineTree->setIndentation(16);
    m_outlineTree->setUniformRowHeights(true);
    m_outlineTree->setAnimated(true);
    m_outlineTree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_outlineTree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_outlineTree->setTextElideMode(Qt::ElideRight);
    m_outlineDock->setWidget(m_outlineTree);

    m_aiDock->setWidget(m_conversationPanel->historyWidget());


    m_notebookWorkflow = new NotebookWorkflow(
        &m_notebookRepository, m_notebookPanel, this, this);
    connect(m_notebookPanel, &NotebookPanel::openNoteRequested,
            this, &MarkdownEditorWindow::openMarkdownFile);
    connect(m_notebookPanel, &NotebookPanel::createFolderRequested,
            m_notebookWorkflow, &NotebookWorkflow::createFolder);
    connect(m_notebookPanel, &NotebookPanel::createNoteRequested,
            m_notebookWorkflow, &NotebookWorkflow::createNote);
    connect(m_notebookPanel, &NotebookPanel::importNotesRequested,
            m_notebookWorkflow, &NotebookWorkflow::importNotes);
    connect(m_notebookPanel, &NotebookPanel::importFolderRequested,
            m_notebookWorkflow, &NotebookWorkflow::importFolder);
    connect(m_notebookPanel, &NotebookPanel::refreshRequested,
            this, &MarkdownEditorWindow::refreshNotebookTree);
    connect(m_notebookPanel, &NotebookPanel::openLocationRequested,
            this, [](const QString& path) {
                QDesktopServices::openUrl(QUrl::fromLocalFile(path));
            });
    connect(m_notebookPanel, &NotebookPanel::renameRequested,
            this, [this](const QString& path,
                         NotebookPanel::NodeType type) {
                m_notebookWorkflow->renameItem(
                    path, static_cast<int>(type));
            });
    connect(m_notebookPanel, &NotebookPanel::deleteRequested,
            this, [this](const QString& path,
                         NotebookPanel::NodeType type) {
                m_notebookWorkflow->deleteItem(
                    path, static_cast<int>(type));
            });
    connect(m_notebookWorkflow, &NotebookWorkflow::notebooksChanged,
            this, &MarkdownEditorWindow::refreshNotebookTree);
    connect(m_notebookWorkflow, &NotebookWorkflow::notebooksPageRequested,
            this, [this] {
                selectNavigationPage(0);
                showRightDock(m_outlineDock, true);
            });
    connect(m_notebookWorkflow, &NotebookWorkflow::openNoteRequested,
            this, &MarkdownEditorWindow::openMarkdownFile);
    connect(m_notebookWorkflow, &NotebookWorkflow::pathRenamed,
            this, &MarkdownEditorWindow::updateDocumentPathsAfterRename);
    connect(m_notebookWorkflow, &NotebookWorkflow::pathDeleted,
            this, &MarkdownEditorWindow::detachDocumentsUnderPath);
    connect(m_notebookWorkflow, &NotebookWorkflow::statusMessage,
            this, [this](const QString& message, int timeout) {
                showStatusMessage(message, timeout);
            });

    connect(m_outlineTree, &QTreeWidget::currentItemChanged,
            this, [this](QTreeWidgetItem* current, QTreeWidgetItem*) {
                jumpToHeading(current);
            });
    connect(m_notebookDock, &QDockWidget::visibilityChanged,
            this, [this](bool) {
                syncLeftNavigationAction();
            });
    connect(m_outlineDock, &QDockWidget::visibilityChanged,
            this, [this](bool visible) {
                if (m_viewActions->outlineNavAction()) {
                    const QSignalBlocker blocker(
                        m_viewActions->outlineNavAction());
                    m_viewActions->outlineNavAction()->setChecked(visible);
                }
                if (visible) {
                    updateHeadingOutline();
                }
                syncRightDockAction();
            });
    connect(m_aiDock, &QDockWidget::visibilityChanged,
            this, [this](bool) {
                syncLeftNavigationAction();
            });

    addDockWidget(Qt::LeftDockWidgetArea, m_notebookDock);
    addDockWidget(Qt::LeftDockWidgetArea, m_aiDock);
    addDockWidget(Qt::RightDockWidgetArea, m_outlineDock);
    if (QDockWidget* openDocuments = findChild<QDockWidget*>(
            QStringLiteral("OpenDocumentsDock"))) {
        tabifyDockWidget(openDocuments, m_outlineDock);
        connect(
            openDocuments, &QDockWidget::visibilityChanged,
            this, [this](bool) {
                syncRightDockAction();
            });
    }
    m_outlineDock->hide();
    m_aiDock->hide();
    syncLeftNavigationAction();
    syncRightDockAction();
    QTimer::singleShot(
        0, this,
        &MarkdownEditorWindow::updateDocumentTabAlignment);
}

void MarkdownEditorWindow::createSearchDock()
{
    m_searchDock = new QDockWidget(tr("搜索"), this);
    m_searchDock->setObjectName(QStringLiteral("SearchDock"));
    m_searchDock->setAllowedAreas(
        Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea
        | Qt::TopDockWidgetArea | Qt::BottomDockWidgetArea);
    m_searchDock->setFeatures(
        QDockWidget::DockWidgetClosable
        | QDockWidget::DockWidgetMovable
        | QDockWidget::DockWidgetFloatable);
    m_searchDock->setMinimumWidth(300);
    hideDockTitleBar(m_searchDock);

    m_searchPanel = new SearchPanel(m_searchDock);
    m_searchDock->setWidget(m_searchPanel);
    connect(
        m_searchPanel, &SearchPanel::openResultRequested,
        this, &MarkdownEditorWindow::openSearchResult);
    connect(
        m_searchPanel, &SearchPanel::statusMessage,
        this, [this](const QString& message) {
            showStatusMessage(message, 4000);
        });
    connect(
        m_searchDock, &QDockWidget::visibilityChanged,
        this, [this](bool visible) {
            syncLeftNavigationAction();
            if (visible && m_searchPanel) {
                QTimer::singleShot(
                    0, m_searchPanel,
                    &SearchPanel::focusSearchInput);
            }
        });

    addDockWidget(Qt::LeftDockWidgetArea, m_searchDock);
    if (m_notebookDock) {
        tabifyDockWidget(m_notebookDock, m_searchDock);
    }
    if (m_aiDock) {
        tabifyDockWidget(m_searchDock, m_aiDock);
    }
    m_searchDock->hide();
    syncLeftNavigationAction();
    QTimer::singleShot(
        0, this,
        &MarkdownEditorWindow::updateDocumentTabAlignment);
}

void MarkdownEditorWindow::createDocumentSkillDock()
{
    m_documentSkillDock = new QDockWidget(tr("润色"), this);
    m_documentSkillDock->setObjectName(
        QStringLiteral("PolishDock"));
    m_documentSkillDock->setAllowedAreas(
        Qt::RightDockWidgetArea);
    m_documentSkillDock->setFeatures(
        QDockWidget::DockWidgetClosable
        | QDockWidget::DockWidgetMovable
        | QDockWidget::DockWidgetFloatable);
    m_documentSkillDock->setMinimumWidth(340);
    hideDockTitleBar(m_documentSkillDock);

    m_documentSkillPanel = new DocumentSkillPanel(
        QCoreApplication::applicationDirPath(),
        m_documentSkillDock);
    m_documentSkillDock->setWidget(m_documentSkillPanel);
    connect(
        m_documentSkillPanel,
        &DocumentSkillPanel::applyRequested,
        this, &MarkdownEditorWindow::applyDocumentSkillOutput);
    connect(
        m_documentSkillPanel,
        &DocumentSkillPanel::closeRequested,
        this, [this] {
            showRightDock(m_documentSkillDock, false);
        });
    connect(
        m_documentSkillPanel,
        &DocumentSkillPanel::statusMessage,
        this, [this](const QString& message) {
            showStatusMessage(message, 4000);
        });
    connect(
        m_documentSkillDock, &QDockWidget::visibilityChanged,
        this, [this](bool visible) {
            if (!visible && m_documentSkillPanel) {
                m_documentSkillPanel->cancelTask();
            }
            syncRightDockAction();
        });

    addDockWidget(Qt::RightDockWidgetArea, m_documentSkillDock);
    if (QDockWidget* openDocuments = findChild<QDockWidget*>(
            QStringLiteral("OpenDocumentsDock"))) {
        tabifyDockWidget(openDocuments, m_documentSkillDock);
    }
    m_documentSkillDock->hide();
    syncRightDockAction();
}

void MarkdownEditorWindow::selectNavigationPage(int index)
{
    QDockWidget* dock = nullptr;
    QAction* action = nullptr;
    switch (index) {
    case 0:
        dock = m_notebookDock;
        action = m_viewActions->notebooksNavAction();
        break;
    case 1:
        dock = m_outlineDock;
        action = m_viewActions->outlineNavAction();
        break;
    case 2:
        dock = m_aiDock;
        action = m_viewActions->aiNavAction();
        break;
    case 3:
        dock = m_searchDock;
        action = m_viewActions->searchNavAction();
        break;
    default:
        break;
    }
    if (!dock) {
        return;
    }
    if (action && !action->isChecked()) {
        const QSignalBlocker blocker(m_viewActions->navigationGroup());
        action->setChecked(true);
    }
    if (dock == m_searchDock && m_searchPanel) {
        QStringList roots;
        for (const NotebookInfo& notebook :
             m_notebookRepository.notebooks()) {
            roots.append(notebook.rootPath);
        }
        m_searchPanel->setSearchRoots(roots);
        QTimer::singleShot(
            0, m_searchPanel, &SearchPanel::focusSearchInput);
    }
    if (dock == m_outlineDock) {
        showRightDock(dock, true);
        updateHeadingOutline();
    } else {
        activateLeftNavigationDock(dock);
    }
    QAction* outlineAction = m_viewActions->outlineAction();
    if (index != 1 && outlineAction) {
        const QSignalBlocker blocker(outlineAction);
        outlineAction->setChecked(true);
    }
    QTimer::singleShot(
        0, this,
        &MarkdownEditorWindow::updateDocumentTabAlignment);
}

void MarkdownEditorWindow::createWorkspace()
{
    m_documentViewSplitter =
        new QSplitter(Qt::Horizontal, this);
    m_documentViewSplitter->setObjectName(
        QStringLiteral("DocumentViewSplitter"));
    m_documentViewSplitter->setChildrenCollapsible(true);
    m_documentViewSplitter->setHandleWidth(1);
    m_documentViewTitleBarSeparator = new QWidget(this);
    m_documentViewTitleBarSeparator->setObjectName(
        QStringLiteral("DocumentViewTitleBarSeparator"));
    m_documentViewTitleBarSeparator->setAttribute(
        Qt::WA_TransparentForMouseEvents);
    m_documentViewTitleBarSeparator->hide();
    m_primaryViewContainer =
        new QWidget(m_documentViewSplitter);
    m_primaryViewContainer->setObjectName(
        QStringLiteral("PrimaryEditorView"));
    m_documentViewSplitter->addWidget(
        m_primaryViewContainer);
    auto* primaryLayout =
        new QVBoxLayout(m_primaryViewContainer);
    primaryLayout->setContentsMargins(0, 0, 0, 0);
    primaryLayout->setSpacing(0);

    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->setObjectName(QStringLiteral("WorkspaceSplitter"));
    m_splitter->setChildrenCollapsible(false);
    m_splitter->setHandleWidth(1);
    m_splitter->setAttribute(Qt::WA_TranslucentBackground);

    auto createPane = [this] {
        QFrame* pane = new QFrame(m_splitter);
        pane->setObjectName(QStringLiteral("EditorPane"));
        pane->setFrameShape(QFrame::NoFrame);

        QVBoxLayout* layout = new QVBoxLayout(pane);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);

        return pane;
    };

    m_editorPane = createPane();
    m_previewPane = createPane();

    m_editorStack = new QStackedWidget(m_editorPane);
    m_editorStack->setObjectName(
        QStringLiteral("EditorSurfaceStack"));

    m_editor = new MarkdownTextEdit(m_editorStack);
    m_editor->setObjectName(QStringLiteral("MarkdownEditor"));
    m_editor->setPlaceholderText(
        tr("从这里开始写 Markdown，右侧会实时预览..."));

    QFont editorFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    editorFont.setPointSizeF(11.0);
    editorFont.setStyleHint(QFont::Monospace);
    m_editor->setBaseFont(editorFont);
    m_highlighter = new MarkdownHighlighter(m_editor->document());
    connect(
        m_editor, &MarkdownTextEdit::imagePasteRequested,
        this, &MarkdownEditorWindow::insertClipboardImage);
    connect(m_editor->verticalScrollBar(), &QScrollBar::valueChanged,
            this, [this] {
                if (m_scrollSyncTimer) {
                    m_scrollSyncTimer->start();
                }
            });

    m_previewCoordinator = new PreviewCoordinator(
        m_runtime, this, m_previewPane, this);
    connect(m_previewCoordinator,
            &PreviewCoordinator::currentHeadingChanged,
            this, [this](int headingIndex) {
                if (!m_outlineTree || headingIndex < 0) {
                    return;
                }
                QTreeWidgetItemIterator item(m_outlineTree);
                while (*item) {
                    if ((*item)->data(
                            0, MarkdownHeadingItem::IndexRole).toInt()
                            == headingIndex
                        && (*item)->data(
                            0, MarkdownHeadingItem::IndexRole).isValid()) {
                        const QSignalBlocker blocker(m_outlineTree);
                        m_outlineTree->setCurrentItem(*item);
                        m_outlineTree->scrollToItem(*item);
                        break;
                    }
                    ++item;
                }
            });
    connect(
        m_previewCoordinator,
        &PreviewCoordinator::scrollRatioChanged,
        this, [this](qreal ratio) {
            if (m_documentWorkspace
                && m_documentWorkspace->currentIndex() >= 0) {
                DocumentTab* tab = m_documentWorkspace->at(
                    m_documentWorkspace->currentIndex());
                if (tab) {
                    tab->previewScrollRatio = ratio;
                }
            }
        });
    connect(m_previewCoordinator,
            &PreviewCoordinator::taskToggleRequested,
            this, &MarkdownEditorWindow::toggleTaskAtIndex);
    connect(m_previewCoordinator,
            &PreviewCoordinator::mermaidExportRequested,
            this, &MarkdownEditorWindow::exportMermaidSvg);
    connect(m_previewCoordinator,
            &PreviewCoordinator::linkActivated,
            this, &MarkdownEditorWindow::openPreviewLink);
    connect(
        m_previewCoordinator,
        &PreviewCoordinator::wikiLinkActivated,
        this, [this](const QString& target) {
            openWikiLink(
                target.section(QLatin1Char('#'), 0, 0).trimmed(),
                target.section(
                    QLatin1Char('#'), 1).trimmed());
        });
    connect(
        m_previewCoordinator,
        &PreviewCoordinator::documentLinkActivated,
        this, &MarkdownEditorWindow::openDocumentLink);
    connect(
        m_previewCoordinator,
        &PreviewCoordinator::tableEditorRequested,
        this, [this](int tableIndex) {
            openWebExtension(
                QStringLiteral("nebula-table"),
                QStringLiteral("edit-preview-table:%1")
                    .arg(tableIndex));
        });
    m_editorStack->addWidget(m_editor);
    m_editorStack->setCurrentWidget(m_editor);
    m_editorPane->layout()->addWidget(m_editorStack);
    m_previewPane->layout()->addWidget(
        m_previewCoordinator->widget());

    m_splitter->addWidget(m_editorPane);
    m_splitter->addWidget(m_previewPane);
    m_splitter->setStretchFactor(0, 7);
    m_splitter->setStretchFactor(1, 9);
    m_splitter->setSizes({
        kDefaultEditorPaneWidth,
        kDefaultPreviewPaneWidth});
    createSecondaryView();

    m_relationshipGraphPage =
        new RelationshipGraphPageController(this, this);
    connect(
        m_relationshipGraphPage,
        &RelationshipGraphPageController::noteActivated,
        this, [this](const QString& path) {
            if (!openMarkdownFile(path)) {
                showStatusMessage(
                    tr("无法打开关系笔记：%1").arg(path), 3000);
            }
        });
    connect(
        m_relationshipGraphPage,
        &RelationshipGraphPageController::webViewCreated,
        this, [this](QWidget* view) {
            if (m_workspaceLayout && view) {
                m_workspaceLayout->addWidget(view, 1, 0);
            }
        });
    connect(
        m_relationshipGraphPage,
        &RelationshipGraphPageController::statusMessage,
        this, [this](const QString& message, int timeout) {
            showStatusMessage(message, timeout);
        });
    m_aiExtensionsPage =
        new AiExtensionsPage(
            m_skillRuntime, m_extensionRuntime,
            m_mcpRuntime, this);
    m_aiExtensionsPage->hide();
    connect(
        m_aiExtensionsPage, &AiExtensionsPage::statusMessage,
        this, [this](const QString& message) {
            showStatusMessage(message, 2500);
        });
    connect(
        m_aiExtensionsPage,
        &AiExtensionsPage::openExtensionRequested,
        this, [this](const QString& id) {
            openWebExtension(id);
        });

    auto* workspaceShell = new QWidget(this);
    workspaceShell->setObjectName(
        QStringLiteral("WorkspaceShell"));
    auto* workspaceShellLayout =
        new QGridLayout(workspaceShell);
    workspaceShellLayout->setContentsMargins(0, 0, 0, 0);
    workspaceShellLayout->setSpacing(0);
    workspaceShellLayout->setColumnStretch(0, 1);
    workspaceShellLayout->setRowStretch(1, 1);
    m_workspaceCommandBar = new QWidget(m_primaryViewContainer);
    m_workspaceCommandBar->setObjectName(
        QStringLiteral("WorkspaceCommandToolBar"));
    m_workspaceCommandBar->setFixedHeight(32);
    m_workspaceCommandBar->setSizePolicy(
        QSizePolicy::Expanding, QSizePolicy::Fixed);
    primaryLayout->insertWidget(0, m_workspaceCommandBar);
    m_workspaceLayout = workspaceShellLayout;

    m_documentTabsController = new DocumentTabsController(
        m_documentWorkspace, m_conversationController,
        this, workspaceShell, this);
    connect(m_documentTabsController,
            &DocumentTabsController::activateRequested,
            this, &MarkdownEditorWindow::activateDocumentTab);
    connect(m_documentTabsController->tabBar(),
            &QTabBar::tabBarClicked,
            this, [this](int) {
                setActiveDocumentView(
                    DocumentView::Primary);
            });
    connect(m_documentTabsController,
            &DocumentTabsController::closeRequested,
            this, &MarkdownEditorWindow::closeDocumentTab);
    connect(m_documentTabsController,
            &DocumentTabsController::newTabRequested,
            this, [this] {
                if (m_newAction) {
                    m_newAction->trigger();
                }
            });
    connect(m_documentTabsController,
            &DocumentTabsController::closeAllRequested,
            this, [this] {
                QVector<quint64> closingIds;
                for (int index = 0;
                     index < m_documentWorkspace->count();
                     ++index) {
                    const DocumentTab* tab =
                        m_documentWorkspace->at(index);
                    if (tab
                        && !m_secondaryOnlyTabIds.contains(
                            tab->id)) {
                        closingIds.append(tab->id);
                    }
                }
                for (quint64 id : closingIds) {
                    const int index =
                        m_documentWorkspace->indexOfId(id);
                    if (index >= 0) {
                        closeDocumentTab(index);
                    }
                    if (m_documentWorkspace->indexOfId(id) >= 0) {
                        return;
                    }
                }
            });
    connect(m_documentTabsController,
            &DocumentTabsController::closeOthersRequested,
            this, [this](int keepIndex) {
                DocumentTab* keep = m_documentWorkspace->at(keepIndex);
                if (!keep) {
                    return;
                }
                QVector<quint64> closingIds;
                for (int index = 0;
                     index < m_documentWorkspace->count();
                     ++index) {
                    const DocumentTab* tab =
                        m_documentWorkspace->at(index);
                    if (tab && tab->id != keep->id
                        && !m_secondaryOnlyTabIds.contains(
                            tab->id)) {
                        closingIds.append(tab->id);
                    }
                }
                for (quint64 id : closingIds) {
                    const int index =
                        m_documentWorkspace->indexOfId(id);
                    if (index >= 0) {
                        closeDocumentTab(index);
                    }
                    if (m_documentWorkspace->indexOfId(id) >= 0) {
                        return;
                    }
                }
            });
    connect(m_documentTabsController,
            &DocumentTabsController::closeLeftRequested,
            this, [this](int index) {
                QVector<quint64> closingIds;
                for (int current = 0; current < index; ++current) {
                    const DocumentTab* tab =
                        m_documentWorkspace->at(current);
                    if (tab
                        && !m_secondaryOnlyTabIds.contains(
                            tab->id)) {
                        closingIds.append(tab->id);
                    }
                }
                for (quint64 id : closingIds) {
                    const int closeIndex =
                        m_documentWorkspace->indexOfId(id);
                    if (closeIndex >= 0) {
                        closeDocumentTab(closeIndex);
                    }
                }
            });
    connect(m_documentTabsController,
            &DocumentTabsController::closeRightRequested,
            this, [this](int index) {
                DocumentTab* keep = m_documentWorkspace->at(index);
                if (!keep) {
                    return;
                }
                QVector<quint64> closingIds;
                for (int current = index + 1;
                     current < m_documentWorkspace->count();
                     ++current) {
                    const DocumentTab* tab =
                        m_documentWorkspace->at(current);
                    if (tab
                        && !m_secondaryOnlyTabIds.contains(
                            tab->id)) {
                        closingIds.append(tab->id);
                    }
                }
                for (quint64 id : closingIds) {
                    const int closeIndex =
                        m_documentWorkspace->indexOfId(id);
                    if (closeIndex >= 0) {
                        closeDocumentTab(closeIndex);
                    }
                }
            });
    connect(
        m_documentTabsController,
        &DocumentTabsController::moveToOtherViewRequested,
        this, &MarkdownEditorWindow::moveTabToSecondaryView);
    connect(m_documentTabsController,
            &DocumentTabsController::saveAsRequested,
            this, [this](int index) {
                if (index < 0
                    || index >= m_documentWorkspace->count()) {
                    return;
                }
                activateDocumentTab(index);
                saveDocumentAs();
            });
    connect(m_documentTabsController,
            &DocumentTabsController::exportHtmlRequested,
            this, [this](int index) {
                if (index < 0
                    || index >= m_documentWorkspace->count()) {
                    return;
                }
                activateDocumentTab(index);
                exportHtml();
            });
    connect(m_documentTabsController,
            &DocumentTabsController::exportPdfRequested,
            this, [this](int index) {
                if (index < 0
                    || index >= m_documentWorkspace->count()) {
                    return;
                }
                activateDocumentTab(index);
                exportPdf();
            });
    connect(m_documentTabsController,
            &DocumentTabsController::exportWordRequested,
            this, [this](int index) {
                if (index < 0
                    || index >= m_documentWorkspace->count()) {
                    return;
                }
                activateDocumentTab(index);
                exportWord();
            });
    connect(m_documentTabsController,
            &DocumentTabsController::openPathRequested,
            this, &MarkdownEditorWindow::openPathLocation);
    connect(m_documentTabsController,
            &DocumentTabsController::renameFileRequested,
            this, &MarkdownEditorWindow::renameDocumentFile);
    connect(m_documentTabsController,
            &DocumentTabsController::deleteFileRequested,
            this, &MarkdownEditorWindow::deleteDocumentFile);
    connect(m_documentTabsController,
            &DocumentTabsController::visibilityChanged,
            this, [this](bool visible) {
                QAction* action =
                    m_viewActions->openDocumentsAction();
                if (action) {
                    const QSignalBlocker blocker(action);
                    action->setChecked(visible);
                }
            });
    m_background = new ThemeBackgroundWidget(workspaceShell);
    m_workspaceLayout->addWidget(m_background, 1, 0);
    m_workspaceLayout->addWidget(
        m_documentViewSplitter, 1, 0);
    m_workspaceLayout->addWidget(
        m_relationshipGraphPage->nativeView(), 1, 0);
    m_workspaceLayout->addWidget(m_aiExtensionsPage, 1, 0);

    m_emptyWorkspacePage = new QWidget(workspaceShell);
    m_emptyWorkspacePage->setObjectName(
        QStringLiteral("EmptyWorkspacePage"));
    auto* emptyLayout = new QVBoxLayout(m_emptyWorkspacePage);
    emptyLayout->setContentsMargins(32, 32, 32, 32);
    emptyLayout->setSpacing(0);
    emptyLayout->addStretch();

    auto* emptyContent = new QWidget(m_emptyWorkspacePage);
    emptyContent->setObjectName(
        QStringLiteral("EmptyWorkspaceContent"));
    emptyContent->setMinimumWidth(480);
    emptyContent->setMaximumWidth(480);
    auto* emptyContentLayout = new QVBoxLayout(emptyContent);
    emptyContentLayout->setContentsMargins(0, 0, 0, 0);
    emptyContentLayout->setSpacing(10);

    auto* emptyIcon = new QLabel(emptyContent);
    emptyIcon->setObjectName(
        QStringLiteral("EmptyWorkspaceIcon"));
    emptyIcon->setAlignment(Qt::AlignCenter);
    emptyIcon->setPixmap(themedIcon(
        QStringLiteral(
            "ic_fluent_document_text_20_regular"),
        44).pixmap(44, 44));
    emptyContentLayout->addWidget(emptyIcon);

    auto* emptyTitle = new QLabel(
        tr("未打开任何编辑器"), emptyContent);
    emptyTitle->setObjectName(
        QStringLiteral("EmptyWorkspaceTitle"));
    emptyTitle->setAlignment(Qt::AlignCenter);
    emptyContentLayout->addWidget(emptyTitle);

    auto* emptyDescription = new QLabel(
        tr("从文件菜单打开文档，或新建一个文件开始编辑。"),
        emptyContent);
    emptyDescription->setObjectName(
        QStringLiteral("EmptyWorkspaceDescription"));
    emptyDescription->setAlignment(Qt::AlignCenter);
    emptyDescription->setWordWrap(true);
    emptyContentLayout->addWidget(emptyDescription);

    auto* emptyActions = new QWidget(emptyContent);
    auto* emptyActionsLayout = new QHBoxLayout(emptyActions);
    emptyActionsLayout->setContentsMargins(0, 10, 0, 0);
    emptyActionsLayout->setSpacing(8);
    emptyActionsLayout->addStretch();
    auto* newButton = new QPushButton(
        themedIcon(
            QStringLiteral("ic_fluent_add_20_regular"), 16),
        tr("新建文档"), emptyActions);
    newButton->setObjectName(
        QStringLiteral("EmptyWorkspaceNewButton"));
    auto* openButton = new QPushButton(
        themedIcon(
            QStringLiteral("ic_fluent_folder_open_20_regular"), 16),
        tr("打开文件"), emptyActions);
    openButton->setObjectName(
        QStringLiteral("EmptyWorkspaceOpenButton"));
    emptyActionsLayout->addWidget(newButton);
    emptyActionsLayout->addWidget(openButton);
    emptyActionsLayout->addStretch();
    emptyContentLayout->addWidget(emptyActions);

    auto* emptyHint = new QLabel(
        tr("Ctrl+N 新建  ·  Ctrl+O 打开"), emptyContent);
    emptyHint->setObjectName(
        QStringLiteral("EmptyWorkspaceHint"));
    emptyHint->setAlignment(Qt::AlignCenter);
    emptyContentLayout->addWidget(emptyHint);

    emptyLayout->addWidget(
        emptyContent, 0, Qt::AlignHCenter);
    emptyLayout->addStretch();
    connect(newButton, &QPushButton::clicked, this, [this] {
        if (m_newAction) {
            m_newAction->trigger();
        }
    });
    connect(openButton, &QPushButton::clicked, this, [this] {
        if (m_openAction) {
            m_openAction->trigger();
        }
    });
    m_emptyWorkspacePage->hide();
    m_workspaceLayout->addWidget(m_emptyWorkspacePage, 1, 0);
    m_background->lower();
    m_workspaceLayout->addWidget(
        m_conversationPanel->composerWidget(), 2, 0);
    setCentralWidget(workspaceShell);
}

void MarkdownEditorWindow::createSecondaryView()
{
    auto* primaryLayout = qobject_cast<QVBoxLayout*>(
        m_primaryViewContainer->layout());
    primaryLayout->addWidget(m_splitter, 1);

    auto* view = new QFrame(m_documentViewSplitter);
    view->setObjectName(QStringLiteral("SecondaryEditorView"));
    view->setMinimumWidth(260);
    m_secondaryView = view;
    auto* viewLayout = new QVBoxLayout(view);
    viewLayout->setContentsMargins(0, 0, 0, 0);
    viewLayout->setSpacing(0);

    m_secondaryCommandBar = new QWidget(view);
    m_secondaryCommandBar->setObjectName(
        QStringLiteral("SecondaryWorkspaceCommandToolBar"));
    m_secondaryCommandBar->setFixedHeight(32);
    auto* commandLayout =
        new QHBoxLayout(m_secondaryCommandBar);
    commandLayout->setContentsMargins(8, 2, 8, 2);
    commandLayout->setSpacing(4);
    auto createNavigationButton = [this](
                                      const QString& objectName,
                                      const QString& iconName,
                                      const QString& toolTip,
                                      auto&& slot) {
        auto* button =
            new QToolButton(m_secondaryCommandBar);
        button->setObjectName(objectName);
        button->setAutoRaise(true);
        button->setFixedSize(28, 26);
        button->setIconSize(QSize(16, 16));
        button->setIcon(themedIcon(iconName, 16));
        button->setToolTip(toolTip);
        button->setAccessibleName(toolTip);
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        connect(button, &QToolButton::clicked, this, slot);
        return button;
    };
    m_secondaryPreviousTabButton = createNavigationButton(
        QStringLiteral("SecondaryPreviousTabButton"),
        QStringLiteral("ic_fluent_arrow_left_20_regular"),
        tr("右侧上一个标签页"),
        [this] { activateRelativeSecondaryTab(-1); });
    m_secondaryNextTabButton = createNavigationButton(
        QStringLiteral("SecondaryNextTabButton"),
        QStringLiteral("ic_fluent_arrow_right_20_regular"),
        tr("右侧下一个标签页"),
        [this] { activateRelativeSecondaryTab(1); });
    commandLayout->addWidget(m_secondaryPreviousTabButton);
    commandLayout->addWidget(m_secondaryNextTabButton);
    m_secondaryToolbarDocumentLabel =
        new QLabel(m_secondaryCommandBar);
    m_secondaryToolbarDocumentLabel->setObjectName(
        QStringLiteral("SecondaryToolbarDocumentName"));
    m_secondaryToolbarDocumentLabel->setMinimumWidth(0);
    m_secondaryToolbarDocumentLabel->setMaximumWidth(260);
    m_secondaryToolbarDocumentLabel->setSizePolicy(
        QSizePolicy::Preferred, QSizePolicy::Preferred);
    commandLayout->addWidget(
        m_secondaryToolbarDocumentLabel);
    commandLayout->addStretch(1);

    const QVector<QPair<LayoutMode, QPair<QString, QString>>> modes = {
        {LayoutMode::Edit,
         {QStringLiteral("ic_fluent_edit_20_regular"),
          QStringLiteral("右侧编辑模式")}},
        {LayoutMode::Preview,
         {QStringLiteral("ic_fluent_eye_20_regular"),
          QStringLiteral("右侧预览模式")}},
        {LayoutMode::Split,
         {QStringLiteral(
              "ic_fluent_layout_column_two_20_regular"),
          QStringLiteral("右侧分屏模式")}},
        {LayoutMode::Live,
         {QStringLiteral("ic_fluent_window_edit_20_regular"),
          QStringLiteral("右侧实时预览模式")}}
    };
    auto* secondaryViewModeSwitcher =
        new QWidget(m_secondaryCommandBar);
    secondaryViewModeSwitcher->setObjectName(
        QStringLiteral("ViewModeSwitcher"));
    secondaryViewModeSwitcher->setFixedHeight(28);
    secondaryViewModeSwitcher->setSizePolicy(
        QSizePolicy::Fixed, QSizePolicy::Fixed);
    auto* secondaryViewModeLayout =
        new QHBoxLayout(secondaryViewModeSwitcher);
    secondaryViewModeLayout->setContentsMargins(2, 2, 2, 2);
    secondaryViewModeLayout->setSpacing(2);
    for (const auto& mode : modes) {
        auto* button =
            new QToolButton(secondaryViewModeSwitcher);
        button->setProperty("viewModeButton", true);
        button->setProperty(
            "viewModeIcon", mode.second.first);
        button->setCheckable(true);
        button->setAutoExclusive(true);
        button->setAutoRaise(true);
        button->setFixedSize(30, 24);
        button->setIconSize(QSize(17, 17));
        button->setToolTip(mode.second.second);
        button->setAccessibleName(mode.second.second);
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        connect(button, &QToolButton::clicked, this,
                [this, mode] {
                    setActiveDocumentView(
                        DocumentView::Secondary);
                    applySecondaryLayoutMode(mode.first);
                });
        m_secondaryViewModeButtons.append(button);
        secondaryViewModeLayout->addWidget(button);
    }
    commandLayout->addWidget(secondaryViewModeSwitcher);
    m_secondaryMoreOptionsButton =
        new QToolButton(m_secondaryCommandBar);
    m_secondaryMoreOptionsButton->setObjectName(
        QStringLiteral("SecondaryMoreOptionsToolbarButton"));
    m_secondaryMoreOptionsButton->setAutoRaise(true);
    m_secondaryMoreOptionsButton->setIcon(themedIcon(
        QStringLiteral("ic_fluent_more_vertical_20_regular"), 16));
    m_secondaryMoreOptionsButton->setIconSize(QSize(16, 16));
    m_secondaryMoreOptionsButton->setFixedSize(28, 26);
    m_secondaryMoreOptionsButton->setToolButtonStyle(
        Qt::ToolButtonIconOnly);
    m_secondaryMoreOptionsButton->setPopupMode(
        QToolButton::InstantPopup);
    m_secondaryMoreOptionsButton->setAccessibleName(tr("更多选项"));
    m_secondaryMoreOptionsButton->setToolTip(tr("更多操作"));
    m_secondaryMoreOptionsButton->setProperty(
        "moreOptionsButton", true);
    commandLayout->addWidget(m_secondaryMoreOptionsButton);
    viewLayout->addWidget(m_secondaryCommandBar);

    m_secondaryTabStrip = new QWidget(this);
    m_secondaryTabStrip->setObjectName(
        QStringLiteral("SecondaryDocumentTabStrip"));
    auto* secondaryTabStripLayout =
        new QHBoxLayout(m_secondaryTabStrip);
    secondaryTabStripLayout->setContentsMargins(
        kSecondaryTabHorizontalInset, 0,
        kSecondaryTabHorizontalInset, 0);
    secondaryTabStripLayout->setSpacing(8);
    m_secondaryTabs = DocumentTabsController::createTabBar(
        m_secondaryTabStrip,
        QStringLiteral("SecondaryDocumentTabs"));
    m_secondaryTabs->setObjectName(
        QStringLiteral("SecondaryDocumentTabs"));
    m_secondaryTabs->setDocumentMode(true);
    m_secondaryTabs->setDrawBase(false);
    m_secondaryTabs->setExpanding(false);
    m_secondaryTabs->setMovable(true);
    m_secondaryTabs->setTabsClosable(false);
    m_secondaryTabs->setUsesScrollButtons(false);
    m_secondaryTabs->setElideMode(Qt::ElideRight);
    m_secondaryTabs->setIconSize(QSize(14, 14));
    m_secondaryTabs->setContextMenuPolicy(
        Qt::CustomContextMenu);
    m_secondaryTabs->setSizePolicy(
        QSizePolicy::Fixed, QSizePolicy::Preferred);
    secondaryTabStripLayout->addWidget(m_secondaryTabs);

    m_secondaryTabsOverflowButton =
        new QToolButton(m_secondaryTabStrip);
    m_secondaryTabsOverflowButton->setObjectName(
        QStringLiteral("SecondaryDocumentTabsOverflowButton"));
    m_secondaryTabsOverflowButton->setAutoRaise(true);
    m_secondaryTabsOverflowButton->setFixedSize(24, 30);
    m_secondaryTabsOverflowButton->setIconSize(QSize(14, 14));
    m_secondaryTabsOverflowButton->setToolButtonStyle(
        Qt::ToolButtonIconOnly);
    m_secondaryTabsOverflowButton->setPopupMode(
        QToolButton::InstantPopup);
    m_secondaryTabsOverflowButton->setIcon(themedIcon(
        QStringLiteral("ic_fluent_chevron_down_20_regular"), 14));
    m_secondaryTabsOverflowButton->setToolTip(
        tr("显示右侧全部标签页"));
    m_secondaryTabsOverflowButton->setAccessibleName(
        tr("显示右侧全部标签页"));
    m_secondaryTabsOverflowMenu =
        new QMenu(m_secondaryTabsOverflowButton);
    m_secondaryTabsOverflowMenu->setObjectName(
        QStringLiteral("SecondaryDocumentTabsOverflowMenu"));
    m_secondaryTabsOverflowButton->setMenu(
        m_secondaryTabsOverflowMenu);
    connect(
        m_secondaryTabsOverflowMenu, &QMenu::aboutToShow,
        this, &MarkdownEditorWindow::rebuildSecondaryOverflowMenu);
    secondaryTabStripLayout->addWidget(
        m_secondaryTabsOverflowButton);
    secondaryTabStripLayout->addStretch(1);
    m_secondaryTabsOverflowButton->hide();
    m_secondaryTabStrip->hide();

    m_secondarySurfaceSplitter =
        new QSplitter(Qt::Horizontal, view);
    m_secondarySurfaceSplitter->setObjectName(
        QStringLiteral("SecondarySurfaceSplitter"));
    m_secondarySurfaceSplitter->setChildrenCollapsible(false);
    m_secondarySurfaceSplitter->setHandleWidth(1);
    m_secondaryEditorPane = new QFrame(
        m_secondarySurfaceSplitter);
    m_secondaryEditorPane->setObjectName(
        QStringLiteral("SecondaryEditorPane"));
    auto* secondaryEditorLayout =
        new QVBoxLayout(m_secondaryEditorPane);
    secondaryEditorLayout->setContentsMargins(0, 0, 0, 0);
    secondaryEditorLayout->setSpacing(0);
    m_secondaryEditor = new MarkdownTextEdit(
        m_secondaryEditorPane);
    m_secondaryEditor->setObjectName(
        QStringLiteral("SecondaryMarkdownEditor"));
    m_secondaryEditor->setPlaceholderText(
        tr("将文档移动到右侧视图后即可在此编辑。"));
    m_secondaryEditor->setBaseFont(m_editor->font());
    m_secondaryEditor->setReadOnly(true);
    secondaryEditorLayout->addWidget(m_secondaryEditor);
    m_secondaryPreviewPane = new QFrame(
        m_secondarySurfaceSplitter);
    m_secondaryPreviewPane->setObjectName(
        QStringLiteral("SecondaryPreviewPane"));
    auto* secondaryPreviewLayout =
        new QVBoxLayout(m_secondaryPreviewPane);
    secondaryPreviewLayout->setContentsMargins(0, 0, 0, 0);
    secondaryPreviewLayout->setSpacing(0);
    m_secondaryPreviewCoordinator = new PreviewCoordinator(
        m_runtime, this, m_secondaryPreviewPane, this);
    if (m_previewCoordinator) {
        m_secondaryPreviewCoordinator->setBackend(
            m_previewCoordinator->backend());
        m_secondaryPreviewCoordinator->applyStyle(
            PreviewThemeStyle::load(m_darkTheme));
    }
    secondaryPreviewLayout->addWidget(
        m_secondaryPreviewCoordinator->widget());
    m_secondarySurfaceSplitter->addWidget(
        m_secondaryEditorPane);
    m_secondarySurfaceSplitter->addWidget(
        m_secondaryPreviewPane);
    m_secondarySurfaceSplitter->setStretchFactor(0, 7);
    m_secondarySurfaceSplitter->setStretchFactor(1, 9);
    m_secondarySurfaceSplitter->setSizes({320, 400});
    viewLayout->addWidget(
        m_secondarySurfaceSplitter, 1);
    m_documentViewSplitter->addWidget(view);
    m_documentViewSplitter->setStretchFactor(0, 1);
    m_documentViewSplitter->setStretchFactor(1, 1);
    connect(
        m_documentViewSplitter, &QSplitter::splitterMoved,
        this, [this] {
            updateDocumentTabAlignment();
        });
    view->hide();

    connect(
        m_secondaryTabs, &QTabBar::currentChanged,
        this, [this](int index) {
            if (!m_switchingSecondaryDocument
                && index >= 0) {
                const quint64 tabId =
                    m_secondaryTabs->tabData(index)
                        .toULongLong();
                const int secondaryIndex =
                    m_secondaryTabIds.indexOf(tabId);
                if (secondaryIndex >= 0) {
                    activateSecondaryTab(secondaryIndex);
                }
                setActiveDocumentView(DocumentView::Secondary);
            }
        });
    connect(
        m_secondaryTabs, &QTabBar::tabBarClicked,
        this, [this](int) {
            setActiveDocumentView(
                DocumentView::Secondary);
        });
    connect(
        m_secondaryTabs, &QTabBar::tabMoved,
        this, [this](int from, int to) {
            if (m_rebuildingSecondaryTabs
                || from == to
                || from < 0 || to < 0
                || from >= m_secondaryVisibleTabIds.size()
                || to >= m_secondaryVisibleTabIds.size()) {
                return;
            }
            QVector<quint64> reordered =
                m_secondaryVisibleTabIds;
            const quint64 movedId = reordered.takeAt(from);
            reordered.insert(to, movedId);
            const QSet<quint64> displayed(
                reordered.cbegin(), reordered.cend());
            int position = 0;
            for (quint64& tabId : m_secondaryTabIds) {
                if (displayed.contains(tabId)) {
                    tabId = reordered.at(position++);
                }
            }
            m_secondaryVisibleTabIds = reordered;
            QTimer::singleShot(
                0, this, [this] {
                    rebuildSecondaryTabBar(
                        m_secondaryActiveTabId);
                });
        });
    connect(
        m_secondaryTabs, &QWidget::customContextMenuRequested,
        this, [this](const QPoint& position) {
            const int visibleIndex =
                m_secondaryTabs->tabAt(position);
            if (visibleIndex < 0) {
                return;
            }
            const quint64 tabId =
                m_secondaryTabs->tabData(visibleIndex)
                    .toULongLong();
            const int secondaryIndex =
                m_secondaryTabIds.indexOf(tabId);
            if (secondaryIndex < 0) {
                return;
            }
            activateSecondaryTab(secondaryIndex);
            setActiveDocumentView(DocumentView::Secondary);
            QMenu menu(m_secondaryTabs);
            populateSecondaryTabContextMenu(
                menu, secondaryIndex);
            menu.exec(
                m_secondaryTabs->mapToGlobal(position));
        });
    connect(
        m_secondaryEditor, &QPlainTextEdit::textChanged,
        this, [this] {
            if (m_switchingSecondaryDocument) {
                return;
            }
            const int index =
                m_documentWorkspace->indexOfDocument(
                    m_secondaryEditor->document());
            if (index < 0) {
                return;
            }
            DocumentTab* tab = m_documentWorkspace->at(index);
            if (!tab || tab->loading
                || !DocumentTypes::isEditable(tab->type)) {
                return;
            }
            tab->dirty = true;
            m_documentTabsController->updateTab(index);
            const int secondaryIndex =
                secondaryTabIndexForId(tab->id);
            const int visibleSecondaryIndex =
                m_secondaryVisibleTabIds.indexOf(tab->id);
            if (secondaryIndex >= 0
                && visibleSecondaryIndex >= 0
                && m_secondaryTabs) {
                const QString title = tab->title.isEmpty()
                    ? tr("未命名.md") : tab->title;
                m_secondaryTabs->setTabText(
                    visibleSecondaryIndex,
                    title + QStringLiteral(" *"));
                DocumentTabsController::updateTabCloseButton(
                    qobject_cast<QToolButton*>(
                        m_secondaryTabs->tabButton(
                            visibleSecondaryIndex,
                            QTabBar::RightSide)),
                    true);
            }
            updateWindowTitle();
            updateDocumentStatus();
            updateSecondaryLayout();
            scheduleSecondaryPreview();
            if (m_activeView == DocumentView::Secondary) {
                m_outlineNeedsRefresh = true;
                if (m_outlineDock
                    && m_outlineDock->isVisible()
                    && m_outlineTimer) {
                    m_outlineTimer->start(350);
                }
                scheduleLinkRelations();
            }
        });
    connect(
        m_secondaryEditor,
        &MarkdownTextEdit::imagePasteRequested,
        this, &MarkdownEditorWindow::insertClipboardImage);
}

int MarkdownEditorWindow::secondaryTabIndexForId(
    quint64 tabId) const
{
    return m_secondaryTabIds.indexOf(tabId);
}

DocumentWorkspace::Tab*
MarkdownEditorWindow::documentTabForView(
    DocumentView view) const
{
    if (view == DocumentView::Secondary
        && m_secondaryActiveTabId != 0) {
        const int index =
            m_documentWorkspace->indexOfId(
                m_secondaryActiveTabId);
        if (index >= 0) {
            return m_documentWorkspace->at(index);
        }
    }
    return m_documentWorkspace->currentIndex() >= 0
        ? m_documentWorkspace->at(
              m_documentWorkspace->currentIndex())
        : nullptr;
}

DocumentWorkspace::Tab*
MarkdownEditorWindow::activeDocumentTab() const
{
    return documentTabForView(m_activeView);
}

void MarkdownEditorWindow::activateDocumentTabForCommand(
    int index)
{
    const DocumentTab* tab =
        index >= 0 && index < m_documentWorkspace->count()
        ? m_documentWorkspace->at(index) : nullptr;
    if (!tab) {
        return;
    }
    if (m_secondaryTabIds.contains(tab->id)) {
        m_secondaryActiveTabId = tab->id;
        refreshSecondaryTabs(tab->id);
        setActiveDocumentView(DocumentView::Secondary);
        if (m_secondaryEditor) {
            m_secondaryEditor->setFocus();
        }
        return;
    }
    activateDocumentTab(index);
}

MarkdownTextEdit*
MarkdownEditorWindow::activeTextEditor() const
{
    return m_activeView == DocumentView::Secondary
        && m_secondaryEditor
        ? m_secondaryEditor : m_editor;
}

void MarkdownEditorWindow::refreshPrimaryTabMembership()
{
    if (m_documentTabsController) {
        m_documentTabsController->setHiddenTabIds(
            m_secondaryOnlyTabIds);
    }
    const bool hasPrimaryDocuments =
        m_documentWorkspace->count()
            > m_secondaryOnlyTabIds.size();
    if (m_splitter && m_secondaryView) {
        if (m_secondaryView->isVisible()) {
            m_splitter->setVisible(
                hasPrimaryDocuments
                && m_documentWorkspace->currentIndex() >= 0);
        } else if (hasPrimaryDocuments) {
            m_splitter->show();
        }
    }
}

void MarkdownEditorWindow::refreshSecondaryTabs(
    quint64 preferredTabId)
{
    if (!m_secondaryTabs || !m_secondaryEditor) {
        return;
    }
    QVector<quint64> validIds;
    validIds.reserve(m_secondaryTabIds.size());
    for (quint64 id : m_secondaryTabIds) {
        if (m_documentWorkspace->indexOfId(id) >= 0) {
            validIds.append(id);
        } else {
            m_secondaryOnlyTabIds.remove(id);
        }
    }
    m_secondaryTabIds = validIds;
    if (preferredTabId == 0) {
        preferredTabId = m_secondaryActiveTabId;
    }
    int selected = m_secondaryTabIds.indexOf(preferredTabId);
    if (selected < 0 && !m_secondaryTabIds.isEmpty()) {
        selected = 0;
    }
    m_secondaryActiveTabId = selected >= 0
        ? m_secondaryTabIds.at(selected) : 0;
    rebuildSecondaryTabBar(m_secondaryActiveTabId);
    if (selected >= 0) {
        activateSecondaryTab(selected);
    } else {
        m_switchingSecondaryDocument = true;
        m_secondaryEditor->setDocument(
            new QTextDocument(m_secondaryEditor));
        m_switchingSecondaryDocument = false;
    }
    const bool wasVisible =
        m_secondaryView->isVisible();
    const bool visible = !m_secondaryTabIds.isEmpty();
    m_secondaryView->setVisible(visible);
    m_secondaryTabStrip->setVisible(visible);
    m_secondaryTabs->setVisible(visible);
    if (visible && !wasVisible && m_documentViewSplitter) {
        const int total = qMax(
            m_documentViewSplitter->width(), 700);
        m_documentViewSplitter->setSizes(
            {total / 2, total - total / 2});
        m_secondaryTabStrip->raise();
    }
    refreshPrimaryTabMembership();
    if (!visible) {
        setActiveDocumentView(DocumentView::Primary);
    }
    if (m_documentWorkspace->currentIndex() >= 0) {
        updateActiveDocumentLayout();
    }
    if (!visible && wasVisible
        && isPreviewVisible()) {
        m_previewStale = true;
        renderPreview();
    }
    updateSecondaryLayout();
    if (visible) {
        scheduleSecondaryPreview();
    }
    QTimer::singleShot(
        0, this,
        &MarkdownEditorWindow::updateDocumentTabAlignment);
}

void MarkdownEditorWindow::rebuildSecondaryTabBar(
    quint64 preferredTabId)
{
    if (!m_secondaryTabs || !m_secondaryTabStrip) {
        return;
    }
    if (!m_secondaryTabIds.contains(preferredTabId)) {
        preferredTabId = m_secondaryActiveTabId;
    }
    if (!m_secondaryTabIds.contains(preferredTabId)
        && !m_secondaryTabIds.isEmpty()) {
        preferredTabId = m_secondaryTabIds.first();
    }

    constexpr int kMinimumTabWidth = 100;
    constexpr int kMaximumTabWidth = 220;
    constexpr int kTabChromeWidth = 80;
    constexpr int kOverflowButtonWidth = 24;
    constexpr int kOverflowButtonGap = 8;
    const QFontMetrics metrics(m_secondaryTabs->font());
    QVector<int> widths;
    int totalWidth = 0;
    for (quint64 id : m_secondaryTabIds) {
        const int workspaceIndex =
            m_documentWorkspace->indexOfId(id);
        const DocumentTab* tab = workspaceIndex >= 0
            ? m_documentWorkspace->at(workspaceIndex)
            : nullptr;
        const QString title = tab && !tab->title.isEmpty()
            ? tab->title : tr("未命名.md");
        const int width = qBound(
            kMinimumTabWidth,
            metrics.horizontalAdvance(
                title + QStringLiteral(" *"))
                + kTabChromeWidth,
            kMaximumTabWidth);
        widths.append(width);
        totalWidth += width;
    }

    const int stripLimit =
        m_secondaryTabAvailableWidth > 0
            ? qMax(
                  0, m_secondaryTabAvailableWidth
                         - 2 * kSecondaryTabHorizontalInset)
            : 640;
    const bool needsOverflow =
        m_secondaryTabIds.size() > 1
        && totalWidth > stripLimit;
    QVector<quint64> visibleIds;
    if (!needsOverflow) {
        visibleIds = m_secondaryTabIds;
    } else {
        const int tabBudget = qMax(
            0, stripLimit - kOverflowButtonGap
                - kOverflowButtonWidth);
        const int activeIndex =
            qMax(0, m_secondaryTabIds.indexOf(preferredTabId));
        visibleIds.append(m_secondaryTabIds.at(activeIndex));
        int usedWidth = widths.at(activeIndex);
        for (int index = activeIndex - 1; index >= 0; --index) {
            if (usedWidth + widths.at(index) > tabBudget) {
                break;
            }
            usedWidth += widths.at(index);
            visibleIds.prepend(m_secondaryTabIds.at(index));
        }
        for (int index = activeIndex + 1;
             index < m_secondaryTabIds.size(); ++index) {
            if (usedWidth + widths.at(index) > tabBudget) {
                break;
            }
            usedWidth += widths.at(index);
            visibleIds.append(m_secondaryTabIds.at(index));
        }
    }

    const QIcon closeIcon = themedIcon(
        QStringLiteral("ic_fluent_dismiss_12_regular"), 12);
    m_rebuildingSecondaryTabs = true;
    m_switchingSecondaryDocument = true;
    {
        const QSignalBlocker blocker(m_secondaryTabs);
        while (m_secondaryTabs->count() > 0) {
            m_secondaryTabs->removeTab(
                m_secondaryTabs->count() - 1);
        }
        m_secondaryVisibleTabIds = visibleIds;
        for (quint64 id : visibleIds) {
            const int workspaceIndex =
                m_documentWorkspace->indexOfId(id);
            DocumentTab* tab = workspaceIndex >= 0
                ? m_documentWorkspace->at(workspaceIndex)
                : nullptr;
            if (!tab) {
                continue;
            }
            const QString title = tab->title.isEmpty()
                ? tr("未命名.md") : tab->title;
            const int visibleIndex = m_secondaryTabs->addTab(
                DocumentTabsController::tabIcon(*tab),
                tab->dirty
                    ? title + QStringLiteral(" *")
                    : title);
            m_secondaryTabs->setTabData(
                visibleIndex,
                QVariant::fromValue<qulonglong>(id));
            m_secondaryTabs->setTabToolTip(
                visibleIndex,
                tab->filePath.isEmpty()
                    ? title
                    : QDir::toNativeSeparators(tab->filePath));
            QToolButton* closeButton =
                DocumentTabsController::createTabCloseButton(
                    m_secondaryTabs, tab->dirty);
            m_secondaryTabs->setTabButton(
                visibleIndex, QTabBar::RightSide, closeButton);
            connect(
                closeButton, &QToolButton::clicked,
                this, [this, id] {
                    const int secondaryIndex =
                        secondaryTabIndexForId(id);
                    if (secondaryIndex >= 0) {
                        closeSecondaryTab(secondaryIndex);
                    }
                });
        }
        m_secondaryTabs->setCurrentIndex(
            visibleIds.indexOf(preferredTabId));
    }
    m_switchingSecondaryDocument = false;
    m_rebuildingSecondaryTabs = false;

    m_secondaryTabsOverflowButton->setVisible(needsOverflow);
    const int overflowCost = needsOverflow
        ? kOverflowButtonGap + kOverflowButtonWidth : 0;
    int tabWidth =
        qMax(0, m_secondaryTabs->sizeHint().width());
    for (int index = 0;
         index < m_secondaryTabs->count(); ++index) {
        tabWidth = qMax(
            tabWidth,
            m_secondaryTabs->tabRect(index).right() + 9);
    }
    if (m_secondaryTabAvailableWidth > 0) {
        tabWidth = qMin(
            tabWidth,
            qMax(0, stripLimit
                         - overflowCost));
    }
    m_secondaryTabs->setFixedWidth(tabWidth);
}

void MarkdownEditorWindow::rebuildSecondaryOverflowMenu()
{
    if (!m_secondaryTabsOverflowMenu) {
        return;
    }
    m_secondaryTabsOverflowMenu->clear();
    const QIcon closeIcon = themedIcon(
        QStringLiteral("ic_fluent_dismiss_12_regular"), 12);
    for (int index = 0;
         index < m_secondaryTabIds.size(); ++index) {
        const quint64 id = m_secondaryTabIds.at(index);
        const int workspaceIndex =
            m_documentWorkspace->indexOfId(id);
        const DocumentTab* tab = workspaceIndex >= 0
            ? m_documentWorkspace->at(workspaceIndex)
            : nullptr;
        if (!tab) {
            continue;
        }
        const QString title = tab->title.isEmpty()
            ? tr("未命名.md") : tab->title;
        const QString displayTitle = tab->dirty
            ? title + QStringLiteral(" *") : title;
        const SecondaryOverflowButtons buttons =
            addSecondaryOverflowTabAction(
                *m_secondaryTabsOverflowMenu,
                DocumentTabsController::tabIcon(*tab),
                displayTitle,
                closeIcon,
                id == m_secondaryActiveTabId);
        buttons.select->setProperty(
            "nebulaSecondaryTabIndex", index);
        buttons.close->setProperty(
            "nebulaSecondaryTabIndex", index);
        QAction* action =
            m_secondaryTabsOverflowMenu
                ->actions().constLast();
        connect(
            action, &QAction::triggered, this,
            [this, index] {
                if (index < 0
                    || index >= m_secondaryTabIds.size()) {
                    return;
                }
                const quint64 id =
                    m_secondaryTabIds.at(index);
                activateSecondaryTab(index);
                rebuildSecondaryTabBar(id);
                setActiveDocumentView(
                    DocumentView::Secondary);
            });
        connect(
            buttons.select, &QToolButton::clicked,
            m_secondaryTabsOverflowMenu,
            [this, action] {
                m_secondaryTabsOverflowMenu->close();
                action->trigger();
            });
        connect(
            buttons.close, &QToolButton::clicked,
            this, [this, index] {
                m_secondaryTabsOverflowMenu->close();
                if (index >= 0
                    && index < m_secondaryTabIds.size()) {
                    closeSecondaryTab(index);
                }
            });
    }
}

void MarkdownEditorWindow::populateSecondaryTabContextMenu(
    QMenu& menu, int secondaryIndex)
{
    if (secondaryIndex < 0
        || secondaryIndex >= m_secondaryTabIds.size()) {
        return;
    }
    const quint64 tabId =
        m_secondaryTabIds.at(secondaryIndex);
    const int workspaceIndex =
        m_documentWorkspace->indexOfId(tabId);
    const DocumentTab* tab = workspaceIndex >= 0
        ? m_documentWorkspace->at(workspaceIndex) : nullptr;
    if (!tab) {
        return;
    }
    const bool editable =
        DocumentTypes::isEditable(tab->type);
    const QString path =
        editable || DocumentTypes::isReadOnlyFile(tab->type)
            ? tab->filePath : QString();

    const auto closeTabsById =
        [this](const QSet<quint64>& ids) {
            const QVector<quint64> pending(ids.cbegin(), ids.cend());
            for (quint64 id : pending) {
                const int index = m_secondaryTabIds.indexOf(id);
                if (index >= 0) {
                    closeSecondaryTab(index);
                }
            }
        };

    QAction* close = menu.addAction(tr("关闭标签页"));
    QAction* closeAll =
        menu.addAction(tr("关闭所有标签页"));
    QAction* closeOthers =
        menu.addAction(tr("关闭其他标签页"));
    QAction* closeLeft =
        menu.addAction(tr("关闭左侧标签页"));
    QAction* closeRight =
        menu.addAction(tr("关闭右侧标签页"));
    closeLeft->setEnabled(secondaryIndex > 0);
    closeRight->setEnabled(
        secondaryIndex + 1 < m_secondaryTabIds.size());
    closeOthers->setEnabled(
        m_secondaryTabIds.size() > 1);

    QAction* moveBack =
        menu.addAction(tr("移动到另一侧视图"));
    moveBack->setObjectName(
        QStringLiteral("TabMoveToOtherViewAction"));
    moveBack->setEnabled(editable);

    menu.addSeparator();
    QAction* saveAs = menu.addAction(
        themedIcon(
            QStringLiteral("ic_fluent_save_edit_20_regular"), 16),
        tr("另存为..."));
    QAction* exportHtml = menu.addAction(
        themedIcon(
            QStringLiteral("ic_fluent_document_20_regular"), 16),
        tr("导出 HTML..."));
    QAction* exportPdf = menu.addAction(
        themedIcon(
            QStringLiteral("ic_fluent_print_20_regular"), 16),
        tr("导出 PDF..."));
    QAction* exportWord = menu.addAction(
        themedIcon(
            QStringLiteral("ic_fluent_document_20_regular"), 16),
        tr("导出 Word..."));
    saveAs->setObjectName(QStringLiteral("TabSaveAsAction"));
    exportHtml->setObjectName(
        QStringLiteral("TabExportHtmlAction"));
    exportPdf->setObjectName(
        QStringLiteral("TabExportPdfAction"));
    exportWord->setObjectName(
        QStringLiteral("TabExportWordAction"));
    saveAs->setEnabled(editable);
    exportHtml->setEnabled(editable);
    exportPdf->setEnabled(editable);
    exportWord->setEnabled(editable);

    menu.addSeparator();
    QAction* copyPath = menu.addAction(tr("复制路径"));
    QAction* openPath = menu.addAction(tr("打开所在路径"));
    copyPath->setEnabled(!path.isEmpty());
    openPath->setEnabled(
        !path.isEmpty() && QFileInfo::exists(path));

    menu.addSeparator();
    QAction* rename = menu.addAction(
        themedIcon(
            QStringLiteral("ic_fluent_rename_20_regular"), 16),
        tr("重命名"));
    rename->setObjectName(QStringLiteral("TabRenameFileAction"));
    rename->setEnabled(
        !path.isEmpty() && QFileInfo::exists(path));

    menu.addSeparator();
    QWidgetAction* deleteFile = addSecondaryDangerAction(
        menu, tr("删除文件"),
        QStringLiteral("TabDeleteFileAction"),
        Nebula::Icons::icon(
            QStringLiteral("ic_fluent_delete_20_regular"),
            16, QColor(QStringLiteral("#F05B62"))));
    deleteFile->setEnabled(
        !path.isEmpty() && QFileInfo::exists(path));
    deleteFile->defaultWidget()->setEnabled(
        deleteFile->isEnabled());

    connect(close, &QAction::triggered, this,
            [this, secondaryIndex] {
                closeSecondaryTab(secondaryIndex);
            });
    connect(closeAll, &QAction::triggered, this,
            [this, closeTabsById] {
                QSet<quint64> ids;
                for (quint64 id : m_secondaryTabIds) {
                    ids.insert(id);
                }
                closeTabsById(ids);
            });
    connect(closeOthers, &QAction::triggered, this,
            [this, closeTabsById, tabId] {
                QSet<quint64> ids;
                for (quint64 id : m_secondaryTabIds) {
                    if (id != tabId) {
                        ids.insert(id);
                    }
                }
                closeTabsById(ids);
            });
    connect(closeLeft, &QAction::triggered, this,
            [this, closeTabsById, secondaryIndex] {
                QSet<quint64> ids;
                for (int index = 0;
                     index < secondaryIndex
                         && index < m_secondaryTabIds.size();
                     ++index) {
                    ids.insert(m_secondaryTabIds.at(index));
                }
                closeTabsById(ids);
            });
    connect(closeRight, &QAction::triggered, this,
            [this, closeTabsById, secondaryIndex] {
                QSet<quint64> ids;
                for (int index = secondaryIndex + 1;
                     index < m_secondaryTabIds.size(); ++index) {
                    ids.insert(m_secondaryTabIds.at(index));
                }
                closeTabsById(ids);
            });
    connect(moveBack, &QAction::triggered, this,
            [this, secondaryIndex] {
                moveSecondaryTabToPrimaryView(secondaryIndex);
            });
    const auto activateSecondaryCommand =
        [this, tabId] {
            m_activeView = DocumentView::Secondary;
            m_secondaryActiveTabId = tabId;
        };
    connect(saveAs, &QAction::triggered, this,
            [this, activateSecondaryCommand] {
                activateSecondaryCommand();
                saveDocumentAs();
                refreshSecondaryTabs(m_secondaryActiveTabId);
            });
    connect(exportHtml, &QAction::triggered, this,
            [this, activateSecondaryCommand, exportHtml] {
                Q_UNUSED(exportHtml)
                activateSecondaryCommand();
                MarkdownEditorWindow::exportHtml();
            });
    connect(exportPdf, &QAction::triggered, this,
            [this, activateSecondaryCommand, exportPdf] {
                Q_UNUSED(exportPdf)
                activateSecondaryCommand();
                MarkdownEditorWindow::exportPdf();
            });
    connect(exportWord, &QAction::triggered, this,
            [this, activateSecondaryCommand, exportWord] {
                Q_UNUSED(exportWord)
                activateSecondaryCommand();
                MarkdownEditorWindow::exportWord();
            });
    connect(copyPath, &QAction::triggered, this,
            [path] {
                QApplication::clipboard()->setText(
                    QDir::toNativeSeparators(path));
            });
    connect(openPath, &QAction::triggered, this,
            [this, path] {
                openPathLocation(path);
            });
    connect(rename, &QAction::triggered, this,
            [this, workspaceIndex] {
                renameDocumentFile(workspaceIndex);
            });
    connect(deleteFile, &QAction::triggered, this,
            [this, workspaceIndex] {
                deleteDocumentFile(workspaceIndex);
            });
}

void MarkdownEditorWindow::activateSecondaryTab(int visibleIndex)
{
    if (!m_secondaryTabs || !m_secondaryEditor
        || visibleIndex < 0
        || visibleIndex >= m_secondaryTabIds.size()) {
        return;
    }
    if (m_secondarySelectionTranslationController) {
        m_secondarySelectionTranslationController->dismiss();
    }
    const quint64 previousId = m_secondaryActiveTabId;
    if (previousId != 0
        && previousId != m_secondaryTabIds.at(visibleIndex)) {
        const int previousIndex =
            m_documentWorkspace->indexOfId(previousId);
        if (previousIndex >= 0) {
            if (DocumentTab* previous =
                    m_documentWorkspace->at(previousIndex)) {
                previous->cursorPosition =
                    m_secondaryEditor->textCursor().position();
                previous->scrollValue =
                    m_secondaryEditor->verticalScrollBar()->value();
            }
        }
    }
    const quint64 tabId = m_secondaryTabIds.at(visibleIndex);
    const int workspaceIndex =
        m_documentWorkspace->indexOfId(tabId);
    DocumentTab* tab = workspaceIndex >= 0
        ? m_documentWorkspace->at(workspaceIndex) : nullptr;
    if (!tab) {
        return;
    }
    m_switchingSecondaryDocument = true;
    m_secondaryActiveTabId = tabId;
    m_secondaryEditor->setDocument(tab->document);
    m_secondaryEditor->setReadOnly(
        !DocumentTypes::isEditable(tab->type)
        || tab->loading);
    m_secondaryEditor->refreshZoom();
    QTextCursor cursor(tab->document);
    cursor.setPosition(qBound(
        0, tab->cursorPosition,
        qMax(0, tab->document->characterCount() - 1)));
    m_secondaryEditor->setTextCursor(cursor);
    m_secondaryEditor->verticalScrollBar()->setValue(
        tab->scrollValue);
    m_switchingSecondaryDocument = false;
    m_secondaryPreviewStale = true;
    m_secondaryRenderTimer->stop();
    updateSecondaryLayout();
    updateWindowTitle();
    updateDocumentStatus();
    refreshActiveViewInformationDocks();
    if (isSecondaryPreviewVisible()) {
        scheduleSecondaryPreview();
    }
}

void MarkdownEditorWindow::setActiveDocumentView(DocumentView view)
{
    if (view == DocumentView::Secondary
        && (!m_secondaryView
            || !m_secondaryView->isVisible())) {
        view = DocumentView::Primary;
    }
    const bool viewChanged = m_activeView != view;
    m_activeView = view;
    syncDevToolsActionState();
    updateViewModeButtons();
    updateWindowTitle();
    updateDocumentStatus();
    if (viewChanged) {
        refreshActiveViewInformationDocks();
    }
}

void MarkdownEditorWindow::moveTabToSecondaryView(int index)
{
    if (index < 0 || index >= m_documentWorkspace->count()) {
        return;
    }
    DocumentTab* tab = m_documentWorkspace->at(index);
    if (!tab || !DocumentTypes::isEditable(tab->type)) {
        return;
    }
    if (m_secondaryTabIds.isEmpty()) {
        m_secondaryLayoutMode =
            m_layoutMode == LayoutMode::Live
                ? LayoutMode::Split : m_layoutMode;
    }
    if (!m_secondaryTabIds.contains(tab->id)) {
        m_secondaryTabIds.append(tab->id);
    }
    m_secondaryOnlyTabIds.insert(tab->id);

    QVector<int> remainingPrimary;
    for (int candidate = 0;
         candidate < m_documentWorkspace->count();
         ++candidate) {
        DocumentTab* item =
            m_documentWorkspace->at(candidate);
        if (item && !m_secondaryOnlyTabIds.contains(item->id)) {
            remainingPrimary.append(candidate);
        }
    }
    if (index == m_documentWorkspace->currentIndex()) {
        if (!remainingPrimary.isEmpty()) {
            int next = remainingPrimary.first();
            for (int candidate : remainingPrimary) {
                if (candidate > index) {
                    next = candidate;
                    break;
                }
            }
            activateDocumentTab(next);
        } else {
            m_splitter->hide();
            m_switchingDocument = true;
            m_editor->setDocument(
                new QTextDocument(m_editor));
            m_switchingDocument = false;
            m_documentWorkspace->setCurrentIndex(-1);
        }
    }
    refreshSecondaryTabs(tab->id);
    m_documentTabsController->refreshTabs();
    setActiveDocumentView(DocumentView::Secondary);
    m_secondaryEditor->setFocus();
    showStatusMessage(
        tr("已将“%1”移动到右侧视图").arg(tab->title), 2200);
}

void MarkdownEditorWindow::moveSecondaryTabToPrimaryView(
    int visibleIndex)
{
    if (visibleIndex < 0
        || visibleIndex >= m_secondaryTabIds.size()) {
        return;
    }
    const quint64 tabId = m_secondaryTabIds.takeAt(visibleIndex);
    m_secondaryOnlyTabIds.remove(tabId);
    refreshPrimaryTabMembership();
    const int workspaceIndex =
        m_documentWorkspace->indexOfId(tabId);
    if (workspaceIndex >= 0) {
        m_splitter->show();
        activateDocumentTab(workspaceIndex);
        m_documentTabsController->refreshTabs();
        m_documentTabsController->selectTab(workspaceIndex);
    }
    refreshSecondaryTabs();
    setActiveDocumentView(DocumentView::Primary);
    m_editor->setFocus();
}

bool MarkdownEditorWindow::maybeSaveSecondaryTab(
    int workspaceIndex)
{
    DocumentTab* tab = workspaceIndex >= 0
        && workspaceIndex < m_documentWorkspace->count()
        ? m_documentWorkspace->at(workspaceIndex) : nullptr;
    if (!tab || !tab->dirty) {
        return true;
    }
    const QMessageBox::StandardButton choice =
        QMessageBox::warning(
            this, tr("文档尚未保存"),
            tr("要保存对“%1”的修改吗？").arg(tab->title),
            QMessageBox::Save | QMessageBox::Discard
                | QMessageBox::Cancel,
            QMessageBox::Save);
    if (choice == QMessageBox::Save) {
        const quint64 previousId = m_secondaryActiveTabId;
        const DocumentView previousView = m_activeView;
        m_activeView = DocumentView::Secondary;
        m_secondaryActiveTabId = tab->id;
        const bool saved = saveDocument();
        if (saved) {
            refreshSecondaryTabs(tab->id);
        } else {
            m_secondaryActiveTabId = previousId;
            m_activeView = previousView;
        }
        return saved;
    }
    return choice == QMessageBox::Discard;
}

void MarkdownEditorWindow::closeSecondaryTab(int visibleIndex)
{
    if (visibleIndex < 0
        || visibleIndex >= m_secondaryTabIds.size()) {
        return;
    }
    const quint64 tabId = m_secondaryTabIds.at(visibleIndex);
    const int workspaceIndex =
        m_documentWorkspace->indexOfId(tabId);
    if (workspaceIndex < 0) {
        refreshSecondaryTabs();
        return;
    }
    if (!maybeSaveSecondaryTab(workspaceIndex)) {
        return;
    }
    DocumentTab* tab = m_documentWorkspace->at(workspaceIndex);
    m_secondaryTabIds.removeAt(visibleIndex);
    m_secondaryOnlyTabIds.remove(tabId);
    if (m_secondaryEditor->document() == tab->document) {
        m_switchingSecondaryDocument = true;
        m_secondaryEditor->setDocument(
            new QTextDocument(m_secondaryEditor));
        m_switchingSecondaryDocument = false;
    }
    m_documentWorkspace->removeAt(workspaceIndex);
    m_documentTabsController->refreshTabs();
    refreshSecondaryTabs();
    if (m_documentWorkspace->isEmpty()) {
        showEmptyWorkspace();
        return;
    }
    updateWindowTitle();
    updateDocumentStatus();
}

bool MarkdownEditorWindow::ensureLiveEditor()
{
    if (m_liveEditor || !m_editorStack) {
        return m_liveEditor != nullptr;
    }
    m_liveEditor = new LiveEditorController(
        m_editorStack, this);
    if (!m_liveEditor->widget()) {
        delete m_liveEditor;
        m_liveEditor = nullptr;
        showStatusMessage(
            tr("Live Editor 需要 WebEngine 套件插件。"), 3500);
        return false;
    }
    m_liveEditor->widget()->setObjectName(
        QStringLiteral("LiveMarkdownEditor"));
    connect(m_liveEditor, &LiveEditorController::textChanged,
            this, &MarkdownEditorWindow::handleLiveEditorText);
    connect(
        m_liveEditor, &LiveEditorController::selectionChanged,
        this, [this](
                      int anchor, int head,
                      int popupX, int popupY) {
            m_liveSelectionAnchor = anchor;
            m_liveSelectionHead = head;
            syncLiveSelectionToSource();
            if (!m_selectionTranslationController) {
                return;
            }
            const bool hasSelection = anchor != head
                && m_selectionTranslationAction
                && m_selectionTranslationAction->isChecked()
                && !m_switchingDocument;
            if (!hasSelection) {
                m_selectionTranslationController->dismiss();
                return;
            }
            const QString selected =
                m_editor->textCursor().selectedText()
                    .replace(
                        QChar::ParagraphSeparator,
                        QLatin1Char('\n'));
            if (selected.isEmpty()) {
                m_selectionTranslationController->dismiss();
                return;
            }
            QWidget* liveWidget = m_liveEditor->widget();
            const QPoint globalPosition = liveWidget
                ? liveWidget->mapToGlobal(
                      QPoint(popupX, popupY + 6))
                : QCursor::pos();
            m_selectionTranslationController->showPopupForText(
                selected, globalPosition, false);
        });
    connect(
        m_liveEditor, &LiveEditorController::historyChanged,
        this, [this](bool canUndo, bool canRedo) {
            if (m_formatToolBar) {
                m_formatToolBar->setLiveHistoryState(
                    canUndo, canRedo);
            }
        });
    connect(
        m_liveEditor, &LiveEditorController::hostCommandRequested,
        this, [this](
                      const QString& command,
                      const QVariant& argument) {
            FormattingCommand target;
            if (command == QStringLiteral("bold")) {
                target = FormattingCommand::Bold;
            } else if (command == QStringLiteral("italic")) {
                target = FormattingCommand::Italic;
            } else if (command == QStringLiteral("strike")) {
                target = FormattingCommand::Strike;
            } else if (command == QStringLiteral("inlineCode")) {
                target = FormattingCommand::InlineCode;
            } else if (command == QStringLiteral("highlight")) {
                target = FormattingCommand::Highlight;
            } else if (command == QStringLiteral("link")) {
                target = FormattingCommand::Link;
            } else if (command == QStringLiteral("wikiLink")) {
                target = FormattingCommand::WikiLink;
            } else if (command == QStringLiteral("image")) {
                target = FormattingCommand::Image;
            } else {
                return;
            }
            handleLiveFormattingCommand(target, argument);
        });
    connect(
        m_liveEditor, &LiveEditorController::imagePasted,
        this, [this](
                      const QString& mimeType,
                      const QString& base64) {
            Q_UNUSED(mimeType);
            const QImage image = QImage::fromData(
                QByteArray::fromBase64(base64.toLatin1()));
            if (!image.isNull()) {
                insertClipboardImage(image);
            }
        });
    connect(
        m_liveEditor,
        &LiveEditorController::wikiLinkActivated,
        this, [this](const QString& target) {
            openWikiLink(
                target.section(QLatin1Char('#'), 0, 0).trimmed(),
                target.section(
                    QLatin1Char('#'), 1).trimmed());
        });
    connect(
        m_liveEditor,
        &LiveEditorController::documentLinkActivated,
        this, &MarkdownEditorWindow::openDocumentLink);
    connect(m_liveEditor, &LiveEditorController::ready,
            this, [this] {
                if (m_layoutMode == LayoutMode::Live) {
                    syncLiveEditorFromSource();
                }
            });
    m_editorStack->addWidget(m_liveEditor->widget());
    return true;
}

void MarkdownEditorWindow::createStatusBar()
{
    statusBar()->setSizeGripEnabled(false);
    statusBar()->setFixedHeight(30);

    m_statusActionBar = new QWidget(statusBar());
    m_statusActionBar->setObjectName(
        QStringLiteral("StatusActionBar"));
    m_statusActionBar->setSizePolicy(
        QSizePolicy::Fixed, QSizePolicy::Preferred);
    auto* statusLayout = new QHBoxLayout(m_statusActionBar);
    statusLayout->setContentsMargins(4, 0, 4, 0);
    statusLayout->setSpacing(1);

    auto createStatusButton = [this](
                                   QAction* action,
                                   const QString& objectName) {
        auto* button = new QToolButton(m_statusActionBar);
        button->setDefaultAction(action);
        button->setObjectName(objectName);
        button->setAutoRaise(true);
        button->setFixedSize(26, 26);
        button->setIconSize(QSize(16, 16));
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        return button;
    };

    statusLayout->addWidget(createStatusButton(
        m_viewActions->navigationBarAction(),
        QStringLiteral("NavigationPaneToggleButton")));
    statusLayout->addWidget(createStatusButton(
        m_viewActions->notebooksNavAction(),
        QStringLiteral("NotebookNavTitleButton")));
    statusLayout->addWidget(createStatusButton(
        m_viewActions->searchNavAction(),
        QStringLiteral("SearchNavTitleButton")));
    statusLayout->addWidget(createStatusButton(
        m_viewActions->aiNavAction(),
        QStringLiteral("AiNavTitleButton")));
    statusLayout->addWidget(createStatusButton(
        m_viewActions->relationshipGraphAction(),
        QStringLiteral("RelationshipGraphTitleBarButton")));
    statusLayout->addWidget(createStatusButton(
        m_viewActions->settingsAction(),
        QStringLiteral("StatusSettingsButton")));

    m_themeMenuButton = new QToolButton(m_statusActionBar);
    m_themeMenuButton->setObjectName(
        QStringLiteral("ThemeMenuButton"));
    m_themeMenuButton->setText(tr("主题"));
    m_themeMenuButton->setToolTip(tr("主题"));
    m_themeMenuButton->setAccessibleName(tr("主题"));
    m_themeMenuButton->setIcon(themedIcon(
        QStringLiteral("ic_fluent_color_20_regular"), 16));
    m_themeMenuButton->setIconSize(QSize(16, 16));
    m_themeMenuButton->setAutoRaise(true);
    m_themeMenuButton->setFixedSize(26, 26);
    m_themeMenuButton->setToolButtonStyle(
        Qt::ToolButtonIconOnly);
    m_themeMenuButton->setPopupMode(
        QToolButton::InstantPopup);
    m_themeMenuButton->setMenu(m_themeMenu);
    statusLayout->addWidget(m_themeMenuButton);

    m_updateButtonHost = new QWidget(m_statusActionBar);
    m_updateButtonHost->setObjectName(
        QStringLiteral("NavigationUpdateHost"));
    m_updateButtonHost->setFixedSize(26, 26);
    m_updateButton = new QToolButton(m_updateButtonHost);
    m_updateButton->setObjectName(
        QStringLiteral("NavigationUpdateButton"));
    m_updateButton->setAutoRaise(true);
    m_updateButton->setGeometry(0, 0, 26, 26);
    m_updateButton->setIconSize(QSize(18, 18));
    m_updateButton->setToolButtonStyle(
        Qt::ToolButtonIconOnly);
    connect(m_updateButton, &QToolButton::clicked,
            this, &MarkdownEditorWindow::handleUpdateButtonClicked);
    m_updateBadge = new QLabel(m_updateButtonHost);
    m_updateBadge->setObjectName(
        QStringLiteral("UpdateBadge"));
    m_updateBadge->setFixedSize(7, 7);
    m_updateBadge->move(18, 2);
    m_updateBadge->raise();
    m_updateBadge->hide();
    m_updateButtonHost->hide();

    m_updateProgress = new QProgressBar(m_statusActionBar);
    m_updateProgress->setObjectName(
        QStringLiteral("UpdateProgress"));
    m_updateProgress->setRange(0, 100);
    m_updateProgress->setTextVisible(false);
    m_updateProgress->setFixedSize(28, 4);
    m_updateProgress->hide();

    m_versionButton = new QToolButton(m_statusActionBar);
    m_versionButton->setObjectName(
        QStringLiteral("NavigationVersionButton"));
    m_versionButton->setAutoRaise(true);
    m_versionButton->setFixedSize(26, 26);
    m_versionButton->setIconSize(QSize(18, 18));
    m_versionButton->setToolButtonStyle(
        Qt::ToolButtonIconOnly);
    m_versionButton->setAccessibleName(
        tr("版本管理与回退"));
    m_versionButton->setToolTip(
        tr("选择版本、重新安装或回退到指定版本"));
    connect(m_versionButton, &QToolButton::clicked,
            this, &MarkdownEditorWindow::showVersionManager);
    m_versionButton->hide();

    statusBar()->addWidget(m_statusActionBar);

    m_statusMessageLabel = new QLabel(statusBar());
    m_statusMessageLabel->setObjectName(
        QStringLiteral("StatusMessageLabel"));
    m_statusMessageLabel->setTextFormat(Qt::PlainText);
    m_statusMessageLabel->setAlignment(
        Qt::AlignLeft | Qt::AlignVCenter);
    m_statusMessageLabel->setMinimumWidth(0);
    m_statusMessageLabel->setSizePolicy(
        QSizePolicy::Ignored, QSizePolicy::Preferred);
    statusBar()->addWidget(m_statusMessageLabel, 1);

    m_statusMessageTimer = new QTimer(this);
    m_statusMessageTimer->setSingleShot(true);
    connect(
        m_statusMessageTimer, &QTimer::timeout,
        this, [this] { showStatusMessage(QString()); });

    m_documentLabel = new QLabel(this);
    m_documentLabel->setObjectName(QStringLiteral("StatusLabel"));
    m_documentLabel->setAlignment(
        Qt::AlignVCenter | Qt::AlignRight);
    statusBar()->addPermanentWidget(m_documentLabel);

    auto* statusRightActionBar = new QWidget(statusBar());
    statusRightActionBar->setObjectName(
        QStringLiteral("StatusRightActionBar"));
    statusRightActionBar->setSizePolicy(
        QSizePolicy::Fixed, QSizePolicy::Preferred);
    auto* statusRightLayout =
        new QHBoxLayout(statusRightActionBar);
    statusRightLayout->setContentsMargins(0, 0, 0, 0);
    statusRightLayout->setSpacing(1);
    auto createPermanentStatusButton =
        [statusRightActionBar, statusRightLayout](
            QAction* action, const QString& objectName) {
            auto* button = new QToolButton(statusRightActionBar);
            button->setDefaultAction(action);
            button->setObjectName(objectName);
            button->setAutoRaise(true);
            button->setFixedSize(26, 26);
            button->setIconSize(QSize(16, 16));
            button->setToolButtonStyle(Qt::ToolButtonIconOnly);
            statusRightLayout->addWidget(button);
            return button;
        };
    createPermanentStatusButton(
        m_viewActions->openDocumentsAction(),
        QStringLiteral("OpenDocumentsTitleBarButton"));

    m_backlinksButton = new QToolButton(statusRightActionBar);
    m_backlinksButton->setObjectName(
        QStringLiteral("BacklinksTitleButton"));
    m_backlinksButton->setIcon(themedIcon(
        QStringLiteral("ic_fluent_arrow_import_20_regular"), 16));
    m_backlinksButton->setIconSize(QSize(16, 16));
    m_backlinksButton->setFixedSize(26, 26);
    m_backlinksButton->setAutoRaise(true);
    m_backlinksButton->setCheckable(true);
    m_backlinksButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_backlinksButton->setToolTip(tr("显示引用当前文档的反链"));
    m_backlinksButton->setAccessibleName(tr("显示反链停靠窗"));
    connect(m_backlinksButton, &QToolButton::toggled,
            this, &MarkdownEditorWindow::showBacklinksDock);
    statusRightLayout->addWidget(m_backlinksButton);

    m_outlinksButton = new QToolButton(statusRightActionBar);
    m_outlinksButton->setObjectName(
        QStringLiteral("OutlinksTitleButton"));
    m_outlinksButton->setIcon(themedIcon(
        QStringLiteral("ic_fluent_arrow_export_20_regular"), 16));
    m_outlinksButton->setIconSize(QSize(16, 16));
    m_outlinksButton->setFixedSize(26, 26);
    m_outlinksButton->setAutoRaise(true);
    m_outlinksButton->setCheckable(true);
    m_outlinksButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_outlinksButton->setToolTip(
        tr("显示当前文档指向的其他笔记"));
    m_outlinksButton->setAccessibleName(tr("显示出链停靠窗"));
    connect(m_outlinksButton, &QToolButton::toggled,
            this, &MarkdownEditorWindow::showOutlinksDock);
    statusRightLayout->addWidget(m_outlinksButton);

    m_outlineStatusButton = createPermanentStatusButton(
        m_viewActions->outlineNavAction(),
        QStringLiteral("OutlineTitleBarButton"));
    createPermanentStatusButton(
        m_viewActions->rightDockAction(),
        QStringLiteral("RightDockTitleBarButton"));
    statusBar()->addPermanentWidget(statusRightActionBar);

    refreshUpdateButton();
}

void MarkdownEditorWindow::showStatusMessage(
    const QString& message, int timeout)
{
    if (!m_statusMessageLabel || !m_statusMessageTimer) {
        return;
    }
    m_statusMessageTimer->stop();
    m_statusMessageLabel->setText(message);
    m_statusMessageLabel->setToolTip(message);
    if (message.isEmpty() || timeout <= 0) {
        return;
    }
    m_statusMessageTimer->start(timeout);
}

void MarkdownEditorWindow::setupUpdateService()
{
    m_updateService = new UpdateService(this);
    connect(m_updateService, &UpdateService::stateChanged,
            this, [this](UpdateService::State) {
                refreshUpdateButton();
            });
    connect(m_updateService, &UpdateService::checkStarted,
            this, [this](bool userInitiated) {
                if (userInitiated) {
                    showStatusMessage(
                        tr("正在检查更新..."), 0);
                }
                refreshUpdateButton();
            });
    connect(m_updateService, &UpdateService::upToDate,
            this, [this](const QString& current,
                         const QString& latest,
                         bool userInitiated) {
                if (!userInitiated) {
                    return;
                }
                QMessageBox::information(
                    this, tr("检查更新"),
                    tr("当前已是最新版本。\n\n当前版本：%1\n最新版本：%2")
                        .arg(current, latest));
            });
    connect(m_updateService, &UpdateService::updateAvailable,
            this, [this](const QString& version, qint64 size,
                         const QString& releaseUrl,
                         bool userInitiated) {
                if (!userInitiated) {
                    showStatusMessage(
                        tr("发现新版本 %1，点击左侧更新按钮查看。")
                            .arg(version),
                        5000);
                    return;
                }
                QMessageBox dialog(this);
                dialog.setIcon(QMessageBox::Information);
                dialog.setWindowTitle(tr("发现新版本"));
                dialog.setText(
                    tr("Nebula %1 可用。").arg(version));
                dialog.setInformativeText(
                    tr("安装包大小：%1\n\n下载完成后会校验 SHA-256，并自动保存文档、重启安装。")
                        .arg(formatDocumentSize(size)));
                if (!releaseUrl.isEmpty()) {
                    dialog.setDetailedText(releaseUrl);
                }
                QPushButton* downloadButton =
                    dialog.addButton(
                        tr("下载更新"), QMessageBox::AcceptRole);
                dialog.addButton(
                    tr("稍后"), QMessageBox::RejectRole);
                dialog.exec();
                if (dialog.clickedButton() == downloadButton) {
                    QString error;
                    if (!m_updateService
                             ->installDirectoryWritable(&error)) {
                        QMessageBox::warning(
                            this, tr("无法安装更新"), error);
                        return;
                    }
                    m_updateService->downloadUpdate(true);
                }
            });
    connect(m_updateService, &UpdateService::downloadStarted,
            this, [this](const QString& version, qint64) {
                if (m_updateProgress) {
                    m_updateProgress->setValue(0);
                    m_updateProgress->show();
                }
                if (m_updateButton) {
                    m_updateButton->setToolTip(
                        tr("正在下载 Nebula %1").arg(version));
                }
            });
    connect(m_updateService, &UpdateService::downloadProgress,
            this, [this](qint64 received, qint64 total) {
                const int percentage =
                    total > 0
                    ? qBound(
                          0,
                          static_cast<int>(
                              received * 100 / total),
                          100)
                    : 0;
                if (m_updateProgress) {
                    m_updateProgress->setValue(percentage);
                }
                if (m_updateButton) {
                    m_updateButton->setToolTip(
                        tr("正在下载更新：%1%（%2 / %3）")
                            .arg(percentage)
                            .arg(formatDocumentSize(received),
                                 formatDocumentSize(total)));
                }
            });
    connect(m_updateService, &UpdateService::downloadReady,
            this, [this](const QString& version, bool) {
                refreshUpdateButton();
                showStatusMessage(
                    tr("Nebula %1 已下载并通过校验，正在保存文档并重启安装...")
                        .arg(version),
                    0);
                // Let the download request and UI state updates finish before
                // the modal save checks and closing the window.
                QTimer::singleShot(
                    0, this,
                    &MarkdownEditorWindow::installPreparedUpdate);
            });
    connect(m_updateService, &UpdateService::downloadCancelled,
            this, [this] {
                showStatusMessage(
                    tr("已取消更新下载。"), 2500);
                refreshUpdateButton();
            });
    connect(m_updateService, &UpdateService::errorOccurred,
            this, [this](const QString& message,
                         bool userInitiated) {
                refreshUpdateButton();
                if (userInitiated) {
                    QMessageBox::warning(
                        this, tr("更新失败"), message);
                } else {
                    showStatusMessage(message, 5000);
                }
            });
    if (m_updateService->state()
        == UpdateService::State::ReadyToInstall) {
        const QString version =
            m_updateService->targetVersion();
        QTimer::singleShot(0, this, [this, version] {
            showStatusMessage(
                tr("已恢复待安装的 Nebula %1，点击更新按钮继续安装。")
                    .arg(version),
                10000);
        });
    }
}

void MarkdownEditorWindow::handleUpdateButtonClicked()
{
    if (!m_updateService) {
        return;
    }
    switch (m_updateService->state()) {
    case UpdateService::State::Checking:
    case UpdateService::State::Installing:
        return;
    case UpdateService::State::UpdateAvailable: {
        QString error;
        if (!m_updateService->installDirectoryWritable(&error)) {
            QMessageBox::warning(
                this, tr("无法安装更新"), error);
            return;
        }
        m_updateService->downloadUpdate(true);
        return;
    }
    case UpdateService::State::Downloading:
        m_updateService->cancelDownload();
        return;
    case UpdateService::State::ReadyToInstall:
        installPreparedUpdate();
        return;
    case UpdateService::State::Idle:
    case UpdateService::State::UpToDate:
    case UpdateService::State::Error:
        m_updateService->checkForUpdates(true, true);
        return;
    }
}

void MarkdownEditorWindow::refreshUpdateButton()
{
    if (!m_updateButton || !m_updateService) {
        return;
    }

    const UpdateService::State state =
        m_updateService->state();
    QString iconName =
        QStringLiteral("ic_fluent_arrow_sync_20_regular");
    QString tooltip = tr("检查更新");
    QString accessible = tr("检查更新");
    QString badgeColor;
    bool showBadge = false;

    switch (state) {
    case UpdateService::State::Idle:
        tooltip = tr("检查更新");
        break;
    case UpdateService::State::Checking:
        tooltip = tr("正在检查更新...");
        accessible = tooltip;
        break;
    case UpdateService::State::UpToDate:
        iconName =
            QStringLiteral("ic_fluent_checkmark_20_regular");
        tooltip = tr("当前已是最新版本 %1\n点击重新检查")
                      .arg(m_updateService->currentVersion());
        accessible = tr("检查更新，当前已是最新版本");
        break;
    case UpdateService::State::UpdateAvailable:
        iconName =
            QStringLiteral("ic_fluent_arrow_download_20_regular");
        tooltip = m_updateService->targetIsDowngrade()
            ? tr("已选择回退版本 %1\n点击下载回退包")
                  .arg(m_updateService->targetVersion())
            : (m_updateService->targetIsReinstall()
                   ? tr("已选择重新安装 %1\n点击下载安装包")
                         .arg(m_updateService->targetVersion())
                   : tr("发现新版本 %1\n点击下载更新")
                         .arg(m_updateService->targetVersion()));
        accessible = tooltip;
        showBadge = true;
        badgeColor = themeColor(
            QStringLiteral("appAccent"),
            QStringLiteral("#4197F8")).name();
        break;
    case UpdateService::State::Downloading:
        iconName =
            QStringLiteral("ic_fluent_arrow_download_20_regular");
        tooltip = tr("正在下载更新\n点击取消");
        accessible = tooltip;
        break;
    case UpdateService::State::ReadyToInstall:
        iconName =
            QStringLiteral("ic_fluent_power_20_regular");
        tooltip = m_updateService->targetIsDowngrade()
            ? tr("Nebula %1 已准备回退\n点击重启并回退")
                  .arg(m_updateService->targetVersion())
            : (m_updateService->targetIsReinstall()
                   ? tr("Nebula %1 已准备重新安装\n点击重启并安装")
                         .arg(m_updateService->targetVersion())
                   : tr("Nebula %1 已准备安装\n点击重启并安装")
                         .arg(m_updateService->targetVersion()));
        accessible = tooltip;
        showBadge = true;
        badgeColor = themeColor(
            QStringLiteral("appSuccess"),
            QStringLiteral("#76D7B3")).name();
        break;
    case UpdateService::State::Installing:
        iconName =
            QStringLiteral("ic_fluent_power_20_regular");
        tooltip = tr("正在重启并安装更新...");
        accessible = tooltip;
        break;
    case UpdateService::State::Error:
        iconName =
            QStringLiteral("ic_fluent_warning_20_regular");
        tooltip = tr("更新检查或下载失败\n点击重试");
        accessible = tooltip;
        showBadge = true;
        badgeColor = themeColor(
            QStringLiteral("appDanger"),
            QStringLiteral("#FF7A90")).name();
        break;
    }

    m_updateButton->setIcon(themedIcon(iconName, 18));
    m_updateButton->setToolTip(tooltip);
    m_updateButton->setAccessibleName(accessible);
    m_updateButton->setEnabled(
        state != UpdateService::State::Checking
        && state != UpdateService::State::Installing);
    if (m_updateProgress) {
        // Download progress is rendered inside the settings window.
        m_updateProgress->hide();
    }
    if (m_updateBadge) {
        m_updateBadge->setVisible(showBadge);
        if (showBadge) {
            m_updateBadge->setStyleSheet(
                QStringLiteral(
                    "background:%1;border-radius:4px;")
                    .arg(badgeColor));
        }
    }
    if (m_versionButton) {
        m_versionButton->setIcon(themedIcon(
            QStringLiteral("ic_fluent_history_20_regular"),
            18));
    }
}

void MarkdownEditorWindow::installPreparedUpdate()
{
    if (!m_updateService
        || m_updateService->state()
            != UpdateService::State::ReadyToInstall) {
        return;
    }
    if (!maybeSaveAll()) {
        showStatusMessage(
            tr("更新已暂停。保存或关闭未保存的文档后，点击更新按钮继续安装。"),
            8000);
        return;
    }
    saveSession();

    QString error;
    if (!m_updateService->launchUpdater(&error)) {
        QMessageBox::warning(
            this, tr("无法启动更新"), error);
        return;
    }
    m_updateRestartPending = true;
    m_updateButton->setEnabled(false);
    close();
}

void MarkdownEditorWindow::showVersionManager()
{
    if (!m_updateService) {
        return;
    }
    if (m_versionManagerDialog) {
        m_versionManagerDialog->show();
        m_versionManagerDialog->raise();
        m_versionManagerDialog->activateWindow();
        return;
    }
    m_versionManagerDialog =
        new VersionManagerDialog(m_updateService, this);
    m_versionManagerDialog->show();
    m_versionManagerDialog->raise();
    m_versionManagerDialog->activateWindow();
}

void MarkdownEditorWindow::setupDocumentTabs()
{
    const int index = m_documentWorkspace->add(
        QString(), QString(), QString(),
        DocumentTabType::Markdown, QString(), false,
        m_editor->font());
    DocumentTab* tab = m_documentWorkspace->at(index);
    tab->highlighter = new MarkdownHighlighter(tab->document);
    connectDocumentDirtyTracking(tab->document);
    m_editor->setDocument(tab->document);
    if (m_editorCommands) {
        m_editorCommands->refreshHistoryState();
    }
    m_highlighter = tab->highlighter;
    m_documentTabsController->addTab(index);
    m_documentWorkspace->setCurrentIndex(0);
    m_documentTabsController->selectTab(0);
    updateFormattingToolBarVisibility();
}

void MarkdownEditorWindow::scheduleDocumentTabAlignmentUpdate()
{
    QTimer::singleShot(
        0, this,
        &MarkdownEditorWindow::updateDocumentTabAlignment);
    if (!m_documentTabAlignmentTimer) {
        m_documentTabAlignmentTimer = new QTimer(this);
        m_documentTabAlignmentTimer->setSingleShot(true);
        m_documentTabAlignmentTimer->setInterval(80);
        connect(
            m_documentTabAlignmentTimer,
            &QTimer::timeout,
            this,
            &MarkdownEditorWindow::updateDocumentTabAlignment);
    }
    m_documentTabAlignmentTimer->start();
}

void MarkdownEditorWindow::updateDocumentTabAlignment()
{
    if (!m_documentTabsLeftSpacer
        || !m_documentTabsController
        || !m_splitter
        || !m_mainToolBar
        || !m_mainToolBar->isVisible()) {
        return;
    }
    QWidget* tabStrip = m_documentTabsController->tabStrip();
    if (!tabStrip) {
        return;
    }
    const int spacerLeft =
        m_documentTabsLeftSpacer->mapTo(
            this, QPoint(0, 0)).x();
    const int editorLeft =
        m_splitter->mapTo(this, QPoint(0, 0)).x();
    const int toolbarGap = tabStrip->isVisible()
        ? qMax(
              0,
              tabStrip->mapTo(this, QPoint(0, 0)).x()
                  - spacerLeft
                  - m_documentTabsLeftSpacer->width())
        : 0;
    m_documentTabsLeftSpacer->setFixedWidth(
        qMax(0, editorLeft - spacerLeft - toolbarGap));
    // 左侧停靠窗收起时，标签无法越过工具栏的固定按钮，
    // 因此可用宽度必须从标签的实际起点计算。
    const int tabStart =
        qMax(editorLeft, spacerLeft + toolbarGap);

    int fixedRightWidth = 0;
    const QStringList fixedRightButtons = {
        QStringLiteral("NewDocumentTitleBarButton"),
        QStringLiteral("OpenDocumentsTitleBarButton"),
        QStringLiteral("RightDockTitleBarButton"),
        QStringLiteral("windowControlButton"),
        QStringLiteral("windowCloseButton")
    };
    for (QToolButton* button :
         m_mainToolBar->findChildren<QToolButton*>(
             QString(), Qt::FindDirectChildrenOnly)) {
        if (fixedRightButtons.contains(button->objectName())) {
            fixedRightWidth += button->minimumWidth();
        }
    }
    const int toolbarRight =
        m_mainToolBar->mapTo(
            this, QPoint(m_mainToolBar->width() - 1, 0)).x();
    const int toolbarLeft =
        m_mainToolBar->mapTo(this, QPoint(0, 0)).x();
    constexpr int kTabControlGap = 12;
    const bool secondaryVisible =
        m_secondaryView && m_secondaryView->isVisible()
        && m_secondaryTabStrip
        && m_secondaryTabStrip->isVisible();
    int primaryRightBoundary =
        toolbarRight - fixedRightWidth - kTabControlGap;
    if (secondaryVisible) {
        const int leftPaneRight = m_splitter->mapTo(
            this, QPoint(m_splitter->width() - 1, 0)).x();
        primaryRightBoundary = qMin(
            primaryRightBoundary,
            leftPaneRight - kTabControlGap);
        const int rightPaneLeft = m_secondaryView->mapTo(
            this, QPoint(0, 0)).x();
        const int rightPaneRight = m_secondaryView->mapTo(
            this, QPoint(m_secondaryView->width() - 1, 0)).x();
        const int secondaryLeft = qMax(
            toolbarLeft + 2, rightPaneLeft);
        const int secondaryRight = qMin(
            rightPaneRight,
            toolbarRight - fixedRightWidth - kTabControlGap);
        const int secondaryWidth =
            qMax(0, secondaryRight - secondaryLeft);
        m_secondaryTabStrip->setGeometry(
            secondaryLeft,
            0,
            secondaryWidth,
            m_mainToolBar->height());
        if (m_secondaryTabAvailableWidth
            != secondaryWidth) {
            m_secondaryTabAvailableWidth =
                secondaryWidth;
            rebuildSecondaryTabBar(
                m_secondaryActiveTabId);
        }
        m_secondaryTabStrip->raise();
        if (m_documentViewTitleBarSeparator) {
            m_documentViewTitleBarSeparator->setGeometry(
                qMax(toolbarLeft, rightPaneLeft - 1),
                0,
                1,
                m_mainToolBar->height());
            m_documentViewTitleBarSeparator->show();
            m_documentViewTitleBarSeparator->raise();
        }
    } else if (m_documentViewTitleBarSeparator) {
        m_documentViewTitleBarSeparator->hide();
    }
    m_documentTabsController->setAvailableWidth(
        qMax(0, primaryRightBoundary - tabStart));
    if (QWidget* extensionButton =
            m_mainToolBar->findChild<QWidget*>(
                QStringLiteral("qt_toolbar_ext_button"));
        extensionButton && extensionButton->isVisible()) {
        // QToolBar 在窗口尺寸骤变时可能先进入扩展模式；重新显示后会按
        // 当前可用宽度恢复固定控件和标签栏。
        m_mainToolBar->hide();
        m_mainToolBar->show();
        m_mainToolBar->updateGeometry();
    }
}

void MarkdownEditorWindow::initializeInitialWorkspace(
    bool sessionRestored)
{
    QSettings settings(
        QStringLiteral("Nebula"),
        QStringLiteral("Nebula Chat"));
    const bool readmeAlreadyShown =
        settings.value(
            QString::fromLatin1(kInitialReadmeShownKey),
            false).toBool();
    const bool forceReadme =
        qApp->property(
            "nebula.markdownEditor.forceInitialReadme").toBool();
    const bool hasStartupDocuments =
        qApp->property(
            "nebula.markdownEditor.hasStartupDocuments").toBool();

    if (sessionRestored) {
        if (!readmeAlreadyShown && sessionPersistenceEnabled()) {
            settings.setValue(
                QString::fromLatin1(kInitialReadmeShownKey), true);
            settings.sync();
        }
        return;
    }

    const bool shouldShowReadme =
        (forceReadme || !readmeAlreadyShown)
        && !hasStartupDocuments;
    if (shouldShowReadme) {
        DocumentTab* tab =
            m_documentWorkspace->at(
                m_documentWorkspace->currentIndex());
        const QString readme = editorReadmeDocument();
        if (tab && !readme.isEmpty()) {
            m_switchingDocument = true;
            tab->document->setPlainText(readme);
            tab->title = QStringLiteral("README.md");
            tab->filePath.clear();
            tab->savedContent = readme;
            tab->dirty = false;
            tab->cursorPosition = 0;
            tab->scrollValue = 0;
            tab->previewScrollRatio = 0.0;
            m_switchingDocument = false;
            m_documentWorkspace->setCurrentSavedContent(readme);
            m_documentWorkspace->setCurrentDirty(false);
            m_documentTabsController->updateTab(
                m_documentWorkspace->currentIndex());
            QTextCursor cursor(tab->document);
            cursor.setPosition(0);
            m_editor->setTextCursor(cursor);
            m_editor->verticalScrollBar()->setValue(0);
            updateWindowTitle();
            updateDocumentStatus();
            m_previewStale = true;
            renderPreview();
            m_editor->setFocus();
        }
        if (sessionPersistenceEnabled()
            && !readmeAlreadyShown) {
            settings.setValue(
                QString::fromLatin1(kInitialReadmeShownKey), true);
            settings.sync();
        }
        return;
    }

    if (!readmeAlreadyShown && sessionPersistenceEnabled()) {
        settings.setValue(
            QString::fromLatin1(kInitialReadmeShownKey), true);
        settings.sync();
    }
    clearDocumentTabs();
    showEmptyWorkspace();
}

void MarkdownEditorWindow::showEmptyWorkspace()
{
    updateFormattingToolBarVisibility();
    if (m_documentSkillDock
        && m_documentSkillDock->isVisible()) {
        m_documentSkillPanel->cancelTask();
        m_documentSkillDock->hide();
    }
    if (m_splitter) {
        m_splitter->hide();
    }
    if (m_settingsPage) {
        m_settingsPage->hide();
        m_settingsPage->deleteLater();
        m_settingsPage = nullptr;
    }
    if (m_relationshipGraphPage) {
        m_relationshipGraphPage->setVisible(false);
    }
    if (m_aiExtensionsPage) {
        m_aiExtensionsPage->hide();
    }
    for (WebExtensionPage* page : m_extensionPages) {
        if (page) {
            page->hide();
        }
    }
    if (m_conversationPanel) {
        m_conversationPanel->composerWidget()->hide();
    }
    if (m_outlineTree) {
        m_outlineTree->clear();
    }
    if (m_editor) {
        m_editor->setReadOnly(true);
    }
    if (m_saveAction) {
        m_saveAction->setEnabled(false);
    }
    if (m_saveAsAction) {
        m_saveAsAction->setEnabled(false);
    }
    if (m_exportHtmlAction) {
        m_exportHtmlAction->setEnabled(false);
    }
    if (m_exportPdfAction) {
        m_exportPdfAction->setEnabled(false);
    }
    if (m_exportWordAction) {
        m_exportWordAction->setEnabled(false);
    }
    if (m_documentLabel) {
        m_documentLabel->setText(
            tr("没有打开的编辑器"));
    }
    setRendererStatus(tr("没有活动文档"));
    if (m_emptyWorkspacePage) {
        m_emptyWorkspacePage->show();
        m_emptyWorkspacePage->raise();
    }
    updateLinkRelationAvailability();
    updateWindowTitle();
    m_documentTabsController->refreshOpenDocuments();
}

void MarkdownEditorWindow::openPathLocation(const QString& path)
{
    if (path.trimmed().isEmpty()) {
        return;
    }
    const QFileInfo info(path);
    const QString directory = info.isDir()
        ? info.absoluteFilePath()
        : info.absolutePath();
    if (directory.isEmpty()
        || !QDesktopServices::openUrl(
            QUrl::fromLocalFile(directory))) {
        showStatusMessage(
            tr("无法打开路径：%1").arg(directory), 3000);
    }
}

void MarkdownEditorWindow::openSearchResult(
    const QString& filePath,
    int line,
    int column,
    int length)
{
    if (filePath.trimmed().isEmpty()
        || !openMarkdownFile(filePath)) {
        return;
    }
    DocumentTab* activeTab = m_documentWorkspace->at(
        m_documentWorkspace->currentIndex());
    if (!activeTab) {
        return;
    }
    const QString fileName = QFileInfo(filePath).fileName();
    if (line <= 0) {
        showStatusMessage(
            tr("已打开：%1").arg(fileName), 1800);
        return;
    }

    const QTextBlock block =
        m_editor->document()->findBlockByNumber(line - 1);
    if (block.isValid()) {
        QTextCursor cursor(block);
        cursor.movePosition(QTextCursor::StartOfBlock);
        const int maximumOffset = qMax(0, block.length() - 1);
        const int targetColumn = qBound(0, column, maximumOffset);
        if (targetColumn > 0) {
            cursor.movePosition(
                QTextCursor::Right,
                QTextCursor::MoveAnchor,
                targetColumn);
        }
        if (length > 0) {
            const int selectedLength = qBound(
                0, length, maximumOffset - targetColumn);
            if (selectedLength > 0) {
                cursor.movePosition(
                    QTextCursor::Right,
                    QTextCursor::KeepAnchor,
                    selectedLength);
            }
        }
        m_editor->setTextCursor(cursor);
        m_editor->centerCursor();
        if (m_layoutMode == LayoutMode::Live
            && activeTab->type == DocumentTabType::Markdown
            && ensureLiveEditor()
            && m_liveEditor) {
            m_liveEditor->scrollToSourceLine(
                line, m_editor->document()->blockCount());
            m_liveEditor->focus();
        } else {
            m_editor->setFocus();
        }
        showStatusMessage(
            tr("已定位到 %1:%2").arg(fileName).arg(line),
            1800);
    }
}

int MarkdownEditorWindow::addDocumentTab(
    const QString& content,
    const QString& filePath,
    const QString& title,
    bool activate,
    DocumentTabType type,
    const QString& conversationId,
    bool loading,
    const QString& extensionId)
{
    const int index = m_documentWorkspace->add(
        content, filePath, title, type, conversationId,
        loading, m_editor->font(), extensionId);
    DocumentTab* tab = m_documentWorkspace->at(index);
    connectDocumentDirtyTracking(tab->document);
    m_documentTabsController->addTab(index);
    if (activate) {
        m_documentTabsController->selectTab(index);
    }
    return index;
}

void MarkdownEditorWindow::connectDocumentDirtyTracking(
    QTextDocument* document)
{
    if (!document) {
        return;
    }
    connect(document, &QTextDocument::contentsChange, this,
            [this, document](int, int charsRemoved, int charsAdded) {
                if (m_switchingDocument
                    || (charsRemoved == 0 && charsAdded == 0)) {
                    return;
                }
                const int tabIndex =
                    m_documentWorkspace->indexOfDocument(document);
                if (tabIndex < 0) {
                    return;
                }
                DocumentTab* tab = m_documentWorkspace->at(tabIndex);
                if (tab->loading
                    || !DocumentTypes::isEditable(tab->type)) {
                    return;
                }
                if (tabIndex == m_documentWorkspace->currentIndex()) {
                    m_documentWorkspace->setCurrentDirty(true);
                    tab->filePath =
                        m_documentWorkspace->currentFilePath();
                }
                tab->dirty = true;
                m_documentTabsController->updateTab(tabIndex);
                const int secondaryIndex =
                    secondaryTabIndexForId(tab->id);
                const int visibleSecondaryIndex =
                    m_secondaryVisibleTabIds.indexOf(tab->id);
                if (secondaryIndex >= 0
                    && visibleSecondaryIndex >= 0
                    && m_secondaryTabs) {
                    const QString title = tab->title.isEmpty()
                        ? tr("未命名.md") : tab->title;
                    m_secondaryTabs->setTabText(
                        visibleSecondaryIndex,
                        title + QStringLiteral(" *"));
                    DocumentTabsController::updateTabCloseButton(
                        qobject_cast<QToolButton*>(
                            m_secondaryTabs->tabButton(
                                visibleSecondaryIndex,
                                QTabBar::RightSide)),
                        true);
                }
                updateWindowTitle();
            });
}

void MarkdownEditorWindow::configureDocumentHighlighter(
    DocumentTab* tab)
{
    if (!tab || tab->loading
        || tab->document->characterCount()
            > kSyntaxHighlightCharacterLimit) {
        return;
    }
    if (tab->type != DocumentTabType::Markdown
        && tab->highlighter) {
        delete tab->highlighter;
        tab->highlighter = nullptr;
    }
    if (tab->type != DocumentTabType::Html
        && tab->htmlHighlighter) {
        delete tab->htmlHighlighter;
        tab->htmlHighlighter = nullptr;
    }
    if (!DocumentTypes::isStructuredSource(tab->type)
        && tab->structuredHighlighter) {
        delete tab->structuredHighlighter;
        tab->structuredHighlighter = nullptr;
    }
    if (tab->type == DocumentTabType::Markdown
        && !tab->highlighter) {
        tab->highlighter =
            new MarkdownHighlighter(tab->document);
    } else if (tab->type == DocumentTabType::Html
               && !tab->htmlHighlighter) {
        tab->htmlHighlighter =
            new HtmlHighlighter(tab->document);
    } else if (tab->type == DocumentTabType::Json
               && (!tab->structuredHighlighter
                   || tab->structuredHighlighter->mode()
                       != StructuredDataHighlighter::Mode::Json)) {
        delete tab->structuredHighlighter;
        tab->structuredHighlighter =
            new StructuredDataHighlighter(
                StructuredDataHighlighter::Mode::Json,
                tab->document);
    } else if (tab->type == DocumentTabType::Xml
               && (!tab->structuredHighlighter
                   || tab->structuredHighlighter->mode()
                       != StructuredDataHighlighter::Mode::Xml)) {
        delete tab->structuredHighlighter;
        tab->structuredHighlighter =
            new StructuredDataHighlighter(
                StructuredDataHighlighter::Mode::Xml,
                tab->document);
    }
}

void MarkdownEditorWindow::storeActiveDocumentState()
{
    if (m_documentWorkspace->currentIndex() < 0
        || m_documentWorkspace->currentIndex() >= m_documentWorkspace->count()) {
        return;
    }
    DocumentTab* tab = m_documentWorkspace->at(m_documentWorkspace->currentIndex());
    tab->filePath = m_documentWorkspace->currentFilePath();
    tab->savedContent = m_documentWorkspace->currentSavedContent();
    tab->dirty = m_documentWorkspace->currentDirty();
    tab->cursorPosition = m_editor->textCursor().position();
    tab->scrollValue = m_editor->verticalScrollBar()->value();
    tab->previewScrollRatio =
        m_previewCoordinator->scrollRatio();
    m_documentTabsController->updateTab(m_documentWorkspace->currentIndex());
}

void MarkdownEditorWindow::activateDocumentTab(int index)
{
    if (index < 0 || index >= m_documentWorkspace->count()) {
        return;
    }
    DocumentTab* tab = m_documentWorkspace->at(index);
    if (!tab) {
        return;
    }
    setActiveDocumentView(DocumentView::Primary);
    if (m_selectionTranslationController) {
        m_selectionTranslationController->dismiss();
    }
    if (tab->type == DocumentTabType::Settings) {
        const quint64 legacySettingsId = tab->id;
        QTimer::singleShot(0, this, [this, legacySettingsId] {
            const int legacyIndex =
                m_documentWorkspace->indexOfId(legacySettingsId);
            if (legacyIndex >= 0) {
                closeDocumentTab(legacyIndex);
            }
            showEditorSettings();
        });
    }
    if (!m_navigatingTabHistory && tab->id != 0) {
        recordTabHistory(tab->id);
    }
    if (index == m_documentWorkspace->currentIndex()) {
        updateToolbarDocumentName();
        updateTabHistoryActions();
        return;
    }
    const DocumentTab* outgoingTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    if (m_layoutMode == LayoutMode::Live
        && outgoingTab
        && outgoingTab->type == DocumentTabType::Markdown
        && m_liveEditor) {
        m_liveEditor->flush();
    }

    storeActiveDocumentState();
    if (m_emptyWorkspacePage) {
        m_emptyWorkspacePage->hide();
    }
    m_switchingDocument = true;
    m_editor->setDocument(tab->document);
    m_editor->refreshZoom();
    if (m_editorCommands) {
        m_editorCommands->refreshHistoryState();
    }
    configureDocumentHighlighter(tab);
    m_highlighter = tab->highlighter;
    m_htmlHighlighter = tab->htmlHighlighter;
    m_structuredHighlighter = tab->structuredHighlighter;
    m_documentWorkspace->setCurrentIndex(index);
    m_documentWorkspace->setCurrentFilePath(tab->filePath);
    m_documentWorkspace->setCurrentSavedContent(tab->savedContent);
    m_documentWorkspace->setCurrentDirty(tab->dirty);
    if (tab->type != DocumentTabType::Video) {
        m_previewCoordinator->pauseVideo();
    }
    updateActiveDocumentLayout();
    const bool aiConversation =
        tab->type == DocumentTabType::AiConversation;
    const bool settingsTab =
        tab->type == DocumentTabType::Settings;
    const bool graphTab =
        tab->type == DocumentTabType::RelationshipGraph;
    const bool extensionsTab =
        tab->type == DocumentTabType::AiExtensions;
    const bool webExtensionTab =
        tab->type == DocumentTabType::WebExtension
        || tab->type == DocumentTabType::OfficeDocument
        || tab->type == DocumentTabType::PluginDocument;
    const bool markdownDocument =
        tab->type == DocumentTabType::Markdown;
    const bool structuredSource =
        DocumentTypes::isStructuredSource(tab->type);
    if (m_viewActions && m_viewActions->liveModeAction()) {
        m_viewActions->liveModeAction()->setEnabled(
            markdownDocument);
    }
    const bool readOnlyPreview =
        DocumentTypes::isReadOnlyFile(tab->type);
    const bool editableDocument =
        DocumentTypes::isEditable(tab->type);
    m_editor->setReadOnly(!editableDocument || tab->loading);
    m_editor->setPlaceholderText(
        markdownDocument
            ? tr("从这里开始写 Markdown，右侧会实时预览...")
            : (tab->type == DocumentTabType::Html
                   ? tr("编写 HTML 页面，右侧 WebEngine 会渲染结果...")
                   : (tab->type == DocumentTabType::Json
                          ? tr("编写 JSON，右侧会实时格式化并高亮预览...")
                          : (tab->type == DocumentTabType::Xml
                                 ? tr("编写 XML，右侧会实时格式化并高亮预览...")
                                 : (readOnlyPreview
                                        ? tr("文件使用只读预览")
                                        : tr("输入纯文本内容..."))))));
    m_conversationPanel->composerWidget()->setVisible(
        aiConversation);
    if (m_splitter) {
        m_splitter->setVisible(
            !settingsTab && !graphTab
            && !extensionsTab && !webExtensionTab);
    }
    if (m_settingsPage) {
        m_settingsPage->setVisible(settingsTab);
    }
    if (m_relationshipGraphPage) {
        m_relationshipGraphPage->setVisible(graphTab);
    }
    if (m_aiExtensionsPage) {
        m_aiExtensionsPage->setVisible(extensionsTab);
    }
    for (auto it = m_extensionPages.begin();
         it != m_extensionPages.end(); ++it) {
        if (it.value()) {
            it.value()->setVisible(
                webExtensionTab && it.key() == tab->id);
        }
    }
    if (m_documentSkillDock
        && m_documentSkillDock->isVisible()
        && (!markdownDocument || m_layoutMode != LayoutMode::Edit
            || m_documentSkillTabId != tab->id)) {
        m_documentSkillPanel->cancelTask();
        m_documentSkillDock->hide();
    }
    if (m_saveAction) {
        m_saveAction->setEnabled(editableDocument);
    }
    if (m_saveAsAction) {
        m_saveAsAction->setEnabled(editableDocument);
    }
    if (m_exportHtmlAction) {
        m_exportHtmlAction->setEnabled(!readOnlyPreview);
    }
    if (m_exportPdfAction) {
        m_exportPdfAction->setEnabled(!readOnlyPreview);
    }
    if (m_exportWordAction) {
        m_exportWordAction->setEnabled(
            !readOnlyPreview
            && m_docxExporter
            && !m_docxExporter->isRunning());
    }
    if (aiConversation) {
        m_conversationController->selectConversation(
            tab->conversationId);
    }
    if (graphTab) {
        refreshRelationshipGraph();
    }
    if (extensionsTab) {
        refreshAiExtensions();
    }

    QTextCursor cursor(tab->document);
    cursor.setPosition(qBound(
        0, tab->cursorPosition, tab->document->characterCount() - 1));
    m_editor->setTextCursor(cursor);
    m_editor->verticalScrollBar()->setValue(tab->scrollValue);
    m_switchingDocument = false;

    applyHighlighterTheme();
    m_outlineEntries.clear();
    m_outlineNeedsRefresh = true;
    m_largePreviewPlaceholderShown = false;
    m_largeOutlinePlaceholderShown = false;
    updateWindowTitle();
    updateDocumentStatus();
    scheduleLinkRelations();
    m_documentTabsController->refreshOpenDocuments();
    if (aiConversation) {
        refreshAiTranscript(false);
        m_conversationPanel->focusInput();
    } else if (settingsTab) {
        if (m_settingsPage) {
            m_settingsPage->setFocus();
        }
    } else if (graphTab) {
        if (m_relationshipGraphPage) {
            if (m_relationshipGraphPage->webActive()
                && m_relationshipGraphPage->webView()) {
                m_relationshipGraphPage->webView()->setFocus();
            } else if (m_relationshipGraphPage->nativeView()) {
                m_relationshipGraphPage->nativeView()->setFocus();
            }
        }
    } else if (extensionsTab) {
        if (m_aiExtensionsPage) {
            m_aiExtensionsPage->setFocus();
        }
    } else if (webExtensionTab) {
        WebExtensionPage* page =
            m_extensionPages.value(tab->id);
        if (page) {
            page->show();
            page->raise();
            page->focusContent();
        }
    } else {
        m_previewStale = true;
        if (readOnlyPreview) {
            renderPreview();
        } else if (tab->loading) {
            if (tab->type == DocumentTabType::Markdown
                && m_previewCoordinator->backend()
                    == MarkdownRenderer::Backend::WebEngine
                && !tab->loadContent.isEmpty()) {
                m_previewCoordinator->startFastPreviewFromSource(
                    Nebula::RelationshipGraph::WikiLink::
                        renderAsMarkdownLinks(tab->loadContent),
                    tab->loadContent.size()
                        <= kAutomaticPreviewCharacterLimit,
                    renderOptions());
            }
            showLoadingDocumentPreviewHint(
                tab->loadOffset * 100 / qMax(1, tab->loadContent.size()));
        } else if (isPreviewVisible()) {
            if (m_editor->document()->characterCount()
                > kAutomaticPreviewCharacterLimit) {
                if (m_previewCoordinator->backend() == MarkdownRenderer::Backend::WebEngine) {
                    renderPreview();
                } else {
                    showLargeDocumentPreviewHint();
                }
            } else {
                renderPreview();
            }
        } else if (m_outlineDock && m_outlineDock->isVisible()) {
            updateHeadingOutline();
        }
    }
}

void MarkdownEditorWindow::activateRelativeTab(int offset)
{
    if (!m_documentWorkspace || !m_documentTabsController
        || offset == 0) {
        return;
    }
    pruneTabHistory();
    if (m_tabHistory.entries().isEmpty()) {
        if (const DocumentTab* current =
                m_documentWorkspace->at(
                    m_documentWorkspace->currentIndex())) {
            recordTabHistory(current->id);
        }
    }

    const quint64 targetId =
        offset > 0
        ? m_tabHistory.goForward()
        : m_tabHistory.goBack();
    if (targetId == 0) {
        updateTabHistoryActions();
        return;
    }
    int targetIndex = -1;
    for (int index = 0;
         index < m_documentWorkspace->count(); ++index) {
        if (m_documentWorkspace->at(index)->id == targetId) {
            targetIndex = index;
            break;
        }
    }
    if (targetIndex >= 0) {
        m_navigatingTabHistory = true;
        m_documentTabsController->selectTab(targetIndex);
        m_navigatingTabHistory = false;
        updateToolbarDocumentName();
    }
    updateTabHistoryActions();
}

void MarkdownEditorWindow::recordTabHistory(quint64 tabId)
{
    if (m_navigatingTabHistory) {
        return;
    }
    m_tabHistory.record(tabId);
    updateTabHistoryActions();
}

void MarkdownEditorWindow::pruneTabHistory()
{
    if (!m_documentWorkspace) {
        resetTabHistory();
        return;
    }
    QSet<quint64> validIds;
    for (int index = 0;
         index < m_documentWorkspace->count(); ++index) {
        validIds.insert(m_documentWorkspace->at(index)->id);
    }
    const DocumentTab* current =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    m_tabHistory.prune(
        validIds, current ? current->id : 0);
    updateTabHistoryActions();
}

void MarkdownEditorWindow::resetTabHistory()
{
    m_tabHistory.reset();
    updateTabHistoryActions();
}

void MarkdownEditorWindow::updateTabHistoryActions()
{
    if (m_previousTabAction) {
        m_previousTabAction->setEnabled(
            m_tabHistory.canGoBack());
    }
    if (m_nextTabAction) {
        m_nextTabAction->setEnabled(
            m_tabHistory.canGoForward());
    }
}

void MarkdownEditorWindow::updateToolbarDocumentName()
{
    if (!m_toolbarDocumentLabel) {
        return;
    }
    const DocumentTab* tab =
        m_documentWorkspace
        && m_documentWorkspace->currentIndex() >= 0
        ? m_documentWorkspace->at(
              m_documentWorkspace->currentIndex())
        : nullptr;
    if (!tab) {
        m_toolbarDocumentLabel->setText(
            tr("未打开文档"));
        m_toolbarDocumentLabel->setToolTip(QString());
        return;
    }

    QString title = tab->title.trimmed();
    if (title.isEmpty()) {
        title = QFileInfo(tab->filePath).fileName();
    }
    if (title.isEmpty()) {
        title = tr("未命名");
    }
    const QString fullTitle =
        tab->dirty ? title + QStringLiteral(" *") : title;
    m_toolbarDocumentLabel->setText(
        m_toolbarDocumentLabel->fontMetrics().elidedText(
            fullTitle, Qt::ElideMiddle, 260));
    m_toolbarDocumentLabel->setToolTip(
        tab->filePath.isEmpty()
            ? fullTitle
            : QDir::toNativeSeparators(tab->filePath));
    m_toolbarDocumentLabel->setAccessibleName(
        tr("当前标签页：%1").arg(fullTitle));
}

void MarkdownEditorWindow::closeDocumentTab(int index)
{
    if (index < 0 || index >= m_documentWorkspace->count()) {
        return;
    }
    const DocumentTabType closingType = m_documentWorkspace->at(index)->type;
    const quint64 closingId =
        m_documentWorkspace->at(index)->id;
    const bool markdownTab = closingType == DocumentTabType::Markdown;
    if (m_liveEditor && closingId != 0) {
        m_liveEditor->removeState(
            QString::number(closingId));
    }
    if (index != m_documentWorkspace->currentIndex()) {
        activateDocumentTab(index);
    }
    if (markdownTab && !maybeSave()) {
        return;
    }
    if (m_secondaryTabIds.contains(closingId)) {
        m_secondaryTabIds.removeAll(closingId);
        m_secondaryOnlyTabIds.remove(closingId);
        if (m_secondaryEditor
            && m_secondaryEditor->document()
                == m_documentWorkspace->at(index)->document) {
            m_switchingSecondaryDocument = true;
            m_secondaryEditor->setDocument(
                new QTextDocument(m_secondaryEditor));
            m_switchingSecondaryDocument = false;
            m_secondaryActiveTabId = 0;
        }
        refreshSecondaryTabs();
    }

    if (m_documentWorkspace->count() == 1) {
        m_previewCoordinator->pauseVideo();
        clearDocumentTabs();
        showEmptyWorkspace();
        return;
    }

    int nextIndex = -1;
    for (int candidate = index + 1;
         candidate < m_documentWorkspace->count();
         ++candidate) {
        const DocumentTab* item =
            m_documentWorkspace->at(candidate);
        if (item
            && !m_secondaryOnlyTabIds.contains(item->id)) {
            nextIndex = candidate;
            break;
        }
    }
    if (nextIndex < 0) {
        for (int candidate = index - 1;
             candidate >= 0; --candidate) {
            const DocumentTab* item =
                m_documentWorkspace->at(candidate);
            if (item
                && !m_secondaryOnlyTabIds.contains(item->id)) {
                nextIndex = candidate;
                break;
            }
        }
    }
    if (nextIndex >= 0) {
        activateDocumentTab(nextIndex);
    } else {
        m_switchingDocument = true;
        m_editor->setDocument(
            new QTextDocument(m_editor));
        m_switchingDocument = false;
        m_documentWorkspace->setCurrentIndex(-1);
    }
    m_documentWorkspace->removeAt(index);
    if (WebExtensionPage* page =
            m_extensionPages.take(closingId)) {
        page->hide();
        page->deleteLater();
    }
    m_documentTabsController->refreshTabs();
    pruneTabHistory();
    if (closingType == DocumentTabType::Settings && m_settingsPage) {
        m_settingsPage->hide();
        m_settingsPage->deleteLater();
        m_settingsPage = nullptr;
    }
    updateWindowTitle();
    updateDocumentStatus();
    scheduleLinkRelations();
    m_documentTabsController->refreshOpenDocuments();
    m_previewStale = true;
    m_largePreviewPlaceholderShown = false;
    if (isPreviewVisible()) {
        if (m_editor->document()->characterCount()
            > kAutomaticPreviewCharacterLimit) {
            if (m_previewCoordinator->backend() == MarkdownRenderer::Backend::WebEngine) {
                renderPreview();
            } else {
                showLargeDocumentPreviewHint();
            }
        } else {
            renderPreview();
        }
    }
}

void MarkdownEditorWindow::applyHighlighterTheme()
{
    const QColor text =
        themeColor(QStringLiteral("appText"), "#E8EDF5");
    const QColor accent =
        themeColor(QStringLiteral("appAccent"), "#84B4FF");
    const QColor muted =
        themeColor(QStringLiteral("appTextMuted"), "#9AA7B8");
    const QColor code =
        themeColor(QStringLiteral("appCodeText"), "#F9A8D4");
    const QColor success =
        themeColor(QStringLiteral("appSuccess"), "#76D7B3");
    const QColor codeBackground =
        themeColor(QStringLiteral("appCodeSurface"), "#111827");
    if (m_highlighter) {
        m_highlighter->setThemePalette(
            text, accent, muted, code, success, codeBackground);
    }
    if (m_htmlHighlighter) {
        m_htmlHighlighter->setThemePalette(
            text, accent, muted, code, success, codeBackground);
    }
    if (m_structuredHighlighter) {
        m_structuredHighlighter->setThemePalette(
            text, accent, muted, code, success, codeBackground);
    }
}

bool MarkdownEditorWindow::maybeSaveAll()
{
    for (int index = 0; index < m_documentWorkspace->count(); ++index) {
        if (!m_documentWorkspace->at(index)->dirty) {
            continue;
        }
        activateDocumentTab(index);
        if (!maybeSave()) {
            return false;
        }
    }
    return true;
}

bool MarkdownEditorWindow::sessionPersistenceEnabled() const
{
    const QVariant configured =
        qApp->property("nebula.markdownEditor.sessionEnabled");
    return !configured.isValid() || configured.toBool();
}

void MarkdownEditorWindow::saveSession(bool persistUnsavedChanges)
{
    if (!sessionPersistenceEnabled()) {
        return;
    }
    storeActiveDocumentState();

    DocumentSessionData session;
    session.activeTab = 0;
    session.layoutMode = static_cast<int>(m_layoutMode);
    session.themeId =
        DesignThemeManager::instance()->currentThemeId();
    session.windowState = saveState(4);
    session.windowGeometry = saveGeometry();
    if (m_documentViewSplitter) {
        session.documentViewSplitterState =
            m_documentViewSplitter->saveState();
    }
    if (m_secondarySurfaceSplitter) {
        session.secondarySurfaceSplitterState =
            m_secondarySurfaceSplitter->saveState();
    }
    session.secondaryLayoutMode =
        static_cast<int>(m_secondaryLayoutMode);
    QVector<int> workspaceToSession(
        m_documentWorkspace->count(), -1);
    // When closing without saving, file-backed tabs restore from disk and
    // dirty untitled tabs are dropped from the persisted session.
    for (int index = 0; index < m_documentWorkspace->count(); ++index) {
        const DocumentTab* tab = m_documentWorkspace->at(index);
        if (tab->type == DocumentTabType::Settings) {
            continue;
        }
        if (!persistUnsavedChanges
            && tab->dirty && tab->filePath.isEmpty()) {
            continue;
        }
        const int sessionIndex =
            session.tabs.size();
        workspaceToSession[index] = sessionIndex;
        if (index == m_documentWorkspace->currentIndex()) {
            session.activeTab = sessionIndex;
        }
        DocumentSessionTab savedTab;
        savedTab.type = DocumentTypes::id(tab->type);
        savedTab.conversationId = tab->conversationId;
        savedTab.extensionId = tab->extensionId;
        savedTab.title = tab->title;
        savedTab.filePath = tab->filePath;
        const bool needsStoredContent =
            DocumentTypes::isEditable(tab->type)
            && ((persistUnsavedChanges && tab->dirty)
                || (tab->filePath.isEmpty() && !tab->dirty));
        if (needsStoredContent) {
            savedTab.content = tab->document->toPlainText();
            savedTab.savedContent = tab->savedContent;
        }
        savedTab.cursor = tab->cursorPosition;
        savedTab.scroll = tab->scrollValue;
        savedTab.previewScrollRatio =
            tab->previewScrollRatio;
        savedTab.dirty =
            persistUnsavedChanges && tab->dirty;
        session.tabs.append(savedTab);
    }
    for (quint64 tabId : m_secondaryTabIds) {
        const int workspaceIndex =
            m_documentWorkspace->indexOfId(tabId);
        if (workspaceIndex < 0
            || workspaceIndex >= workspaceToSession.size()) {
            continue;
        }
        const int sessionIndex =
            workspaceToSession.at(workspaceIndex);
        if (sessionIndex >= 0
            && !session.secondaryOrder.contains(
                sessionIndex)) {
            session.secondaryOrder.append(sessionIndex);
        }
    }
    if (!session.secondaryOrder.isEmpty()) {
        const int activeSecondaryWorkspaceIndex =
            m_documentWorkspace->indexOfId(
                m_secondaryActiveTabId);
        const int activeSecondarySessionIndex =
            activeSecondaryWorkspaceIndex >= 0
                && activeSecondaryWorkspaceIndex
                    < workspaceToSession.size()
            ? workspaceToSession.at(
                  activeSecondaryWorkspaceIndex)
            : -1;
        session.secondaryActiveTab =
            session.secondaryOrder.contains(
                activeSecondarySessionIndex)
                ? activeSecondarySessionIndex
                : session.secondaryOrder.first();
    }
    session.activeView =
        m_activeView == DocumentView::Secondary
            && !session.secondaryOrder.isEmpty()
        ? 1 : 0;

    QString error;
    if (!m_sessionStore.save(session, &error) && !error.isEmpty()) {
        showStatusMessage(
            tr("会话保存失败：%1").arg(error), 5000);
    }
}

bool MarkdownEditorWindow::restoreSession()
{
    if (!sessionPersistenceEnabled()) {
        return false;
    }
    DocumentSessionData session;
    QString error;
    if (!m_sessionStore.load(&session, &error)) {
        return false;
    }
    if (session.tabs.isEmpty()) {
        return false;
    }
    const bool hasAiTab = std::any_of(
        session.tabs.cbegin(), session.tabs.cend(),
        [](const DocumentSessionTab& tab) {
            return tab.type == QStringLiteral("ai");
        });
    if (hasAiTab
        && m_conversationController->conversations().isEmpty()) {
        loadAiConversations();
    }

    clearDocumentTabs();
    QVector<int> restoredIndexBySessionIndex(
        session.tabs.size(), -1);
    {
        const QSignalBlocker blocker(m_documentTabsController->tabBar());
        for (int savedIndex = 0;
             savedIndex < session.tabs.size();
             ++savedIndex) {
            const DocumentSessionTab& savedTab =
                session.tabs.at(savedIndex);
            const bool aiConversation =
                savedTab.type == QStringLiteral("ai");
            const DocumentTabType restoredType = aiConversation
                ? DocumentTabType::AiConversation
                : DocumentTypes::fromId(
                      savedTab.type,
                      DocumentTypes::fromPath(savedTab.filePath));
            if (restoredType == DocumentTabType::OfficeDocument) {
                const int restoredIndex =
                    openOfficeDocument(savedTab.filePath);
                restoredIndexBySessionIndex[savedIndex] =
                    restoredIndex;
                if (restoredIndex >= 0
                    && !savedTab.title.isEmpty()) {
                    DocumentTab* restored =
                        m_documentWorkspace->at(restoredIndex);
                    restored->title = savedTab.title;
                    m_documentTabsController->updateTab(
                        restoredIndex);
                }
                continue;
            }
            if (restoredType == DocumentTabType::PluginDocument) {
                const QString suffix =
                    QFileInfo(savedTab.filePath)
                        .suffix().toLower();
                QString pluginId;
                if (m_extensionRuntime) {
                    for (const Nebula::Extensions::Extension& extension :
                         m_extensionRuntime->extensions()) {
                        const bool handles = std::any_of(
                            extension.fileTypes.cbegin(),
                            extension.fileTypes.cend(),
                            [&suffix](
                                const Nebula::Extensions::
                                    ExtensionFileType& fileType) {
                                return fileType.extension == suffix;
                            });
                        if (handles) {
                            pluginId = extension.id;
                            break;
                        }
                    }
                }
                const int restoredIndex =
                    openPluginDocument(
                        pluginId, savedTab.filePath);
                restoredIndexBySessionIndex[savedIndex] =
                    restoredIndex;
                if (restoredIndex >= 0
                    && !savedTab.title.isEmpty()) {
                    DocumentTab* restored =
                        m_documentWorkspace->at(restoredIndex);
                    restored->title = savedTab.title;
                    m_documentTabsController->updateTab(
                        restoredIndex);
                }
                continue;
            }
            if (restoredType == DocumentTabType::WebExtension) {
                const int restoredIndex =
                    openWebExtension(savedTab.extensionId);
                restoredIndexBySessionIndex[savedIndex] =
                    restoredIndex;
                if (restoredIndex >= 0
                    && !savedTab.title.isEmpty()) {
                    DocumentTab* restored =
                        m_documentWorkspace->at(restoredIndex);
                    restored->title = savedTab.title;
                    m_documentTabsController->updateTab(
                        restoredIndex);
                }
                continue;
            }
            const QString& conversationId = savedTab.conversationId;
            const QString& title = savedTab.title;
            const QString& filePath = savedTab.filePath;
            QString content = savedTab.content;
            QString savedContent = savedTab.savedContent;
            bool dirty = savedTab.dirty;

            if (aiConversation) {
                const Conversation* conversation =
                    m_conversationController->findById(
                        conversationId);
                content = conversation
                    ? buildAiTranscript(*conversation)
                    : QStringLiteral("# NEBULA\n\n");
                savedContent = content;
                dirty = false;
            } else if (!DocumentTypes::isReadOnlyFile(restoredType)
                       && !filePath.isEmpty()
                       && QFile::exists(filePath)) {
                QFile source(filePath);
                if (source.open(QIODevice::ReadOnly | QIODevice::Text)) {
                    QTextStream stream(&source);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
                    stream.setCodec("UTF-8");
#else
                    stream.setEncoding(QStringConverter::Utf8);
#endif
                    const QString fileContent = stream.readAll();
                    if (!dirty) {
                        content = fileContent;
                        savedContent = fileContent;
                    } else if (savedContent.isEmpty()) {
                        savedContent = fileContent;
                    }
                }
            }
            if (savedContent.isEmpty()) {
                savedContent = content;
            }
            dirty = dirty || content != savedContent;

            const bool chunkedLoad =
                content.size() > kChunkedLoadCharacterLimit;
            const int index = addDocumentTab(
                chunkedLoad
                    ? content.left(kInitialLoadChunkCharacters)
                    : content,
                aiConversation ? QString() : filePath,
                aiConversation ? QStringLiteral("NEBULA") : title, false,
                restoredType,
                aiConversation ? conversationId : QString(),
                chunkedLoad);
            restoredIndexBySessionIndex[savedIndex] =
                index;
            DocumentTab* tab = m_documentWorkspace->at(index);
            tab->savedContent = savedContent;
            tab->dirty = dirty;
            if (chunkedLoad) {
                const quint64 loadSerial =
                    m_documentWorkspace->beginLargeLoad(
                        index, content,
                        kInitialLoadChunkCharacters);
                QTimer::singleShot(0, this, [this, loadSerial] {
                    continueLargeDocumentLoad(loadSerial);
                });
            }
            tab->cursorPosition = savedTab.cursor;
            tab->scrollValue = savedTab.scroll;
            tab->previewScrollRatio =
                savedTab.previewScrollRatio;
            m_documentTabsController->updateTab(index);

        }
    }

    m_secondaryTabIds.clear();
    m_secondaryOnlyTabIds.clear();
    for (int sessionIndex : session.secondaryOrder) {
        if (sessionIndex < 0
            || sessionIndex
                >= restoredIndexBySessionIndex.size()) {
            continue;
        }
        const int workspaceIndex =
            restoredIndexBySessionIndex.at(
                sessionIndex);
        if (workspaceIndex < 0
            || workspaceIndex
                >= m_documentWorkspace->count()) {
            continue;
        }
        const DocumentTab* tab =
            m_documentWorkspace->at(workspaceIndex);
        if (tab && !m_secondaryTabIds.contains(tab->id)) {
            m_secondaryTabIds.append(tab->id);
            m_secondaryOnlyTabIds.insert(tab->id);
        }
    }
    refreshPrimaryTabMembership();

    const QString& sessionTheme = session.themeId;
    if (!sessionTheme.isEmpty()
        && !qApp->property(
               "nebula.markdownEditor.themeOverride").toBool()
        && sessionTheme
            != DesignThemeManager::instance()->currentThemeId()) {
        DesignThemeManager::instance()->selectTheme(sessionTheme);
    }
    if (!session.windowGeometry.isEmpty()) {
        restoreGeometry(session.windowGeometry);
    }
    if (!session.windowState.isEmpty()) {
        restoreState(session.windowState, 4);
    }
    if (m_mainToolBar) {
        m_mainToolBar->show();
    }
    if (m_workspaceCommandBar) {
        m_workspaceCommandBar->show();
    }

    const int activeTab = qBound(
        0, session.activeTab, m_documentWorkspace->count() - 1);
    m_documentWorkspace->setCurrentIndex(-1);
    m_documentTabsController->selectTab(activeTab, false);
    activateDocumentTab(activeTab);
    const int layoutMode = qBound(
        0, session.layoutMode,
        static_cast<int>(LayoutMode::Live));
    applyLayoutMode(static_cast<LayoutMode>(layoutMode));
    if (!m_secondaryTabIds.isEmpty()) {
        m_secondaryLayoutMode =
            static_cast<LayoutMode>(qBound(
                0, session.secondaryLayoutMode,
                static_cast<int>(LayoutMode::Live)));
        quint64 activeSecondaryId =
            m_secondaryTabIds.first();
        if (session.secondaryActiveTab >= 0
            && session.secondaryActiveTab
                < restoredIndexBySessionIndex.size()) {
            const int workspaceIndex =
                restoredIndexBySessionIndex.at(
                    session.secondaryActiveTab);
            const DocumentTab* activeSecondary =
                workspaceIndex >= 0
                ? m_documentWorkspace->at(workspaceIndex)
                : nullptr;
            if (activeSecondary
                && m_secondaryTabIds.contains(
                    activeSecondary->id)) {
                activeSecondaryId =
                    activeSecondary->id;
            }
        }
        m_secondaryActiveTabId =
            activeSecondaryId;
        refreshSecondaryTabs(activeSecondaryId);
        applySecondaryLayoutMode(
            m_secondaryLayoutMode);
        if (!session.documentViewSplitterState.isEmpty()
            && m_documentViewSplitter) {
            m_documentViewSplitter->restoreState(
                session.documentViewSplitterState);
        }
        if (!session.secondarySurfaceSplitterState.isEmpty()
            && m_secondarySurfaceSplitter) {
            m_secondarySurfaceSplitter->restoreState(
                session.secondarySurfaceSplitterState);
        }
        if (session.activeView == 1) {
            setActiveDocumentView(
                DocumentView::Secondary);
        }
    }
    return true;
}

void MarkdownEditorWindow::clearDocumentTabs()
{
    resetTabHistory();
    m_secondaryTabIds.clear();
    m_secondaryOnlyTabIds.clear();
    m_secondaryActiveTabId = 0;
    if (m_secondaryEditor) {
        m_switchingSecondaryDocument = true;
        QTextDocument* blankSecondary =
            new QTextDocument(m_secondaryEditor);
        blankSecondary->setDocumentLayout(
            new QPlainTextDocumentLayout(blankSecondary));
        m_secondaryEditor->setDocument(blankSecondary);
        m_switchingSecondaryDocument = false;
    }
    if (m_secondaryView) {
        m_secondaryView->hide();
    }
    for (WebExtensionPage* page : m_extensionPages) {
        if (page) {
            page->hide();
            page->deleteLater();
        }
    }
    m_extensionPages.clear();
    m_switchingDocument = true;
    QTextDocument* blank = new QTextDocument(m_editor);
    blank->setDocumentLayout(new QPlainTextDocumentLayout(blank));
    m_editor->setDocument(blank);
    if (m_editorCommands) {
        m_editorCommands->refreshHistoryState();
    }
    m_highlighter = nullptr;
    m_htmlHighlighter = nullptr;
    m_structuredHighlighter = nullptr;

    m_documentWorkspace->clear();
    m_documentWorkspace->setCurrentIndex(-1);
    m_documentTabsController->refreshTabs();
    refreshPrimaryTabMembership();
    setActiveDocumentView(DocumentView::Primary);
    m_switchingDocument = false;
}

void MarkdownEditorWindow::refreshThemeChoices()
{
    DesignThemeManager* manager = DesignThemeManager::instance();
    if (m_themeMenuButton) {
        m_themeMenuButton->setToolTip(
            tr("%1\n%2")
                .arg(manager->currentThemeName(),
                     manager->usesExternalStyleTemplate()
                         ? tr("使用外部 app.qss")
                         : tr("使用内置样式模板")));
    }
    if (m_backlinksButton) {
        m_backlinksButton->setIcon(themedIcon(
            QStringLiteral("ic_fluent_arrow_import_20_regular"),
            16));
    }
    if (m_outlinksButton) {
        m_outlinksButton->setIcon(themedIcon(
            QStringLiteral("ic_fluent_arrow_export_20_regular"),
            16));
    }
    if (m_moreOptionsButton) {
        m_moreOptionsButton->setIcon(themedIcon(
            QStringLiteral(
                "ic_fluent_more_vertical_20_regular"),
            16));
    }
    if (m_secondaryMoreOptionsButton) {
        m_secondaryMoreOptionsButton->setIcon(themedIcon(
            QStringLiteral(
                "ic_fluent_more_vertical_20_regular"),
            16));
    }

    if (m_themeGroup) {
        for (QAction* action : m_themeGroup->actions()) {
            action->setChecked(
                action->data().toString() == manager->currentThemeId());
        }
    }
    const QIcon applicationIcon = markdownEditorApplicationIcon();
    setWindowIcon(applicationIcon);
    qApp->setWindowIcon(applicationIcon);
}

void MarkdownEditorWindow::selectTheme(const QString& themeId)
{
    if (m_themeSwitching) {
        refreshThemeChoices();
        return;
    }
    if (themeId.isEmpty()
        || themeId == DesignThemeManager::instance()->currentThemeId()) {
        refreshThemeChoices();
        return;
    }

    const QPixmap previousTheme = m_themeSnapshot.isNull()
        ? grab() : m_themeSnapshot;
    m_themeSnapshot = QPixmap();
    if (!m_themeTransition) {
        m_themeTransition = new ThemeTransition(this);
        m_themeTransition->setBlurEnabled(false);
        connect(m_themeTransition, &ThemeTransition::transitionFinished,
                this, [this] {
                    m_themeSwitching = false;
                    if (m_themeMenuButton) {
                        m_themeMenuButton->setEnabled(true);
                    }
                    if (m_themeGroup) {
                        for (QAction* action : m_themeGroup->actions()) {
                            action->setEnabled(true);
                        }
                    }
                    refreshThemeChoices();
                });
    }

    m_themeSwitching = true;
    if (m_themeMenuButton) {
        m_themeMenuButton->setEnabled(false);
    }
    if (m_themeGroup) {
        for (QAction* action : m_themeGroup->actions()) {
            action->setEnabled(false);
        }
    }

    const QPoint center = m_themeMenuButton
        && m_themeMenuButton->isVisible()
        ? m_themeMenuButton->mapTo(this, m_themeMenuButton->rect().center())
        : rect().center();
    m_themeTransition->setTransitionSnapshots(previousTheme, QPixmap());
    m_themeTransition->startTransition(
        center, ThemeTransition::AnimationType::Circle, 2000);
    // 先用缓存的旧画面立即绘制第一帧，再让主题加载占用下一轮事件循环。
    m_themeTransition->repaint();

    QTimer::singleShot(0, this, [this, themeId] {
        if (DesignThemeManager::instance()->selectTheme(themeId)) {
            return;
        }
        if (m_themeTransition) {
            m_themeTransition->hide();
        }
        m_themeSwitching = false;
        if (m_themeMenuButton) {
            m_themeMenuButton->setEnabled(true);
        }
        if (m_themeGroup) {
            for (QAction* action : m_themeGroup->actions()) {
                action->setEnabled(true);
            }
        }
        QMessageBox::warning(
            this, tr("主题加载失败"),
            tr("无法应用主题：%1").arg(themeId));
        refreshThemeChoices();
    });
}

void MarkdownEditorWindow::updateFormattingToolBarVisibility()
{
    if (!m_formatToolBar) {
        return;
    }
    const bool hasActiveDocument =
        m_documentWorkspace
        && m_documentWorkspace->currentIndex() >= 0;
    const DocumentTab* activeTab =
        hasActiveDocument
        ? m_documentWorkspace->at(
              m_documentWorkspace->currentIndex())
        : nullptr;
    const bool markdownDocument =
        activeTab
        && activeTab->type == DocumentTabType::Markdown;
    m_formatToolBar->setVisible(
        markdownDocument
        && m_layoutMode != LayoutMode::Preview);
}

void MarkdownEditorWindow::updateActiveDocumentLayout()
{
    updateFormattingToolBarVisibility();
    const DocumentTab* activeTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    if (!activeTab) {
        if (m_splitter) {
            m_splitter->hide();
        }
        if (m_secondaryView
            && m_secondaryView->isVisible()) {
            if (m_emptyWorkspacePage) {
                m_emptyWorkspacePage->hide();
            }
            if (m_settingsPage) {
                m_settingsPage->hide();
            }
            if (m_relationshipGraphPage) {
                m_relationshipGraphPage->setVisible(false);
            }
            if (m_aiExtensionsPage) {
                m_aiExtensionsPage->hide();
            }
            return;
        }
        if (m_settingsPage) {
            m_settingsPage->hide();
        }
        if (m_relationshipGraphPage) {
            m_relationshipGraphPage->setVisible(false);
        }
        if (m_aiExtensionsPage) {
            m_aiExtensionsPage->hide();
        }
        for (WebExtensionPage* page : m_extensionPages) {
            if (page) {
                page->hide();
            }
        }
        if (m_emptyWorkspacePage) {
            m_emptyWorkspacePage->show();
            m_emptyWorkspacePage->raise();
        }
        return;
    }
    if (m_emptyWorkspacePage) {
        m_emptyWorkspacePage->hide();
    }
    const bool settingsTab =
        activeTab && activeTab->type == DocumentTabType::Settings;
    const bool graphTab =
        activeTab
        && activeTab->type == DocumentTabType::RelationshipGraph;
    const bool extensionsTab =
        activeTab
        && activeTab->type == DocumentTabType::AiExtensions;
    const bool webExtensionTab =
        activeTab
        && (activeTab->type == DocumentTabType::WebExtension
            || activeTab->type
                == DocumentTabType::OfficeDocument
            || activeTab->type
                == DocumentTabType::PluginDocument);
    for (auto it = m_extensionPages.begin();
         it != m_extensionPages.end(); ++it) {
        if (!it.value()) {
            continue;
        }
        it.value()->setVisible(
            webExtensionTab
            && activeTab
            && it.key() == activeTab->id);
    }
    if (webExtensionTab) {
        if (m_splitter) {
            m_splitter->hide();
        }
        if (m_settingsPage) {
            m_settingsPage->hide();
        }
        if (m_relationshipGraphPage) {
            m_relationshipGraphPage->setVisible(false);
        }
        if (m_aiExtensionsPage) {
            m_aiExtensionsPage->hide();
        }
        WebExtensionPage* page =
            m_extensionPages.value(activeTab->id);
        if (page) {
            page->show();
            page->raise();
        }
        return;
    }
    if (extensionsTab) {
        if (m_splitter) {
            m_splitter->hide();
        }
        if (m_settingsPage) {
            m_settingsPage->hide();
        }
        if (m_relationshipGraphPage) {
            m_relationshipGraphPage->setVisible(false);
        }
        if (m_aiExtensionsPage) {
            m_aiExtensionsPage->show();
            m_aiExtensionsPage->raise();
        }
        return;
    }
    if (m_aiExtensionsPage) {
        m_aiExtensionsPage->hide();
    }
    if (graphTab) {
        if (m_splitter) {
            m_splitter->hide();
        }
        if (m_settingsPage) {
            m_settingsPage->hide();
        }
        if (m_aiExtensionsPage) {
            m_aiExtensionsPage->hide();
        }
        if (m_relationshipGraphPage) {
            m_relationshipGraphPage->setVisible(true);
        }
        return;
    }
    if (m_relationshipGraphPage) {
        m_relationshipGraphPage->setVisible(false);
    }
    if (settingsTab) {
        if (m_splitter) {
            m_splitter->hide();
        }
        if (m_settingsPage) {
            m_settingsPage->show();
        }
        return;
    }
    if (m_settingsPage) {
        m_settingsPage->hide();
    }
    if (m_splitter) {
        m_splitter->show();
        m_splitter->raise();
    }

    const bool readOnlyPreview =
        activeTab && DocumentTypes::isReadOnlyFile(activeTab->type);
    const bool liveDocument =
        activeTab && activeTab->type == DocumentTabType::Markdown
        && m_liveEditor;
    const bool liveVisible =
        !readOnlyPreview && liveDocument
        && m_layoutMode == LayoutMode::Live;
    const LayoutMode effectiveMode =
        m_layoutMode == LayoutMode::Live && !liveDocument
        ? LayoutMode::Split : m_layoutMode;
    const bool showEditor =
        !readOnlyPreview
        && (liveVisible
            || effectiveMode == LayoutMode::Edit
            || effectiveMode == LayoutMode::Split);
    const bool showPreview =
        readOnlyPreview
        || effectiveMode == LayoutMode::Preview
        || effectiveMode == LayoutMode::Split;
    if (m_documentSkillDock
        && m_documentSkillDock->isVisible()
        && m_layoutMode != LayoutMode::Edit) {
        m_documentSkillPanel->cancelTask();
        m_documentSkillDock->hide();
    }
    if (m_editorPane) {
        m_editorPane->setVisible(showEditor);
    }
    if (m_previewPane) {
        m_previewPane->setVisible(showPreview);
    }
    if (m_editorStack) {
        m_editorStack->setCurrentWidget(
            liveVisible ? static_cast<QWidget*>(m_liveEditor->widget())
                        : static_cast<QWidget*>(m_editor));
    }
    if (liveVisible) {
        m_formatToolBar->setLiveHistoryState(false, false);
        syncLiveEditorFromSource();
        m_liveEditor->widget()->raise();
        m_liveEditor->widget()->updateGeometry();
        m_liveEditor->focus();
        QTimer::singleShot(0, this, [this] {
            if (m_layoutMode != LayoutMode::Live
                || !m_liveEditor
                || !m_editorStack
                || m_editorStack->currentWidget()
                    != m_liveEditor->widget()) {
                return;
            }
            m_liveEditor->widget()->updateGeometry();
            m_liveEditor->focus();
        });
    }
    if (m_splitter) {
        if (showEditor && showPreview) {
            m_splitter->setSizes({
                kDefaultEditorPaneWidth,
                kDefaultPreviewPaneWidth});
        } else if (showEditor) {
            m_splitter->setSizes({1, 0});
        } else if (showPreview) {
            m_splitter->setSizes({0, 1});
        }
    }
}

void MarkdownEditorWindow::applyLayoutMode(LayoutMode mode)
{
    if (m_activeView == DocumentView::Secondary
        && m_secondaryView
        && m_secondaryView->isVisible()) {
        applySecondaryLayoutMode(mode);
        return;
    }
    bool liveSizeFallback = false;
    if (mode == LayoutMode::Live
        && m_documentWorkspace
        && m_documentWorkspace->currentIndex() >= 0) {
        const DocumentTab* requestedTab =
            m_documentWorkspace->at(
                m_documentWorkspace->currentIndex());
        if (requestedTab
            && requestedTab->type == DocumentTabType::Markdown
            && requestedTab->document
            && requestedTab->document->characterCount() - 1
                > kChunkedLoadCharacterLimit) {
            mode = LayoutMode::Split;
            liveSizeFallback = true;
        }
    }
    if (m_layoutMode == LayoutMode::Live
        && mode != LayoutMode::Live
        && m_liveEditor) {
        m_liveEditor->flush();
        if (m_formatToolBar) {
            m_formatToolBar->restoreSourceHistoryState();
        }
    }
    m_layoutMode = mode;
    if (m_selectionTranslationController
        && (mode == LayoutMode::Preview
            || mode == LayoutMode::Live)) {
        m_selectionTranslationController->dismiss();
    }
    updateViewModeButtons();
    const DocumentTab* activeTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    const bool graphTab =
        activeTab
        && activeTab->type == DocumentTabType::RelationshipGraph;
    const bool extensionsTab =
        activeTab
        && activeTab->type == DocumentTabType::AiExtensions;
    const bool webExtensionTab =
        activeTab
        && (activeTab->type == DocumentTabType::WebExtension
            || activeTab->type
                == DocumentTabType::OfficeDocument
            || activeTab->type
                == DocumentTabType::PluginDocument);
    if (!activeTab) {
        m_viewActions->setLayoutMode(static_cast<int>(mode));
        updateActiveDocumentLayout();
        return;
    }
    if (mode == LayoutMode::Live
        && activeTab->type == DocumentTabType::Markdown) {
        if (!ensureLiveEditor()) {
            m_layoutMode = LayoutMode::Edit;
            m_viewActions->setLayoutMode(
                static_cast<int>(LayoutMode::Edit));
            updateViewModeButtons();
            updateActiveDocumentLayout();
            return;
        }
    }
    m_viewActions->setLayoutMode(static_cast<int>(mode));
    updateActiveDocumentLayout();

    const bool settingsTab =
        activeTab && activeTab->type == DocumentTabType::Settings;
    if (graphTab || extensionsTab || webExtensionTab) {
        showStatusMessage(
            tr("当前页面不套用文档布局"), 1800);
        return;
    }
    if (settingsTab) {
        showStatusMessage(tr("设置页不套用编辑布局"), 1800);
        return;
    }
    const bool readOnlyPreview =
        activeTab && DocumentTypes::isReadOnlyFile(activeTab->type);
    const bool liveDocument =
        activeTab && activeTab->type == DocumentTabType::Markdown;
    const LayoutMode effectiveMode =
        mode == LayoutMode::Live && !liveDocument
        ? LayoutMode::Split : mode;
    const bool showPreview =
        readOnlyPreview
        || effectiveMode == LayoutMode::Preview
        || effectiveMode == LayoutMode::Split;
    if (mode == LayoutMode::Live && liveDocument) {
        setRendererStatus(
            tr("Markdown: CodeMirror 实时预览"),
            tr("当前编辑器：CodeMirror 6 Live Preview"));
    }
    if (showPreview) {
        if (m_previewStale
            && m_editor->document()->characterCount()
                > kAutomaticPreviewCharacterLimit) {
            if (m_previewCoordinator->backend() == MarkdownRenderer::Backend::WebEngine) {
                renderPreview();
            } else {
                showLargeDocumentPreviewHint();
            }
        } else if (m_previewStale) {
            renderPreview();
        } else {
            schedulePreview();
        }
    } else {
        m_renderTimer->stop();
        m_previewStale = true;
    }
    const QString modeName =
        readOnlyPreview
            ? tr("%1只读预览")
                  .arg(DocumentTypes::label(activeTab->type))
            : (mode == LayoutMode::Edit
                   ? tr("编辑模式")
                   : (mode == LayoutMode::Preview
                          ? tr("预览模式")
                          : (mode == LayoutMode::Split
                                 ? tr("分屏模式")
                                 : tr("所见即所得"))));
    showStatusMessage(tr("已切换到%1").arg(modeName), 1800);
    if (liveSizeFallback) {
        showStatusMessage(
            tr("文档超过 50 万字符，已回退到分屏模式以保持流畅。"),
            5000);
    }
}

void MarkdownEditorWindow::applySecondaryLayoutMode(LayoutMode mode)
{
    if (mode == LayoutMode::Live) {
        mode = LayoutMode::Split;
    }
    if (m_secondarySelectionTranslationController
        && mode == LayoutMode::Preview) {
        m_secondarySelectionTranslationController->dismiss();
    }
    m_secondaryLayoutMode = mode;
    m_secondaryPreviewStale = true;
    updateSecondaryLayout();
    updateViewModeButtons();
    if (isSecondaryPreviewVisible()) {
        scheduleSecondaryPreview();
    } else if (m_secondaryRenderTimer) {
        m_secondaryRenderTimer->stop();
    }
}

void MarkdownEditorWindow::updateSecondaryLayout()
{
    if (!m_secondaryEditorPane || !m_secondaryPreviewPane
        || !m_secondarySurfaceSplitter) {
        return;
    }
    const int workspaceIndex = m_secondaryActiveTabId != 0
        ? m_documentWorkspace->indexOfId(
              m_secondaryActiveTabId) : -1;
    const DocumentTab* tab = workspaceIndex >= 0
        ? m_documentWorkspace->at(workspaceIndex) : nullptr;
    const bool readOnly =
        tab && DocumentTypes::isReadOnlyFile(tab->type);
    const bool showEditor =
        !readOnly
        && (m_secondaryLayoutMode == LayoutMode::Edit
            || m_secondaryLayoutMode == LayoutMode::Split);
    const bool showPreview =
        readOnly
        || m_secondaryLayoutMode == LayoutMode::Preview
        || m_secondaryLayoutMode == LayoutMode::Split;
    m_secondaryEditorPane->setVisible(showEditor);
    m_secondaryPreviewPane->setVisible(showPreview);
    if (m_secondaryLayoutMode == LayoutMode::Split) {
        m_secondarySurfaceSplitter->setSizes({320, 400});
    } else if (showEditor) {
        m_secondarySurfaceSplitter->setSizes({1, 0});
    } else if (showPreview) {
        m_secondarySurfaceSplitter->setSizes({0, 1});
    }
    const int secondaryIndex =
        m_secondaryTabIds.indexOf(m_secondaryActiveTabId);
    if (m_secondaryPreviousTabButton) {
        m_secondaryPreviousTabButton->setEnabled(
            secondaryIndex > 0);
    }
    if (m_secondaryNextTabButton) {
        m_secondaryNextTabButton->setEnabled(
            secondaryIndex >= 0
            && secondaryIndex + 1
                < m_secondaryTabIds.size());
    }
    if (m_secondaryToolbarDocumentLabel && tab) {
        const QString title = tab->title.isEmpty()
            ? tr("未命名.md") : tab->title;
        const QString display = tab->dirty
            ? title + QStringLiteral(" *") : title;
        m_secondaryToolbarDocumentLabel->setText(
            m_secondaryToolbarDocumentLabel->fontMetrics()
                .elidedText(display, Qt::ElideMiddle, 240));
        m_secondaryToolbarDocumentLabel->setToolTip(
            tab->filePath.isEmpty()
                ? display
                : QDir::toNativeSeparators(tab->filePath));
    }
}

bool MarkdownEditorWindow::isSecondaryPreviewVisible() const
{
    return m_secondaryView && m_secondaryView->isVisible()
        && m_secondaryPreviewPane
        && !m_secondaryPreviewPane->isHidden();
}

void MarkdownEditorWindow::scheduleSecondaryPreview()
{
    m_secondaryPreviewStale = true;
    if (m_secondaryRenderTimer
        && isSecondaryPreviewVisible()) {
        m_secondaryRenderTimer->start();
    }
}

void MarkdownEditorWindow::renderSecondaryPreview()
{
    if (m_secondaryRenderTimer) {
        m_secondaryRenderTimer->stop();
    }
    if (!m_secondaryPreviewCoordinator
        || !isSecondaryPreviewVisible()) {
        m_secondaryPreviewStale = true;
        return;
    }
    const int index = m_secondaryActiveTabId != 0
        ? m_documentWorkspace->indexOfId(
              m_secondaryActiveTabId) : -1;
    const DocumentTab* tab = index >= 0
        ? m_documentWorkspace->at(index) : nullptr;
    if (!tab || !tab->document) {
        m_secondaryPreviewStale = true;
        return;
    }
    const QString source = tab->document->toPlainText();
    const PreviewStyle style =
        PreviewThemeStyle::load(m_darkTheme);
    qreal ratio = 0.0;
    if (m_secondaryPreviewCoordinator->widget()) {
        ratio = m_secondaryPreviewCoordinator->scrollRatio();
    }
    if (DocumentTypes::isStructuredSource(tab->type)) {
        const StructuredSourceAnalysis analysis =
            StructuredSourceFormatter::analyze(
                tab->type, source);
        m_secondaryPreviewCoordinator->renderStructuredSource(
            analysis.preview,
            DocumentTypes::isJson(tab->type)
                ? QStringLiteral("json")
                : QStringLiteral("xml"),
            analysis.diagnostic, analysis.valid, style);
    } else if (tab->type == DocumentTabType::Pdf) {
        m_secondaryPreviewCoordinator->renderPdf(
            QUrl::fromLocalFile(tab->filePath), style);
    } else if (tab->type == DocumentTabType::Image) {
        m_secondaryPreviewCoordinator->renderImage(
            QUrl::fromLocalFile(tab->filePath),
            QFileInfo(tab->filePath).fileName(), style);
    } else if (tab->type == DocumentTabType::Video) {
        m_secondaryPreviewCoordinator->renderVideo(
            QUrl::fromLocalFile(tab->filePath),
            QFileInfo(tab->filePath).fileName(), style);
    } else {
        PreviewContentType type = PreviewContentType::Markdown;
        if (tab->type == DocumentTabType::Html) {
            type = PreviewContentType::Html;
        } else if (tab->type == DocumentTabType::Text) {
            type = PreviewContentType::Text;
        }
        const QString previewSource =
            type == PreviewContentType::Markdown
            ? Nebula::RelationshipGraph::WikiLink::
                  renderAsMarkdownLinks(source)
            : source;
        m_secondaryPreviewCoordinator->render(
            previewSource, renderOptions(), style, ratio, type);
    }
    m_secondaryPreviewStale = false;
}

void MarkdownEditorWindow::updateSecondaryViewModeButtons()
{
    if (m_secondaryViewModeButtons.isEmpty()) {
        return;
    }
    const QVector<LayoutMode> modes = {
        LayoutMode::Edit, LayoutMode::Preview,
        LayoutMode::Split, LayoutMode::Live
    };
    const QColor selectedColor = themeColor(
        QStringLiteral("appAccent"), "#7C5CFC");
    const QColor idleColor = themeColor(
        QStringLiteral("appTextMuted"), "#9AA7B8");
    for (int index = 0;
         index < m_secondaryViewModeButtons.size()
             && index < modes.size();
         ++index) {
        QToolButton* button =
            m_secondaryViewModeButtons.at(index);
        const bool selected =
            modes.at(index) == m_secondaryLayoutMode;
        button->setChecked(selected);
        button->setIcon(Nebula::Icons::icon(
            button->property("viewModeIcon").toString(),
            17, selected ? selectedColor : idleColor));
    }
}

void MarkdownEditorWindow::activateRelativeSecondaryTab(
    int offset)
{
    if (!m_secondaryTabs
        || m_secondaryTabIds.size() <= 1) {
        return;
    }
    const int current = m_secondaryTabIds.indexOf(
        m_secondaryActiveTabId);
    if (current < 0) {
        return;
    }
    const int next = qBound(
        0, current + offset,
        m_secondaryTabIds.size() - 1);
    if (next != current) {
        const quint64 id = m_secondaryTabIds.at(next);
        activateSecondaryTab(next);
        rebuildSecondaryTabBar(id);
        setActiveDocumentView(DocumentView::Secondary);
    }
}

void MarkdownEditorWindow::applyTheme(bool renderContent)
{
    const EditorThemeStyle style = EditorThemeStyle::load();
    const bool hasBackgroundImage =
        DesignThemeManager::instance()->hasBackgroundImage();
    m_darkTheme = style.darkTheme;
    setStyleSheet(style.stylesheet);
    if (m_editorPane) {
        m_editorPane->setAttribute(
            Qt::WA_TranslucentBackground,
            hasBackgroundImage);
        m_editorPane->setAutoFillBackground(false);
    }
    if (m_editorStack) {
        m_editorStack->setAttribute(
            Qt::WA_TranslucentBackground,
            hasBackgroundImage);
        m_editorStack->setAutoFillBackground(false);
    }
    if (m_editor) {
        m_editor->setAttribute(
            Qt::WA_TranslucentBackground,
            hasBackgroundImage);
        m_editor->setAutoFillBackground(false);
        m_editor->viewport()->setAttribute(
            Qt::WA_TranslucentBackground,
            hasBackgroundImage);
        m_editor->viewport()->setAutoFillBackground(false);
    }
    refreshUpdateButton();
    QFont editorFont = style.editorFont;
    editorFont.setPointSizeF(
        editorFont.pointSizeF()
        * ContentZoom::kDefaultFactor);
    m_editor->setBaseFont(editorFont);
    if (m_secondaryEditor) {
        m_secondaryEditor->setBaseFont(editorFont);
        m_secondaryEditor->setThemeColors(
            style.hover.alpha() == 0 ? style.raised : style.hover,
            style.muted,
            style.accent);
        m_secondaryEditor->viewport()->setAttribute(
            Qt::WA_TranslucentBackground,
            hasBackgroundImage);
        m_secondaryEditor->viewport()->setAutoFillBackground(
            !hasBackgroundImage);
    }
    if (m_highlighter) {
        m_highlighter->setThemePalette(
            style.text, style.accent, style.muted, style.codeText,
            style.success, style.codeBackground);
    }
    if (m_htmlHighlighter) {
        m_htmlHighlighter->setThemePalette(
            style.text, style.accent, style.muted, style.codeText,
            style.success, style.codeBackground);
    }
    if (m_structuredHighlighter) {
        m_structuredHighlighter->setThemePalette(
            style.text, style.accent, style.muted, style.codeText,
            style.success, style.codeBackground);
    }
    m_editor->setThemeColors(
        style.hover.alpha() == 0 ? style.raised : style.hover,
        style.muted,
        style.accent);
    if (m_background) {
        m_background->refreshFromTheme();
    }
    m_windowChrome->setDarkTheme(m_darkTheme);
    m_previewCoordinator->applyStyle(
        PreviewThemeStyle::load(m_darkTheme));
    if (m_secondaryPreviewCoordinator) {
        m_secondaryPreviewCoordinator->applyStyle(
            PreviewThemeStyle::load(m_darkTheme));
    }
    if (m_liveEditor) {
        m_liveEditor->setTheme(style.liveEditorTheme());
    }
    if (m_relationshipGraphPage) {
        m_relationshipGraphPage->applyTheme(m_darkTheme);
    }
    if (renderContent) {
        refreshActionIcons();
    }
    m_previewStale = true;
    m_largePreviewPlaceholderShown = false;
    if (renderContent && isPreviewVisible()
        && m_editor->document()->characterCount()
            <= kAutomaticPreviewCharacterLimit) {
        renderPreview();
    } else if (renderContent && isPreviewVisible()) {
        if (m_previewCoordinator->backend()
            == MarkdownRenderer::Backend::WebEngine) {
            renderPreview();
        } else {
            showLargeDocumentPreviewHint();
        }
    }
    if (renderContent && isSecondaryPreviewVisible()) {
        scheduleSecondaryPreview();
    }
}

void MarkdownEditorWindow::bindActionIcon(
    QAction* action, const QString& iconName, int size)
{
    if (!action || iconName.isEmpty()) {
        return;
    }
    m_actionIcons.insert(action, {iconName, size});
    action->setIcon(themedIcon(iconName, size));
}

void MarkdownEditorWindow::refreshActionIcons()
{
    for (auto it = m_actionIcons.cbegin();
         it != m_actionIcons.cend(); ++it) {
        const QIcon next =
            themedIcon(it.value().first, it.value().second);
        if (it.key()->icon().cacheKey() != next.cacheKey()) {
            it.key()->setIcon(next);
        }
    }
    if (m_themeMenuButton) {
        const QIcon next = themedIcon(
            QStringLiteral("ic_fluent_color_20_regular"), 16);
        if (m_themeMenuButton->icon().cacheKey()
            != next.cacheKey()) {
            m_themeMenuButton->setIcon(next);
        }
    }
    if (m_emptyWorkspacePage) {
        if (auto* icon = m_emptyWorkspacePage->findChild<QLabel*>(
                QStringLiteral("EmptyWorkspaceIcon"))) {
            icon->setPixmap(themedIcon(
                QStringLiteral(
                    "ic_fluent_document_text_20_regular"),
                44).pixmap(44, 44));
        }
        if (auto* button =
                m_emptyWorkspacePage->findChild<QPushButton*>(
                    QStringLiteral(
                        "EmptyWorkspaceNewButton"))) {
            button->setIcon(themedIcon(
                QStringLiteral("ic_fluent_add_20_regular"),
                16));
        }
        if (auto* button =
                m_emptyWorkspacePage->findChild<QPushButton*>(
                    QStringLiteral(
                        "EmptyWorkspaceOpenButton"))) {
            button->setIcon(themedIcon(
                QStringLiteral(
                    "ic_fluent_folder_open_20_regular"),
                16));
        }
    }
    m_viewActions->refreshIcons();
    updateViewModeButtons();
    if (m_searchPanel) {
        m_searchPanel->refreshIcons();
    }
    m_conversationPanel->applyTheme();
    m_formatToolBar->refreshIcons();
    m_windowChrome->refreshIcons();
    if (m_notebookPanel) {
        refreshNotebookTree();
    }
    m_documentTabsController->refreshIcons();
    if (m_secondaryTabs) {
        DocumentTabsController::refreshTabBarTheme(
            m_secondaryTabs);
        rebuildSecondaryTabBar(m_secondaryActiveTabId);
    }
    if (m_secondaryTabsOverflowButton) {
        m_secondaryTabsOverflowButton->setIcon(themedIcon(
            QStringLiteral(
                "ic_fluent_chevron_down_20_regular"), 14));
    }
    if (m_secondaryMoreOptionsButton) {
        m_secondaryMoreOptionsButton->setIcon(themedIcon(
            QStringLiteral(
                "ic_fluent_more_vertical_20_regular"), 16));
    }
    m_documentTabsController->refreshOpenDocuments();
}

void MarkdownEditorWindow::updateViewModeButtons()
{
    updateSecondaryViewModeButtons();
    if (!m_viewActions || m_viewModeButtons.isEmpty()) {
        return;
    }
    constexpr int modeCount = 4;
    const QAction* actions[modeCount] = {
        m_viewActions->editModeAction(),
        m_viewActions->previewModeAction(),
        m_viewActions->splitModeAction(),
        m_viewActions->liveModeAction()
    };
    const QColor selectedColor = themeColor(
        QStringLiteral("appAccent"), "#7C5CFC");
    const QColor idleColor = themeColor(
        QStringLiteral("appTextMuted"), "#9AA7B8");
    for (int index = 0;
         index < m_viewModeButtons.size()
         && index < modeCount;
         ++index) {
        QToolButton* button = m_viewModeButtons.at(index);
        const QAction* action = actions[index];
        const LayoutMode visibleMode =
            m_activeView == DocumentView::Secondary
                ? m_secondaryLayoutMode : m_layoutMode;
        const bool selected =
            static_cast<int>(visibleMode) == index;
        button->setEnabled(action->isEnabled());
        button->setChecked(selected);
        button->setIcon(Nebula::Icons::icon(
            button->property("viewModeIcon").toString(),
            button->iconSize().width(),
            selected ? selectedColor : idleColor));
        button->setAccessibleName(action->text());
        button->setAccessibleDescription(
            selected ? tr("当前查看模式") : action->toolTip());
        button->setToolTip(
            selected
                ? tr("%1（当前模式）\n%2")
                      .arg(action->text(), action->toolTip())
                : action->toolTip());
    }
}

void MarkdownEditorWindow::rebuildMoreOptionsMenu(
    DocumentView view)
{
    QMenu* menu = view == DocumentView::Secondary
        ? m_secondaryMoreOptionsMenu
        : m_moreOptionsMenu;
    QMenu* renderModeMenu =
        view == DocumentView::Secondary
        ? m_secondaryRenderModeMenu
        : m_renderModeMenu;
    if (!menu || !renderModeMenu) {
        return;
    }
    menu->clear();
    menu->addAction(m_selectionTranslationAction);
    menu->addSeparator();
    const DocumentTab* currentTab =
        documentTabForView(view);
    const int activeWorkspaceIndex =
        currentTab && m_documentWorkspace
        ? m_documentWorkspace->indexOfId(
              currentTab->id)
        : -1;
    renderModeMenu->setEnabled(
        currentTab
        && !DocumentTypes::isReadOnlyFile(currentTab->type)
        && !DocumentTypes::isStructuredSource(currentTab->type));
    menu->addMenu(renderModeMenu);
    QAction* devTools =
        menu->addAction(tr("WebEngine 开发者工具"));
    devTools->setCheckable(true);
    devTools->setChecked(
        view == DocumentView::Secondary
            ? m_secondaryDevToolsVisible
            : m_primaryDevToolsVisible);
    connect(
        devTools, &QAction::triggered,
        this, [this, view](bool checked) {
            toggleWebEngineDevTools(view, checked);
        });
    const auto appendExtensionCommands = [this, view, menu] {
        if (!m_extensionRuntime) {
            return;
        }
        struct CommandItem {
            QString extensionId;
            QString commandId;
            QString label;
        };
        const DocumentTab* activeTab =
            documentTabForView(view);
        const bool markdownDocument =
            activeTab
            && activeTab->type == DocumentTabType::Markdown;
        const bool pluginDocument =
            activeTab
            && activeTab->type == DocumentTabType::PluginDocument;
        const QString documentText = markdownDocument
            ? activeTab->document->toPlainText().left(2 * 1024 * 1024)
            : QString();
        const auto availabilityMatches =
            [&documentText, markdownDocument](
                const QString& availability) {
                if (availability.isEmpty()) {
                    return true;
                }
                if (!markdownDocument) {
                    return false;
                }
                if (availability
                    == QStringLiteral("markdown-table")) {
                    static const QRegularExpression table(
                        QStringLiteral(
                            "(?m)^\\s*\\|.*\\|\\s*\\r?\\n"
                            "\\s*\\|?\\s*:?-{3,}"));
                    return table.match(documentText).hasMatch();
                }
                if (availability
                    == QStringLiteral("mermaid-block")) {
                    static const QRegularExpression mermaid(
                        QStringLiteral("(?i)```mermaid\\b"));
                    return mermaid.match(documentText).hasMatch();
                }
                if (availability
                    == QStringLiteral("markdown-headings")) {
                    static const QRegularExpression headings(
                        QStringLiteral("(?m)^#{1,6}\\s+\\S"));
                    return headings.match(documentText).hasMatch();
                }
                if (availability
                    == QStringLiteral("markdown-tasks")) {
                    static const QRegularExpression tasks(
                        QStringLiteral(
                            "(?m)^\\s*[-*+]\\s+\\[[ xX>~]\\]\\s+"));
                    return tasks.match(documentText).hasMatch();
                }
                return true;
            };
        QVector<CommandItem> commands;
        for (const Nebula::Extensions::Extension& extension :
             m_extensionRuntime->extensions()) {
            if (!extension.enabled) {
                continue;
            }
            for (const Nebula::Extensions::ExtensionMenu& menu :
                 extension.menus) {
                if (menu.location != QStringLiteral("more-options")) {
                    continue;
                }
                const auto command = std::find_if(
                    extension.commands.cbegin(),
                    extension.commands.cend(),
                    [&menu](
                        const Nebula::Extensions::ExtensionCommand& item) {
                        return item.id == menu.command;
                    });
                if (command != extension.commands.cend()) {
                    const bool contextMatches =
                        command->contexts.contains(
                            QStringLiteral("any"))
                        || (activeTab
                            && command->contexts.contains(
                                DocumentTypes::id(activeTab->type)))
                        || (pluginDocument
                            && activeTab
                            && command->contexts.contains(
                                QStringLiteral("plugin-document:%1")
                                    .arg(activeTab->extensionId)));
                    if (!contextMatches
                        || !availabilityMatches(
                            command->availability)) {
                        continue;
                    }
                    commands.append(
                        {
                            extension.id,
                            command->id,
                            command->label
                        });
                }
            }
        }
        if (commands.isEmpty()) {
            return;
        }
        menu->addSeparator();
        QMenu* extensionMenu =
            menu->addMenu(tr("插件工具"));
        for (const auto& command : commands) {
            QAction* action =
                extensionMenu->addAction(command.label);
            const QString extensionId = command.extensionId;
            const QString commandId = command.commandId;
            connect(action, &QAction::triggered, this,
                    [this, view, extensionId, commandId] {
                        setActiveDocumentView(view);
                        openWebExtension(extensionId, commandId);
                    });
        }
    };
    appendExtensionCommands();
    menu->addSeparator();
    if (!m_documentTabsController
        || !m_documentWorkspace
        || activeWorkspaceIndex < 0) {
        QAction* emptyAction =
            menu->addAction(tr("没有打开的标签页"));
        emptyAction->setEnabled(false);
        return;
    }
    if (view == DocumentView::Secondary) {
        const int secondaryIndex =
            m_secondaryTabIds.indexOf(
                m_secondaryActiveTabId);
        populateSecondaryTabContextMenu(
            *menu, secondaryIndex);
    } else {
        m_documentTabsController->populateTabContextMenu(
            *menu, activeWorkspaceIndex);
    }
}

void MarkdownEditorWindow::updateWindowTitle()
{
    updateToolbarDocumentName();
    const DocumentTab* activeTab = activeDocumentTab();
    if (!activeTab) {
        setWindowTitle(
            tr("Nebula Markdown Editor"));
        setWindowModified(false);
        return;
    }
    const QString title = activeTab->title;
    setWindowTitle(
        tr("%1[*] - Nebula Markdown Editor")
            .arg(title));
    setWindowModified(activeTab->dirty);
}

void MarkdownEditorWindow::updateDocumentStatus()
{
    const DocumentTab* activeTab = activeDocumentTab();
    if (!activeTab) {
        m_documentLabel->setText(
            tr("没有打开的编辑器"));
        return;
    }
    if (activeTab
        && activeTab->type == DocumentTabType::RelationshipGraph
        && m_relationshipGraphPage) {
        const auto& snapshot =
            m_relationshipGraphPage->snapshot();
        m_documentLabel->setText(
            tr("关系图谱 · %1 节点 · %2 关系")
                .arg(snapshot.nodes.size())
                .arg(snapshot.edges.size()));
        return;
    }
    if (activeTab
        && activeTab->type == DocumentTabType::AiExtensions
        && m_skillRuntime) {
        m_documentLabel->setText(
            tr("扩展中心 · %1 Skills · %2 已启用")
                .arg(m_skillRuntime->skills().size())
                .arg(m_skillRuntime->enabledSkills().size()));
        return;
    }
    if (activeTab
        && (activeTab->type == DocumentTabType::WebExtension
            || activeTab->type
                == DocumentTabType::OfficeDocument
            || activeTab->type
                == DocumentTabType::PluginDocument)) {
        QString description;
        if (activeTab->type == DocumentTabType::OfficeDocument) {
            description =
                tr("Office 只读预览 · %1").arg(activeTab->title);
        } else if (
            activeTab->type == DocumentTabType::PluginDocument) {
            description =
                tr("插件文档 · %1").arg(activeTab->title);
        } else {
            description =
                tr("插件 · %1").arg(activeTab->title);
        }
        m_documentLabel->setText(description);
        return;
    }
    if (activeTab
        && DocumentTypes::isReadOnlyFile(activeTab->type)) {
        m_documentLabel->setText(
            tr("%1 · 只读")
                .arg(DocumentTypes::label(activeTab->type)));
        return;
    }
    MarkdownTextEdit* editor =
        activeTextEditor();
    const int characterCount = editor
        ? qMax(0, editor->document()->characterCount() - 1)
        : 0;
    const int byteCount =
        editor ? editor->toPlainText().toUtf8().size() : 0;
    m_documentLabel->setText(
        tr("%1 字符/%2 行 %3")
            .arg(characterCount)
            .arg(editor ? editor->blockCount() : 0)
            .arg(formatDocumentSize(byteCount)));
}

void MarkdownEditorWindow::setRendererStatus(
    const QString& description, const QString& tooltip)
{
    if (!m_moreOptionsButton) {
        return;
    }
    const QString current =
        description.trimmed().isEmpty()
        ? tr("渲染模式") : description;
    const QString detail =
        tooltip.trimmed().isEmpty() ? current : tooltip;
    m_moreOptionsButton->setAccessibleDescription(
        tr("%1。可在“更多操作”菜单中切换渲染模式。").arg(detail));
    if (m_secondaryMoreOptionsButton) {
        m_secondaryMoreOptionsButton->setAccessibleDescription(
            tr("%1。可在“更多操作”菜单中切换渲染模式。")
                .arg(detail));
    }
}

void MarkdownEditorWindow::schedulePreview()
{
    const DocumentTab* activeTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    if (!activeTab) {
        m_renderTimer->stop();
        m_previewStale = true;
        return;
    }
    if (activeTab
        && DocumentTypes::isReadOnlyFile(activeTab->type)) {
        renderPreview();
        return;
    }
    const int characterCount = m_editor->document()->characterCount();
    if (characterCount > kAutomaticPreviewCharacterLimit) {
        showLargeDocumentPreviewHint();
        return;
    }
    if (!isPreviewVisible()) {
        m_renderTimer->stop();
        m_previewStale = true;
        return;
    }

    if (m_outlineDock && m_outlineDock->isVisible()
        && m_outlineTimer) {
        m_outlineTimer->start();
    }
    m_previewStale = true;
    m_scrollSyncTimer->setInterval(
        characterCount > kMediumDocumentCharacters ? 32 : 16);
    m_renderTimer->setInterval(
        characterCount > kMediumDocumentCharacters ? 450 : 120);
    m_renderTimer->start();
}

bool MarkdownEditorWindow::isPreviewVisible() const
{
    const DocumentTab* activeTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    if (activeTab
        && DocumentTypes::isReadOnlyFile(activeTab->type)) {
        return m_previewPane && !m_previewPane->isHidden();
    }
    return m_layoutMode != LayoutMode::Edit
        && m_previewPane
        && !m_previewPane->isHidden();
}

void MarkdownEditorWindow::showLargeDocumentPreviewHint()
{
    m_renderTimer->stop();
    m_previewStale = true;
    setRendererStatus(
        tr("Markdown: 大文件模式 · F5 刷新"),
        tr("文档较大，已暂停自动预览；按 F5 可立即刷新。"));
    if (m_outlineNeedsRefresh && m_outlineTree
        && !m_largeOutlinePlaceholderShown) {
        m_largeOutlinePlaceholderShown = true;
        const QSignalBlocker blocker(m_outlineTree);
        m_outlineTree->clear();
        auto* notice = new QTreeWidgetItem(m_outlineTree);
        notice->setText(0, tr("大文件模式已暂停目录更新"));
        notice->setToolTip(0, tr("按 F5 可刷新预览和标题目录。"));
        notice->setFlags(Qt::NoItemFlags);
    }
    if (m_largePreviewPlaceholderShown) {
        return;
    }
    m_largePreviewPlaceholderShown = true;
    const QString accent = themeColor(
        QStringLiteral("appAccent"), "#84B4FF").name();
    m_previewCoordinator->showNotice(tr(
        "<h3 style=\"color:%1;margin:0 0 10px 0;\">"
        "大文件实时预览已暂停</h3>"
        "<p style=\"margin:0 0 8px 0;\">"
        "为避免编辑卡顿，当前文档不会自动重新渲染。</p>"
        "<p style=\"margin:0;\">按 F5 可立即刷新预览。</p>")
        .arg(accent));
}

void MarkdownEditorWindow::showLoadingDocumentPreviewHint(int percentage)
{
    m_renderTimer->stop();
    m_previewStale = true;
    if (m_previewCoordinator->fastRenderedCount() > 0
        && m_previewCoordinator->isFastMode()) {
        setRendererStatus(
            tr("Markdown: 首屏预览 · 源码加载 %1%")
                .arg(percentage),
            tr("预览首段已显示，编辑器正在后台加载完整源码。"));
    } else {
        setRendererStatus(
            tr("Markdown: 正在加载 %1%").arg(percentage),
            tr("大文件正在分帧载入编辑器，完成后会显示预览。"));
    }
    if (m_outlineNeedsRefresh && m_outlineTree
        && !m_largeOutlinePlaceholderShown) {
        m_largeOutlinePlaceholderShown = true;
        const QSignalBlocker blocker(m_outlineTree);
        m_outlineTree->clear();
        auto* notice = new QTreeWidgetItem(m_outlineTree);
        notice->setText(0, tr("正在加载大文件目录"));
        notice->setFlags(Qt::NoItemFlags);
    }
    if (m_previewCoordinator->fastRenderedCount() > 0
        && m_previewCoordinator->isFastMode()) {
        return;
    }
    const QString accent = themeColor(
        QStringLiteral("appAccent"), "#84B4FF").name();
    m_previewCoordinator->showNotice(tr(
        "<h3 style=\"color:%1;margin:0 0 10px 0;\">"
        "正在加载大文件 · %2%</h3>"
        "<p style=\"margin:0 0 8px 0;\">"
        "文本会在后台分帧载入，窗口仍可继续响应。</p>"
        "<p style=\"margin:0;\">"
        "加载完成后会自动切换到大文件预览模式。</p>")
        .arg(accent, QString::number(percentage)));
}

void MarkdownEditorWindow::toggleTaskAtIndex(int taskIndex)
{
    if (!m_editor || taskIndex < 0) {
        return;
    }
    const QStringList lines =
        m_editor->toPlainText().split(QLatin1Char('\n'));
    const QRegularExpression taskPattern(
        QStringLiteral("^(\\s*(?:[-+*]|\\d+[.)])\\s+\\[)([ xX])(\\])"));
    int sourceOffset = 0;
    int currentTask = 0;
    for (const QString& line : lines) {
        const QRegularExpressionMatch match = taskPattern.match(line);
        if (match.hasMatch()) {
            if (currentTask == taskIndex) {
                const int position =
                    sourceOffset + match.capturedStart(2);
                QTextCursor cursor(m_editor->document());
                cursor.setPosition(position);
                cursor.setPosition(position + 1, QTextCursor::KeepAnchor);
                cursor.insertText(
                    match.captured(2) == QStringLiteral(" ")
                        ? QStringLiteral("x") : QStringLiteral(" "));
                showStatusMessage(
                    match.captured(2) == QStringLiteral(" ")
                        ? tr("任务已标记为完成")
                        : tr("任务已标记为未完成"),
                    1600);
                return;
            }
            ++currentTask;
        }
        sourceOffset += line.size() + 1;
    }
}

bool MarkdownEditorWindow::maybeSave()
{
    if (!m_documentWorkspace->currentDirty()) {
        return true;
    }

    const QMessageBox::StandardButton choice = QMessageBox::warning(
        this,
        tr("文档尚未保存"),
        tr("要保存对“%1”的修改吗？")
            .arg(m_documentWorkspace->currentIndex() >= 0
                     ? m_documentWorkspace->at(m_documentWorkspace->currentIndex())->title
                     : fileDisplayName(m_documentWorkspace->currentFilePath())),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);
    if (choice == QMessageBox::Save) {
        return saveDocument();
    }
    return choice == QMessageBox::Discard;
}
