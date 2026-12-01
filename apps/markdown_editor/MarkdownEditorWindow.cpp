#include "MarkdownEditorWindow.h"

#include "MarkdownHighlighter.h"
#include "StructuredDataHighlighter.h"
#include "HtmlHighlighter.h"
#include "MarkdownTextEdit.h"
#include "HeadingTreeWidget.h"
#include "ThemeBackgroundWidget.h"
#include "ai/ConversationController.h"
#include "ai/ConversationPanel.h"
#include "ai/AiExtensionsPage.h"
#include "ai/DocumentSkillPanel.h"
#include "ai/McpToolBridge.h"
#include "ai/SharedAiConfig.h"
#include "editor/MarkdownEditorCommands.h"
#include "editor/WebEngineMarkdownEditor.h"
#include "document/DocumentTabsController.h"
#include "document/DocumentTypes.h"
#include "document/StructuredSourceFormatter.h"
#include "export/MarkdownExportService.h"
#include "notebooks/NotebookPanel.h"
#include "notebooks/NotebookWorkflow.h"
#include "notebooks/NewNoteDialog.h"
#include "preview/MarkdownPreviewWidgets.h"
#include "preview/OutlineParser.h"
#include "preview/PreviewCoordinator.h"
#include "preview/PreviewDocumentBuilder.h"
#include "preview/RelationshipGraphWebView.h"
#include "preview/WebPreviewController.h"
#include "ui/EditorViewActions.h"
#include "ui/WindowChrome.h"
#include "ui/WindowChromeController.h"
#include "ui/FormattingToolBar.h"

#include <nebula/icons/IconCatalog.h>
#include <nebula/mcp/McpRuntime.h>
#include <nebula/markdown/MarkdownRuntime.h>
#include <nebula/relationship_graph/RelationshipGraph.h>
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
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>
#include <QQmlContext>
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
constexpr int kMediumDocumentCharacters = 250000;
constexpr int kAutomaticPreviewCharacterLimit = 1500000;
constexpr int kFastPreviewCharacterLimit = 128000;
constexpr int kChunkedLoadCharacterLimit = 500000;
constexpr int kSyntaxHighlightCharacterLimit = 250000;
constexpr int kInitialLoadChunkCharacters = 65536;
constexpr int kLoadChunkCharacters = 131072;
constexpr int kLoadFrameBudgetMs = 10;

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

QColor themeColor(const QString& token, const char* fallback)
{
    return DesignThemeManager::instance()->color(
        token, QColor(QString::fromLatin1(fallback)));
}

QColor themeColor(const QString& token, const QColor& fallback)
{
    return DesignThemeManager::instance()->color(token, fallback);
}

QString rgbaColor(QColor color, int alpha)
{
    color.setAlpha(qBound(0, alpha, 255));
    return QStringLiteral("rgba(%1,%2,%3,%4)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(color.alpha());
}

QString themeBackgroundImageUrl(const QString& path)
{
    if (path.isEmpty()) {
        return QString();
    }
    if (path.startsWith(QStringLiteral(":/"))) {
        return QUrl(QStringLiteral("qrc") + path).toString(
            QUrl::FullyEncoded);
    }
    if (path.startsWith(QStringLiteral("qrc:/"))) {
        return QUrl(path).toString(QUrl::FullyEncoded);
    }
    return QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded);
}

bool isDarkTheme()
{
    return themeColor(
        QStringLiteral("appBackground"),
        "#0F1217").lightnessF() < 0.5;
}

int pointTokenToPixels(const QString& value, int fallbackPixels)
{
    QString copy = value;
    copy.remove(QStringLiteral("pt"), Qt::CaseInsensitive);
    bool ok = false;
    const qreal points = copy.trimmed().toDouble(&ok);
    return ok && points > 0
        ? qMax(1, qRound(points * 4.0 / 3.0))
        : fallbackPixels;
}

PreviewStyle currentPreviewStyle(bool darkTheme)
{
    DesignThemeManager* theme = DesignThemeManager::instance();
    PreviewStyle style;
    style.surface = themeColor(
        QStringLiteral("appSurface"), "#181D24");
    style.backgroundBase = themeColor(
        QStringLiteral("appBackground"), "#0F1217");
    style.background = theme->hasBackgroundImage()
        ? themeColor(QStringLiteral("appInput"), "#111820")
        : style.surface;
    const QString backgroundPath = theme->backgroundImagePath();
    static QString cachedBackgroundPath;
    static QImage cachedBackgroundImage;
    if (cachedBackgroundPath != backgroundPath) {
        cachedBackgroundPath = backgroundPath;
        cachedBackgroundImage =
            QPixmap(backgroundPath).toImage();
    }
    style.backgroundImage = cachedBackgroundImage;
    style.backgroundImageSource = backgroundPath.isEmpty()
        ? QString()
        : QStringLiteral(
              "image://nebulaPreviewBackground/%1")
              .arg(qHash(backgroundPath));
    if (theme->hasBackgroundImage()) {
        style.backgroundImageOpacity =
            theme->backgroundImageOpacity() / 100.0;
        style.background.setAlpha(qBound(
            72, qRound(theme->panelOpacity() * 2.55), 235));
    }
    style.text = themeColor(
        QStringLiteral("appText"), "#E8EDF5");
    style.muted = themeColor(
        QStringLiteral("appTextMuted"), "#9AA7B8");
    style.accent = themeColor(
        QStringLiteral("appAccent"), "#84B4FF");
    style.selection = themeColor(
        QStringLiteral("appSelection"), "#29445F");
    style.codeSurface = themeColor(
        QStringLiteral("appCodeSurface"), "#111827");
    style.codeText = themeColor(
        QStringLiteral("appCodeText"), "#F9A8D4");
    style.border = themeColor(
        QStringLiteral("appBorder"), "#344052");
    style.success = themeColor(
        QStringLiteral("appSuccess"), "#76D7B3");
    style.error = themeColor(
        QStringLiteral("appError"), "#FFAAA8");
    style.sansFamily =
        theme->stringValue(
            QStringLiteral("typography.familySans"),
            QStringLiteral("Microsoft YaHei UI"));
    style.monoFamily =
        theme->stringValue(
            QStringLiteral("typography.familyMono"),
            QStringLiteral("Consolas"));
    style.bodySize =
        theme->stringValue(
            QStringLiteral("typography.sizeBody"),
            QStringLiteral("10pt"));
    style.bodyPixelSize =
        pointTokenToPixels(style.bodySize, 14);
    style.codePixelSize = pointTokenToPixels(
        theme->stringValue(
            QStringLiteral("typography.sizeCode"),
            QStringLiteral("10pt")),
        13);
    style.darkTheme = darkTheme;
    return style;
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
    QIcon result;
    for (int size : {16, 20, 24, 32, 40, 48, 64, 128, 256}) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);

        const qreal inset = qMax<qreal>(1.0, size * 0.055);
        const QRectF tile = QRectF(
            inset, inset, size - inset * 2, size - inset * 2);
        QLinearGradient gradient(tile.topLeft(), tile.bottomRight());
        gradient.setColorAt(0.0, QColor(QStringLiteral("#4197F8")));
        gradient.setColorAt(1.0, QColor(QStringLiteral("#1558B0")));
        painter.setPen(QPen(QColor(255, 255, 255, 48), qMax(1.0, size / 64.0)));
        painter.setBrush(gradient);
        painter.drawRoundedRect(
            tile.adjusted(0.5, 0.5, -0.5, -0.5),
            size * 0.23, size * 0.23);

        const QPixmap glyph = Nebula::Icons::pixmap(
            QStringLiteral("ic_fluent_document_text_48_regular"),
            size >= 64 ? 64 : size,
            Qt::white);
        if (!glyph.isNull()) {
            const qreal glyphInset = size * 0.26;
            painter.drawPixmap(
                QRectF(glyphInset, glyphInset,
                       size - glyphInset * 2, size - glyphInset * 2),
                glyph,
                QRectF(glyph.rect()));
        }
        result.addPixmap(pixmap);
    }
    return result;
}

constexpr int kHeadingLineRole = Qt::UserRole;
constexpr int kHeadingIndexRole = Qt::UserRole + 1;
constexpr int kHeadingLevelRole = Qt::UserRole + 2;

bool isSupportedDocumentFile(const QFileInfo& fileInfo)
{
    return DocumentTypes::isSupportedPath(
        fileInfo.absoluteFilePath());
}

QStringList markdownFilesFromMimeData(const QMimeData* mimeData)
{
    QStringList filePaths;
    if (!mimeData || !mimeData->hasUrls()) {
        return filePaths;
    }

    for (const QUrl& url : mimeData->urls()) {
        if (!url.isLocalFile()) {
            continue;
        }
        const QFileInfo fileInfo(url.toLocalFile());
        if (isSupportedDocumentFile(fileInfo)) {
            filePaths.append(fileInfo.absoluteFilePath());
        }
    }
    return filePaths;
}

}

MarkdownEditorWindow::MarkdownEditorWindow(QWidget* parent)
    : QMainWindow(parent)
    , m_runtime(new MarkdownRuntime(QCoreApplication::applicationDirPath(), this))
    , m_renderTimer(new QTimer(this))
    , m_outlineTimer(new QTimer(this))
    , m_scrollSyncTimer(new QTimer(this))
    , m_aiTranscriptTimer(new QTimer(this))
{
    m_aiConfig = SharedAiConfig::load();
    m_exportService =
        new MarkdownExportService(m_runtime, this, this);
    connect(m_exportService, &MarkdownExportService::completed,
            this, [this](const QString& path) {
                statusBar()->showMessage(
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
    m_skillRuntime->refresh();
    const QString mcpConfigurationFile =
        QStandardPaths::writableLocation(
            QStandardPaths::AppDataLocation)
        + QStringLiteral("/extensions/mcp.json");
    m_mcpRuntime =
        new Nebula::Mcp::Runtime(mcpConfigurationFile, this);
    m_mcpRuntime->load();
    m_mcpToolBridge = new McpToolBridge(
        m_mcpRuntime, this, m_skillRuntime);
    setObjectName(QStringLiteral("MarkdownEditorWindow"));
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
                statusBar()->showMessage(
                    tr("已切换主题：%1")
                        .arg(DesignThemeManager::instance()->currentThemeName()),
                    2500);
            });

    createWorkspace();
    m_editorCommands =
        new MarkdownEditorCommands(m_editor, this, this);
    connect(m_editorCommands, &MarkdownEditorCommands::imageInserted,
            this, [this](const QString& alt) {
                renderPreview();
                statusBar()->showMessage(
                    tr("已插入图片：%1").arg(alt), 2500);
            });
    m_formatToolBar = new FormattingToolBar(
        m_editorCommands,
        [this] { return m_documentWorkspace->currentFilePath(); },
        m_editorPane);
    connect(
        m_formatToolBar, &FormattingToolBar::aiDocumentRequested,
        this, &MarkdownEditorWindow::applySkillToCurrentDocument);
    m_viewActions = new EditorViewActions(this);
    connect(m_viewActions, &EditorViewActions::layoutModeRequested,
            this, [this](int mode) {
                applyLayoutMode(static_cast<LayoutMode>(mode));
            });
    connect(m_viewActions, &EditorViewActions::renderBackendRequested,
            this, [this](int backend) {
                applyRenderBackend(
                    static_cast<MarkdownRenderer::Backend>(backend));
            });
    connect(m_viewActions, &EditorViewActions::navigationBarToggled,
            this, [this] {
                if (m_navigationActivityBar) {
                    m_navigationActivityBar->setVisible(
                        !m_navigationActivityBar->isVisible());
                    QTimer::singleShot(
                        0, this,
                        &MarkdownEditorWindow::updateDocumentTabAlignment);
                }
            });
    connect(m_viewActions, &EditorViewActions::outlineToggled,
            this, &MarkdownEditorWindow::setLeftNavigationVisible);
    connect(m_viewActions, &EditorViewActions::openDocumentsToggled,
            this, [this](bool visible) {
                if (m_documentTabsController) {
                    m_documentTabsController->setOpenDocumentsVisible(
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
            this, [this] { ensureSettingsTab(true); });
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
            if (visible) {
                m_outlineDock->show();
                m_outlineDock->raise();
                updateHeadingOutline();
            } else {
                m_outlineDock->hide();
            }
        });
    createActions();
    createMenus();
    createToolBars();
    createOutlineDock();
    createStatusBar();
    setupDocumentTabs();
    createDocumentSkillDock();
    loadAiConversations();
    loadNotebooks();

    m_renderTimer->setSingleShot(true);
    m_renderTimer->setInterval(120);
    connect(m_renderTimer, &QTimer::timeout,
            this, &MarkdownEditorWindow::renderPreview);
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
                statusBar()->showMessage(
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
                statusBar()->showMessage(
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
        if (needsPreviewRefresh) {
            schedulePreview();
        }
    });
    connect(m_editor, &QPlainTextEdit::cursorPositionChanged,
            this, &MarkdownEditorWindow::updateCursorStatus);

    applyTheme();
    refreshThemeChoices();
    updateWindowTitle();
    updateDocumentStatus();
    updateCursorStatus();
    renderPreview();
    initializeInitialWorkspace(restoreSession());

}

MarkdownEditorWindow::~MarkdownEditorWindow()
{
    if (m_editor) {
        QTextDocument* blank = new QTextDocument(m_editor);
        blank->setDocumentLayout(new QPlainTextDocumentLayout(blank));
        m_editor->setDocument(blank);
    }
}

bool MarkdownEditorWindow::openMarkdownFile(const QString& filePath)
{
    if (filePath.isEmpty()) {
        return false;
    }

    const QString absolutePath =
        QFileInfo(filePath).canonicalFilePath().isEmpty()
            ? QFileInfo(filePath).absoluteFilePath()
            : QFileInfo(filePath).canonicalFilePath();
    for (int index = 0; index < m_documentWorkspace->count(); ++index) {
        if (!m_documentWorkspace->at(index)->filePath.isEmpty()
            && QFileInfo(m_documentWorkspace->at(index)->filePath).canonicalFilePath()
                == absolutePath) {
            m_documentTabsController->selectTab(index);
            return true;
        }
    }

    const DocumentTabType openedType =
        DocumentTypes::fromPath(absolutePath);
    const bool binaryPreview =
        DocumentTypes::isReadOnlyFile(openedType);
    QFile file(filePath);
    const QIODevice::OpenMode openMode =
        binaryPreview
        ? QIODevice::ReadOnly
        : QIODevice::ReadOnly | QIODevice::Text;
    if (!file.open(openMode)) {
        QMessageBox::warning(
            this,
            tr("无法打开文件"),
            tr("文件无法读取：\n%1\n\n%2")
                .arg(QFileInfo(filePath).absoluteFilePath(), file.errorString()));
        return false;
    }

    if (binaryPreview) {
        file.close();
        addDocumentTab(
            QString(), absolutePath, QFileInfo(filePath).fileName(),
            true, openedType);
        statusBar()->showMessage(
            openedType == DocumentTabType::Pdf
                ? tr("已在 WebEngine 中打开 PDF：%1")
                      .arg(QFileInfo(filePath).fileName())
                : (openedType == DocumentTabType::Video
                   ? tr("已打开视频：%1")
                         .arg(QFileInfo(filePath).fileName())
                   : tr("已打开图片：%1")
                         .arg(QFileInfo(filePath).fileName())),
            3000);
        return true;
    }

    QTextStream stream(&file);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    stream.setCodec("UTF-8");
#else
    stream.setEncoding(QStringConverter::Utf8);
#endif
    const QString content = stream.readAll();
    if (content.size() > kChunkedLoadCharacterLimit) {
        const QString title = QFileInfo(filePath).fileName();
        const int index = addDocumentTab(
            content.left(kInitialLoadChunkCharacters),
            absolutePath,
            title,
            true,
            openedType,
            QString(),
            true);
        DocumentTab* tab = m_documentWorkspace->at(index);
        const quint64 loadSerial = m_documentWorkspace->beginLargeLoad(
            index, content, kInitialLoadChunkCharacters);
        if (openedType == DocumentTabType::Markdown
            && m_previewCoordinator->backend()
                == MarkdownRenderer::Backend::WebEngine) {
            m_previewCoordinator->startFastPreviewFromSource(
                Nebula::RelationshipGraph::WikiLink::
                    renderAsMarkdownLinks(content),
                content.size() <= kAutomaticPreviewCharacterLimit,
                renderOptions());
        }
        showLoadingDocumentPreviewHint(
            tab->loadOffset * 100 / qMax(1, content.size()));
        statusBar()->showMessage(
            tr("正在加载 %1：%2%")
                .arg(title)
                .arg(tab->loadOffset * 100 / qMax(1, content.size())),
            0);
        QTimer::singleShot(0, this, [this, loadSerial] {
            continueLargeDocumentLoad(loadSerial);
        });
        return true;
    }

    addDocumentTab(
        content, absolutePath, QFileInfo(filePath).fileName(),
        true, openedType);
    statusBar()->showMessage(
        tr("已打开 %1").arg(QFileInfo(filePath).fileName()), 3000);
    return true;
}

void MarkdownEditorWindow::continueLargeDocumentLoad(quint64 loadSerial)
{
    DocumentTab* tab =
        m_documentWorkspace->findByLoadSerial(loadSerial);
    const int tabIndex = m_documentWorkspace->indexOf(tab);
    if (!tab || !tab->loading) {
        return;
    }

    QElapsedTimer frameBudget;
    frameBudget.start();
    m_switchingDocument = true;
    while (tab->loadOffset < tab->loadContent.size()
           && frameBudget.elapsed() < kLoadFrameBudgetMs) {
        const int end = qMin(
            tab->loadContent.size(),
            tab->loadOffset + kLoadChunkCharacters);
        QTextCursor cursor(tab->document);
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(
            tab->loadContent.mid(tab->loadOffset, end - tab->loadOffset));
        tab->loadOffset = end;
    }
    m_switchingDocument = false;

    const int percentage =
        tab->loadOffset * 100 / qMax(1, tab->loadContent.size());
    if (tabIndex == m_documentWorkspace->currentIndex()) {
        updateDocumentStatus();
        showLoadingDocumentPreviewHint(percentage);
        statusBar()->showMessage(
            tr("正在加载 %1：%2%")
                .arg(tab->title)
                .arg(percentage),
            0);
    }

    if (tab->loadOffset < tab->loadContent.size()) {
        QTimer::singleShot(0, this, [this, loadSerial] {
            continueLargeDocumentLoad(loadSerial);
        });
        return;
    }

    m_documentWorkspace->finishLargeLoad(tabIndex);
    m_documentTabsController->updateTab(tabIndex);

    if (tabIndex == m_documentWorkspace->currentIndex()) {
        m_documentWorkspace->setCurrentSavedContent(QString());
        m_documentWorkspace->setCurrentDirty(false);
        m_editor->setReadOnly(false);
        updateDocumentStatus();
        m_outlineNeedsRefresh = true;
        m_previewStale = true;
        if (isPreviewVisible()) {
            if (tab->type == DocumentTabType::Markdown
                && m_previewCoordinator->backend()
                    == MarkdownRenderer::Backend::WebEngine
                && m_previewCoordinator->fastRenderedCount() > 0) {
                m_previewStale = false;
                if (m_outlineDock && m_outlineDock->isVisible()) {
                    m_outlineTimer->start(600);
                }
            } else if (tab->document->characterCount()
                       > kAutomaticPreviewCharacterLimit) {
                showLargeDocumentPreviewHint();
            } else {
                renderPreview();
            }
        }
        statusBar()->showMessage(
            tr("已打开 %1").arg(tab->title), 3000);
    }
}

void MarkdownEditorWindow::openPreviewLink(const QUrl& url)
{
    QString wikiTarget;
    QString wikiFragment;
    if (Nebula::RelationshipGraph::WikiLink::decodeUrl(
            url, &wikiTarget, &wikiFragment)) {
        openWikiLink(wikiTarget, wikiFragment);
        return;
    }
    const QString scheme = url.scheme().toLower();
    if (scheme == QStringLiteral("http")
        || scheme == QStringLiteral("https")) {
        QDesktopServices::openUrl(url);
    } else if (scheme.isEmpty()
               && url.toString().startsWith(QLatin1Char('#'))
               && isPreviewVisible()) {
        m_previewCoordinator->openInternalAnchor(url.fragment());
    } else {
        openDocumentLink(url.toString(QUrl::FullyEncoded));
    }
}

void MarkdownEditorWindow::openDocumentLink(
    const QString& target)
{
    QString fragment;
    const QString path =
        Nebula::RelationshipGraph::MarkdownLink::resolveLocalPath(
            m_documentWorkspace->currentFilePath(),
            target, &fragment);
    if (path.isEmpty()) {
        if (target.trimmed().startsWith(QLatin1Char('#'))) {
            revealWikiLinkHeading(
                QUrl(target).fragment());
        } else {
            statusBar()->showMessage(
                tr("单链目标不存在：%1").arg(target), 3000);
        }
        return;
    }
    if (!openMarkdownFile(path)) {
        statusBar()->showMessage(
            tr("无法打开单链文档：%1").arg(path), 3000);
        return;
    }
    if (!fragment.trimmed().isEmpty()) {
        QTimer::singleShot(0, this, [this, fragment] {
            revealWikiLinkHeading(fragment);
        });
    }
}

void MarkdownEditorWindow::openWikiLink(
    const QString& target,
    const QString& fragment)
{
    const QString sourcePath =
        m_documentWorkspace->currentFilePath();
    QString path =
        Nebula::RelationshipGraph::WikiLink::resolve(
            sourcePath, target, notebookRootPaths());
    if (path.isEmpty()) {
        const QString cleanTarget =
            target.section(QLatin1Char('#'), 0, 0).trimmed();
        const auto choice = QMessageBox::question(
            this,
            tr("双链目标不存在"),
            tr("知识库中找不到“%1”。\n\n要新建这篇笔记吗？")
                .arg(cleanTarget),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::Yes);
        if (choice != QMessageBox::Yes) {
            return;
        }

        const QFileInfo targetInfo(cleanTarget);
        if (cleanTarget.isEmpty() || targetInfo.isAbsolute()) {
            statusBar()->showMessage(
                tr("无法创建双链目标：%1").arg(cleanTarget), 3000);
            return;
        }

        QString root = notebookRootForPath(sourcePath);
        if (root.isEmpty()) {
            root = notebookRootPaths().value(0);
        }
        if (root.isEmpty()) {
            statusBar()->showMessage(
                tr("请先添加知识库，再创建双链笔记。"), 3000);
            return;
        }

        const QString relativeTarget =
            QDir::fromNativeSeparators(cleanTarget);
        const QString sourceDirectory =
            sourcePath.isEmpty()
                ? root : QFileInfo(sourcePath).absolutePath();
        const QString baseDirectory =
            relativeTarget.contains(QLatin1Char('/'))
                ? root : sourceDirectory;
        QString newPath = QDir::cleanPath(
            QDir(baseDirectory).filePath(relativeTarget));
        const QString cleanRoot = QDir::cleanPath(root);
        if (QFileInfo(newPath).suffix().isEmpty()) {
            newPath += QStringLiteral(".md");
        }
#ifdef Q_OS_WIN
        constexpr Qt::CaseSensitivity pathSensitivity =
            Qt::CaseInsensitive;
#else
        constexpr Qt::CaseSensitivity pathSensitivity =
            Qt::CaseSensitive;
#endif
        if (newPath != cleanRoot
            && !newPath.startsWith(
                cleanRoot + QLatin1Char('/'),
                pathSensitivity)) {
            statusBar()->showMessage(
                tr("双链目标超出了知识库目录范围。"), 3000);
            return;
        }
        if (!QDir().mkpath(QFileInfo(newPath).absolutePath())) {
            statusBar()->showMessage(
                tr("无法创建双链目标目录。"), 3000);
            return;
        }

        QSaveFile file(newPath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            statusBar()->showMessage(
                tr("无法创建双链目标：%1").arg(file.errorString()),
                3000);
            return;
        }
        const QString title = QFileInfo(newPath).completeBaseName();
        file.write(tr("# %1\n\n").arg(title).toUtf8());
        if (!file.commit()) {
            statusBar()->showMessage(
                tr("无法保存双链目标：%1").arg(file.errorString()),
                3000);
            return;
        }
        path = newPath;
        refreshNotebookTree();
    }

    if (!openMarkdownFile(path)) {
        statusBar()->showMessage(
            tr("无法打开双链笔记：%1").arg(path), 3000);
        return;
    }
    if (!fragment.trimmed().isEmpty()) {
        QTimer::singleShot(0, this, [this, fragment] {
            revealWikiLinkHeading(fragment);
        });
    }
}

void MarkdownEditorWindow::revealWikiLinkHeading(
    const QString& fragment)
{
    updateHeadingOutline();
    const QString wanted = fragment.trimmed();
    auto normalized = [](QString value) {
        value = value.trimmed().toLower();
        value.remove(
            QRegularExpression(QStringLiteral(
                "[\\s\\-_`*#]+")));
        return value;
    };
    const QString wantedKey = normalized(wanted);
    const MarkdownOutline::Entry* match = nullptr;
    for (const MarkdownOutline::Entry& entry : m_outlineEntries) {
        if (entry.text.trimmed().compare(
                wanted, Qt::CaseInsensitive) == 0) {
            match = &entry;
            break;
        }
        if (!wantedKey.isEmpty()
            && normalized(entry.text) == wantedKey) {
            match = &entry;
            break;
        }
    }
    if (!match) {
        statusBar()->showMessage(
            tr("未找到双链标题：%1").arg(fragment), 2500);
        return;
    }

    const QTextBlock block =
        m_editor->document()->findBlockByNumber(match->line);
    if (block.isValid()) {
        QTextCursor cursor(block);
        cursor.movePosition(QTextCursor::StartOfBlock);
        m_editor->setTextCursor(cursor);
        m_editor->centerCursor();
    }
    jumpPreviewToHeading(match->index, match->text);
}

QString MarkdownEditorWindow::notebookRootForPath(
    const QString& path) const
{
    if (path.isEmpty()) {
        return QString();
    }
    const QString canonical =
        QFileInfo(path).canonicalFilePath().isEmpty()
            ? QDir::cleanPath(QFileInfo(path).absoluteFilePath())
            : QDir::cleanPath(QFileInfo(path).canonicalFilePath());
#ifdef Q_OS_WIN
    constexpr Qt::CaseSensitivity pathSensitivity =
        Qt::CaseInsensitive;
#else
    constexpr Qt::CaseSensitivity pathSensitivity =
        Qt::CaseSensitive;
#endif
    for (const NotebookInfo& notebook :
         m_notebookRepository.notebooks()) {
        const QString root = QDir::cleanPath(notebook.rootPath);
        if (canonical.compare(root, pathSensitivity) == 0
            || canonical.startsWith(
                root + QLatin1Char('/'),
                pathSensitivity)) {
            return notebook.rootPath;
        }
    }
    return QString();
}

void MarkdownEditorWindow::copyPreviewText(const QString& text)
{
    QApplication::clipboard()->setText(text);
}

void MarkdownEditorWindow::togglePreviewTask(int taskIndex)
{
    toggleTaskAtIndex(taskIndex);
}

void MarkdownEditorWindow::closeEvent(QCloseEvent* event)
{
    if (m_layoutMode == LayoutMode::Live && m_liveEditor) {
        m_liveEditor->flush();
        QCoreApplication::processEvents();
    }
    if (maybeSaveAll()) {
        m_conversationController->cancel();
        saveAiConversations();
        saveSession();
        event->accept();
    } else {
        event->ignore();
    }
}

void MarkdownEditorWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) {
        m_windowChrome->handleChangeEvent();
    }
}

void MarkdownEditorWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    m_windowChrome->handleResizeEvent();
    QTimer::singleShot(
        0, this,
        &MarkdownEditorWindow::updateDocumentTabAlignment);
}

void MarkdownEditorWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
    m_windowChrome->handleShowEvent();
    QTimer::singleShot(
        0, this,
        &MarkdownEditorWindow::updateDocumentTabAlignment);
}

#ifdef Q_OS_WIN
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
bool MarkdownEditorWindow::nativeEvent(
    const QByteArray& eventType, void* message, qintptr* result)
#else
bool MarkdownEditorWindow::nativeEvent(
    const QByteArray& eventType, void* message, long* result)
#endif
{
    return m_windowChrome->handleNativeEvent(
               eventType, message, result)
        || QMainWindow::nativeEvent(eventType, message, result);
}
#endif

bool MarkdownEditorWindow::eventFilter(QObject* watched, QEvent* event)
{
    const QEvent::Type eventType = event->type();
    if (m_editor
        && (watched == m_editor || watched == m_editor->viewport())
        && eventType == QEvent::MouseButtonPress) {
        const auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::LeftButton
            && mouseEvent->modifiers().testFlag(Qt::ControlModifier)) {
            const QTextCursor cursor =
                m_editor->cursorForPosition(mouseEvent->pos());
            const QTextBlock block = cursor.block();
            const QVector<Nebula::RelationshipGraph::WikiLink::Reference>
                references = Nebula::RelationshipGraph::WikiLink::parse(
                    block.text());
            const int column = cursor.positionInBlock();
            for (const auto& reference : references) {
                if (column >= reference.start
                    && column <= reference.start + reference.length) {
                    openWikiLink(
                        reference.target, reference.fragment);
                    return true;
                }
            }
            const QVector<
                Nebula::RelationshipGraph::MarkdownLink::Reference>
                documentLinks =
                    Nebula::RelationshipGraph::MarkdownLink::parse(
                        block.text());
            for (const auto& reference : documentLinks) {
                if (column >= reference.start
                    && column <= reference.start + reference.length) {
                    openDocumentLink(reference.target);
                    return true;
                }
            }
        }
    }
    if (eventType == QEvent::Resize
        && (watched == m_notebookDock || watched == m_aiDock)) {
        QTimer::singleShot(
            0, this,
            &MarkdownEditorWindow::updateDocumentTabAlignment);
    }
    if (eventType == QEvent::MouseMove
        || eventType == QEvent::MouseButtonPress
        || eventType == QEvent::Enter) {
        constexpr int kDockSeparatorHitWidth = 6;
        bool hovered = false;
        QRect highlightGeometry;
        const QPoint cursor =
            mapFromGlobal(QCursor::pos());
        for (QDockWidget* dock :
             findChildren<QDockWidget*>()) {
            if (!dock->isVisible() || dock->isFloating()) {
                continue;
            }
            const QRect geometry = dock->geometry();
            switch (dockWidgetArea(dock)) {
            case Qt::LeftDockWidgetArea:
                hovered =
                    qAbs(cursor.x() - geometry.right())
                        <= kDockSeparatorHitWidth
                    && cursor.y() >= geometry.top()
                    && cursor.y() <= geometry.bottom();
                highlightGeometry = QRect(
                    geometry.right(),
                    geometry.top(),
                    2, geometry.height());
                break;
            case Qt::RightDockWidgetArea:
                hovered =
                    qAbs(cursor.x() - geometry.left())
                        <= kDockSeparatorHitWidth
                    && cursor.y() >= geometry.top()
                    && cursor.y() <= geometry.bottom();
                highlightGeometry = QRect(
                    geometry.left() - 1,
                    geometry.top(),
                    2, geometry.height());
                break;
            case Qt::TopDockWidgetArea:
                hovered =
                    qAbs(cursor.y() - geometry.bottom())
                        <= kDockSeparatorHitWidth
                    && cursor.x() >= geometry.left()
                    && cursor.x() <= geometry.right();
                highlightGeometry = QRect(
                    geometry.left(),
                    geometry.bottom(),
                    geometry.width(), 2);
                break;
            case Qt::BottomDockWidgetArea:
                hovered =
                    qAbs(cursor.y() - geometry.top())
                        <= kDockSeparatorHitWidth
                    && cursor.x() >= geometry.left()
                    && cursor.x() <= geometry.right();
                highlightGeometry = QRect(
                    geometry.left(),
                    geometry.top() - 1,
                    geometry.width(), 2);
                break;
            default:
                break;
            }
            if (hovered) {
                break;
            }
        }
        if (m_dockSeparatorHighlight) {
            m_dockSeparatorHighlight->setVisible(hovered);
            if (hovered) {
                m_dockSeparatorHighlight->setGeometry(
                    highlightGeometry);
                m_dockSeparatorHighlight->raise();
            }
        }
        if (property("dockSeparatorHovered").toBool()
            != hovered) {
            setProperty("dockSeparatorHovered", hovered);
            style()->unpolish(this);
            style()->polish(this);
            update();
        }
    }
    if (eventType == QEvent::Enter
        || eventType == QEvent::Leave) {
        if (auto* handle =
                qobject_cast<QSplitterHandle*>(watched)) {
            const bool hovered = eventType == QEvent::Enter;
            handle->setProperty(
                "nebulaSplitterHover", hovered);
            handle->style()->unpolish(handle);
            handle->style()->polish(handle);
            handle->update();
        }
    }
    if (eventType == QEvent::KeyPress) {
        const auto* keyEvent = static_cast<QKeyEvent*>(event);
        const DocumentTab* activeTab =
            m_documentWorkspace->at(
                m_documentWorkspace->currentIndex());
        if (activeTab
            && (activeTab->type == DocumentTabType::Html
                || activeTab->type == DocumentTabType::Pdf)
            && keyEvent->modifiers().testFlag(Qt::AltModifier)) {
            if (keyEvent->key() == Qt::Key_Left
                && m_previewCoordinator->canGoBack()) {
                m_previewCoordinator->goBack();
                return true;
            }
            if (keyEvent->key() == Qt::Key_Right
                && m_previewCoordinator->canGoForward()) {
                m_previewCoordinator->goForward();
                return true;
            }
        }
    }
    if (eventType == QEvent::DragEnter
        || eventType == QEvent::DragMove
        || eventType == QEvent::Drop) {
        QWidget* target = qobject_cast<QWidget*>(watched);
        if (target && (target == this || isAncestorOf(target))) {
            auto* dropEvent = static_cast<QDropEvent*>(event);
            if (!markdownFilesFromMimeData(dropEvent->mimeData()).isEmpty()) {
                dropEvent->acceptProposedAction();
                if (eventType == QEvent::Drop) {
                    openDroppedMarkdownFiles(dropEvent->mimeData());
                } else if (eventType == QEvent::DragEnter) {
                    statusBar()->showMessage(
                        tr("松开以在新的标签页中打开文档"), 2000);
                }
                return true;
            }
        }
    }

    if (watched == m_themeMenuButton
        && (event->type() == QEvent::MouseButtonPress
            || event->type() == QEvent::KeyPress)) {
        m_themeSnapshot = grab();
    }
    return QMainWindow::eventFilter(watched, event);
}

void MarkdownEditorWindow::dragEnterEvent(QDragEnterEvent* event)
{
    if (!markdownFilesFromMimeData(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
        statusBar()->showMessage(
            tr("松开以在新的标签页中打开文档"), 2000);
        return;
    }
    QMainWindow::dragEnterEvent(event);
}

void MarkdownEditorWindow::dragMoveEvent(QDragMoveEvent* event)
{
    if (!markdownFilesFromMimeData(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
        return;
    }
    QMainWindow::dragMoveEvent(event);
}

void MarkdownEditorWindow::dropEvent(QDropEvent* event)
{
    if (!markdownFilesFromMimeData(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
        openDroppedMarkdownFiles(event->mimeData());
        return;
    }
    QMainWindow::dropEvent(event);
}

void MarkdownEditorWindow::createActions()
{
    m_newAction = new QAction(style()->standardIcon(QStyle::SP_FileIcon),
                              tr("新建"), this);
    m_newAction->setObjectName(QStringLiteral("NewDocumentAction"));
    m_newAction->setShortcut(QKeySequence::New);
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

    m_closeTabAction = new QAction(tr("关闭标签页"), this);
    m_closeTabAction->setObjectName(QStringLiteral("CloseTabAction"));
    m_closeTabAction->setShortcut(QKeySequence::Close);
    connect(m_closeTabAction, &QAction::triggered, this, [this] {
        closeDocumentTab(m_documentWorkspace->currentIndex());
    });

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
    connect(m_devToolsAction, &QAction::triggered,
            this, &MarkdownEditorWindow::toggleWebEngineDevTools);

    bindActionIcon(m_newAction,
                   QStringLiteral("ic_fluent_document_add_20_regular"));
    bindActionIcon(m_openAction,
                   QStringLiteral("ic_fluent_folder_open_20_regular"));
    bindActionIcon(m_saveAction,
                   QStringLiteral("ic_fluent_save_20_regular"));
    bindActionIcon(m_exportHtmlAction,
                   QStringLiteral("ic_fluent_document_20_regular"));
    bindActionIcon(m_exportPdfAction,
                   QStringLiteral("ic_fluent_print_20_regular"));
    bindActionIcon(m_closeTabAction,
                   QStringLiteral("ic_fluent_dismiss_20_regular"));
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

    m_viewMenu = new QMenu(tr("视图"), this);
    QMenu* viewMenu = m_viewMenu;
    viewMenu->addAction(m_viewActions->outlineAction());
    viewMenu->addAction(m_viewActions->outlineNavAction());
    viewMenu->addAction(m_viewActions->openDocumentsAction());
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
    m_navigationActivityBar = new QToolBar(tr("导航类别"), this);
    m_navigationActivityBar->setObjectName(
        QStringLiteral("NavigationActivityBar"));
    m_navigationActivityBar->setOrientation(Qt::Vertical);
    m_navigationActivityBar->setMovable(false);
    m_navigationActivityBar->setFloatable(false);
    m_navigationActivityBar->setIconSize(QSize(18, 18));
    m_navigationActivityBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_navigationActivityBar->setFixedWidth(40);
    m_navigationActivityBar->addAction(
        m_viewActions->notebooksNavAction());
    m_navigationActivityBar->addAction(m_viewActions->aiNavAction());
    m_navigationActivityBar->addAction(
        m_viewActions->relationshipGraphAction());
    m_navigationActivityBar->addAction(
        m_viewActions->aiExtensionsAction());
    auto* navigationSpacer = new QWidget(m_navigationActivityBar);
    navigationSpacer->setAttribute(Qt::WA_TransparentForMouseEvents);
    navigationSpacer->setSizePolicy(
        QSizePolicy::Preferred, QSizePolicy::Expanding);
    m_navigationActivityBar->addWidget(navigationSpacer);
    addToolBar(Qt::LeftToolBarArea, m_navigationActivityBar);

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
    fileToolBar->setFixedHeight(34);
    fileToolBar->setIconSize(QSize(16, 16));
    fileToolBar->setToolButtonStyle(Qt::ToolButtonTextOnly);

    auto createMenuButton = [fileToolBar](
                                const QString& objectName,
                                const QString& text,
                                const QString& iconName,
                                QMenu* menu) {
        auto* button = new QToolButton(fileToolBar);
        button->setObjectName(objectName);
        button->setText(text);
        button->setToolTip(text);
        button->setAccessibleName(text);
        button->setIcon(themedIcon(iconName, 16));
        button->setIconSize(QSize(16, 16));
        button->setAutoRaise(true);
        button->setFixedSize(34, 34);
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        button->setPopupMode(QToolButton::InstantPopup);
        button->setMenu(menu);
        return button;
    };

    m_themeMenuButton = createMenuButton(
        QStringLiteral("ThemeMenuButton"), tr("主题"),
        QStringLiteral("ic_fluent_paint_brush_20_regular"),
        m_themeMenu);
    auto* navigationPaneButton = new QToolButton(fileToolBar);
    navigationPaneButton->setDefaultAction(
        m_viewActions->navigationBarAction());
    navigationPaneButton->setObjectName(
        QStringLiteral("NavigationPaneToggleButton"));
    navigationPaneButton->setAutoRaise(true);
    navigationPaneButton->setFixedSize(34, 34);
    navigationPaneButton->setIconSize(QSize(16, 16));
    navigationPaneButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    fileToolBar->addWidget(navigationPaneButton);

    for (QToolButton* button : {
             m_themeMenuButton}) {
        button->setParent(m_navigationActivityBar);
        button->setAccessibleName(button->text());
        button->setToolTip(button->text());
        m_navigationActivityBar->addWidget(button);
    }
    auto* settingsButton = new QToolButton(m_navigationActivityBar);
    settingsButton->setObjectName(
        QStringLiteral("NavigationSettingsButton"));
    settingsButton->setDefaultAction(
        m_viewActions->settingsAction());
    settingsButton->setAutoRaise(true);
    settingsButton->setFixedSize(34, 34);
    settingsButton->setIconSize(QSize(18, 18));
    settingsButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    settingsButton->setToolTip(tr("打开程序设置"));
    m_navigationActivityBar->addWidget(settingsButton);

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

    // “新建标签页”仍可通过菜单和快捷键使用；标题栏不再展示独立按钮。
    m_documentTabsController->newTabButton()->hide();

    m_viewModeMenuButton = new QToolButton(fileToolBar);
    m_viewModeMenuButton->setObjectName(
        QStringLiteral("ViewModeTitleBarButton"));
    m_viewModeMenuButton->setAutoRaise(true);
    m_viewModeMenuButton->setIcon(themedIcon(
        QStringLiteral(
            "ic_fluent_layout_column_two_20_regular"),
        16));
    m_viewModeMenuButton->setIconSize(QSize(16, 16));
    m_viewModeMenuButton->setFixedSize(34, 34);
    m_viewModeMenuButton->setToolButtonStyle(
        Qt::ToolButtonIconOnly);
    m_viewModeMenuButton->setPopupMode(
        QToolButton::InstantPopup);
    m_viewModeMenuButton->setMenu(m_viewModeMenu);
    m_viewModeMenuButton->setAccessibleName(
        tr("查看模式"));
    m_viewModeMenuButton->setToolTip(
        tr("选择查看模式"));
    updateViewModeMenuButton();
    fileToolBar->addWidget(m_viewModeMenuButton);

    auto* openDocumentsButton = new QToolButton(fileToolBar);
    openDocumentsButton->setDefaultAction(
        m_viewActions->openDocumentsAction());
    openDocumentsButton->setObjectName(
        QStringLiteral("OpenDocumentsTitleBarButton"));
    openDocumentsButton->setAutoRaise(true);
    openDocumentsButton->setFixedSize(34, 34);
    openDocumentsButton->setIconSize(QSize(16, 16));
    openDocumentsButton->setToolButtonStyle(
        Qt::ToolButtonIconOnly);
    fileToolBar->addWidget(openDocumentsButton);

    auto* outlineButton = new QToolButton(fileToolBar);
    outlineButton->setDefaultAction(
        m_viewActions->outlineNavAction());
    outlineButton->setObjectName(
        QStringLiteral("OutlineTitleBarButton"));
    outlineButton->setAutoRaise(true);
    outlineButton->setFixedSize(34, 34);
    outlineButton->setIconSize(QSize(16, 16));
    outlineButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    fileToolBar->addWidget(outlineButton);

    auto createWindowButton = [fileToolBar](
                                  const QString& objectName,
                                  const QString& toolTip) {
        auto* button = new QToolButton(fileToolBar);
        button->setObjectName(objectName);
        button->setAutoRaise(true);
        button->setFixedSize(38, 34);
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

    for (QWidget* child : fileToolBar->findChildren<QWidget*>()) {
        child->installEventFilter(fileToolBar);
    }

    m_formatToolBar->setSaveAction(m_saveAction);
    if (m_editorHeaderLayout) {
        m_editorHeaderLayout->addWidget(m_formatToolBar);
        const int layoutCount = m_editorHeaderLayout->count();
        if (layoutCount >= 2) {
            m_editorHeaderLayout->setStretch(layoutCount - 2, 0);
            m_editorHeaderLayout->setStretch(layoutCount - 1, 1);
        }
    }
}

void MarkdownEditorWindow::setLeftNavigationVisible(bool visible)
{
    if (!visible) {
        if (m_notebookDock) {
            m_notebookDock->hide();
        }
        if (m_aiDock) {
            m_aiDock->hide();
        }
        QTimer::singleShot(
            0, this,
            &MarkdownEditorWindow::updateDocumentTabAlignment);
        return;
    }

    QDockWidget* dock = m_notebookDock;
    if (m_viewActions->aiNavAction()->isChecked()) {
        dock = m_aiDock;
    }
    if (!dock) {
        return;
    }
    dock->show();
    dock->raise();
    QTimer::singleShot(
        0, this,
        &MarkdownEditorWindow::updateDocumentTabAlignment);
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
        return dock;
    };
    QAction* outlineAction = m_viewActions->outlineAction();
    auto syncLeftNavigationAction = [outlineAction, this] {
        if (!outlineAction) {
            return;
        }
        const bool visible =
            (m_notebookDock && m_notebookDock->isVisible())
            || (m_aiDock && m_aiDock->isVisible());
        const QSignalBlocker blocker(outlineAction);
        outlineAction->setChecked(visible);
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
                m_outlineDock->show();
            });
    connect(m_notebookWorkflow, &NotebookWorkflow::openNoteRequested,
            this, &MarkdownEditorWindow::openMarkdownFile);
    connect(m_notebookWorkflow, &NotebookWorkflow::pathRenamed,
            this, &MarkdownEditorWindow::updateDocumentPathsAfterRename);
    connect(m_notebookWorkflow, &NotebookWorkflow::pathDeleted,
            this, &MarkdownEditorWindow::detachDocumentsUnderPath);
    connect(m_notebookWorkflow, &NotebookWorkflow::statusMessage,
            this, [this](const QString& message, int timeout) {
                statusBar()->showMessage(message, timeout);
            });

    connect(m_outlineTree, &QTreeWidget::currentItemChanged,
            this, [this](QTreeWidgetItem* current, QTreeWidgetItem*) {
                jumpToHeading(current);
            });
    connect(m_notebookDock, &QDockWidget::visibilityChanged,
            this, [syncLeftNavigationAction](bool) {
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
            });
    connect(m_aiDock, &QDockWidget::visibilityChanged,
            this, [syncLeftNavigationAction](bool) {
                syncLeftNavigationAction();
            });

    addDockWidget(Qt::LeftDockWidgetArea, m_notebookDock);
    addDockWidget(Qt::LeftDockWidgetArea, m_aiDock);
    tabifyDockWidget(m_notebookDock, m_aiDock);
    addDockWidget(Qt::RightDockWidgetArea, m_outlineDock);
    if (QDockWidget* openDocuments = findChild<QDockWidget*>(
            QStringLiteral("OpenDocumentsDock"))) {
        tabifyDockWidget(openDocuments, m_outlineDock);
    }
    m_outlineDock->hide();
    m_aiDock->hide();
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
        m_documentSkillDock, &QDockWidget::hide);
    connect(
        m_documentSkillPanel,
        &DocumentSkillPanel::statusMessage,
        this, [this](const QString& message) {
            statusBar()->showMessage(message, 4000);
        });
    connect(
        m_documentSkillDock, &QDockWidget::visibilityChanged,
        this, [this](bool visible) {
            if (!visible && m_documentSkillPanel) {
                m_documentSkillPanel->cancelTask();
            }
        });

    addDockWidget(Qt::RightDockWidgetArea, m_documentSkillDock);
    if (QDockWidget* openDocuments = findChild<QDockWidget*>(
            QStringLiteral("OpenDocumentsDock"))) {
        tabifyDockWidget(openDocuments, m_documentSkillDock);
    }
    m_documentSkillDock->hide();
}

void MarkdownEditorWindow::selectNavigationPage(int index)
{
    QDockWidget* dock = index == 0
        ? m_notebookDock
        : (index == 1 ? m_outlineDock : m_aiDock);
    if (!dock) {
        return;
    }
    QAction* action = index == 0
        ? m_viewActions->notebooksNavAction()
        : (index == 1 ? m_viewActions->outlineNavAction()
                      : m_viewActions->aiNavAction());
    if (action && !action->isChecked()) {
        const QSignalBlocker blocker(m_viewActions->navigationGroup());
        action->setChecked(true);
    }
    dock->show();
    dock->raise();
    if (dock == m_outlineDock) {
        updateHeadingOutline();
    }
    QAction* outlineAction = m_viewActions->outlineAction();
    if (index != 1 && outlineAction) {
        const QSignalBlocker blocker(outlineAction);
        outlineAction->setChecked(true);
    }
}

void MarkdownEditorWindow::loadNotebooks()
{
    QString error;
    if (!m_notebookRepository.load(tr("我的笔记"), &error)
        && !error.isEmpty()) {
        statusBar()->showMessage(
            tr("知识库加载失败：%1").arg(error), 5000);
    }
    refreshNotebookTree();
}

void MarkdownEditorWindow::saveNotebooks()
{
    QString error;
    if (!m_notebookRepository.save(&error) && !error.isEmpty()) {
        statusBar()->showMessage(
            tr("知识库保存失败：%1").arg(error), 5000);
    }
}

void MarkdownEditorWindow::refreshNotebookTree()
{
    if (m_notebookPanel) {
        m_notebookPanel->refresh(m_notebookRepository.notebooks());
    }
    const DocumentTab* current =
        m_documentWorkspace
            ? m_documentWorkspace->at(
                  m_documentWorkspace->currentIndex())
            : nullptr;
    if (current
        && current->type == DocumentTabType::RelationshipGraph) {
        refreshRelationshipGraph();
    }
    if (current
        && current->type == DocumentTabType::AiExtensions) {
        refreshAiExtensions();
    }
}

void MarkdownEditorWindow::updateDocumentPathsAfterRename(
    const QString& oldPath, const QString& newPath, bool directory)
{
    if (!m_documentWorkspace->updatePaths(
            oldPath, newPath, directory)) {
        return;
    }
    for (int index = 0; index < m_documentWorkspace->count(); ++index) {
        m_documentTabsController->updateTab(index);
    }
    if (DocumentTab* current =
            m_documentWorkspace->at(
                m_documentWorkspace->currentIndex())) {
        m_documentWorkspace->setCurrentFilePath(current->filePath);
        configureDocumentHighlighter(current);
        m_highlighter = current->highlighter;
        m_htmlHighlighter = current->htmlHighlighter;
        applyHighlighterTheme();
    }
    updateWindowTitle();
    m_documentTabsController->refreshOpenDocuments();
    schedulePreview();
}

void MarkdownEditorWindow::detachDocumentsUnderPath(
    const QString& path, bool directory)
{
    const bool detached =
        m_documentWorkspace->detachPath(path, directory);
    if (!detached) {
        return;
    }
    for (int index = 0; index < m_documentWorkspace->count(); ++index) {
        m_documentTabsController->updateTab(index);
    }
    if (const DocumentTab* current =
            m_documentWorkspace->at(
                m_documentWorkspace->currentIndex())) {
        m_documentWorkspace->setCurrentFilePath(current->filePath);
        m_documentWorkspace->setCurrentSavedContent(QString());
        m_documentWorkspace->setCurrentDirty(true);
    }
    updateWindowTitle();
    m_documentTabsController->refreshOpenDocuments();
    schedulePreview();
    statusBar()->showMessage(
        tr("相关标签页仍保留在编辑器中，但已解除原文件路径。"),
        4000);
}

void MarkdownEditorWindow::openDroppedMarkdownFiles(const QMimeData* mimeData)
{
    const QStringList filePaths = markdownFilesFromMimeData(mimeData);
    int openedCount = 0;
    for (const QString& filePath : filePaths) {
        if (openMarkdownFile(filePath)) {
            ++openedCount;
        }
    }
    if (openedCount > 1) {
        statusBar()->showMessage(
            tr("已打开 %1 个文档").arg(openedCount), 3000);
    }
}

void MarkdownEditorWindow::loadAiConversations()
{
    QString error;
    if (!m_conversationController->load(&error)) {
        statusBar()->showMessage(
            tr("AI 会话加载失败：%1").arg(error), 5000);
    }
}

void MarkdownEditorWindow::saveAiConversations()
{
    QString error;
    if (!m_conversationController->save(&error)) {
        statusBar()->showMessage(
            tr("AI 会话保存失败：%1").arg(error), 5000);
    }
}

void MarkdownEditorWindow::deleteAiConversation(int index)
{
    const QVector<Conversation>& conversations =
        m_conversationController->conversations();
    if (m_conversationController->isBusy()
        || index < 0 || index >= conversations.size()) {
        return;
    }
    const Conversation conversation = conversations.at(index);
    const QString title = conversation.title.trimmed().isEmpty()
        ? tr("新对话") : conversation.title;
    if (QMessageBox::question(
            this,
            tr("删除对话"),
            tr("确定删除“%1”吗？此操作无法撤销。").arg(title),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    for (int documentIndex = m_documentWorkspace->count() - 1;
         documentIndex >= 0; --documentIndex) {
        const DocumentTab* tab = m_documentWorkspace->at(documentIndex);
        if (tab->type == DocumentTabType::AiConversation
            && tab->conversationId == conversation.id) {
            closeDocumentTab(documentIndex);
        }
    }

    m_conversationController->removeConversation(index);
    statusBar()->showMessage(tr("已删除对话：%1").arg(title), 2500);
}

int MarkdownEditorWindow::ensureAiConversationTab(
    bool activate, const QString& conversationId)
{
    if (m_conversationController->conversations().isEmpty()) {
        loadAiConversations();
    }
    if (m_conversationController->currentIndex() < 0
        && !m_conversationController->conversations().isEmpty()) {
        m_conversationController->selectConversation(0);
    }
    int aiTabIndex = -1;
    for (int index = 0; index < m_documentWorkspace->count(); ++index) {
        if (m_documentWorkspace->at(index)->type
            == DocumentTabType::AiConversation) {
            aiTabIndex = index;
            break;
        }
    }
    QString targetId = conversationId;
    if (targetId.isEmpty() && aiTabIndex >= 0) {
        targetId = m_documentWorkspace->at(aiTabIndex)->conversationId;
    }
    if (targetId.isEmpty()) {
        if (const Conversation* current =
                m_conversationController->current()) {
            targetId = current->id;
        }
    }
    if (!targetId.isEmpty()) {
        m_conversationController->selectConversation(targetId);
    }
    if (aiTabIndex < 0) {
        const Conversation* conversation =
            m_conversationController->current();
        const QString transcript = conversation
            ? buildAiTranscript(*conversation)
            : QStringLiteral("# NEBULA\n\n");
        aiTabIndex = addDocumentTab(
            transcript, QString(), tr("NEBULA"), false,
            DocumentTabType::AiConversation, targetId);
    } else if (!targetId.isEmpty()) {
        m_documentWorkspace->at(aiTabIndex)->conversationId = targetId;
    }

    if (activate) {
        m_documentTabsController->selectTab(aiTabIndex);
        refreshAiTranscript(true);
    }
    return aiTabIndex;
}

int MarkdownEditorWindow::ensureSettingsTab(bool activate)
{
    int settingsIndex = -1;
    for (int index = 0; index < m_documentWorkspace->count(); ++index) {
        if (m_documentWorkspace->at(index)->type == DocumentTabType::Settings) {
            settingsIndex = index;
            break;
        }
    }

    if (!m_settingsPage && m_workspaceLayout) {
        m_aiConfig = SharedAiConfig::load();
        m_settingsPage = new SettingsDialog(
            m_aiConfig, m_workspaceLayout->parentWidget());
        m_settingsPage->setObjectName(QStringLiteral("InlineSettingsPage"));
        m_settingsPage->setEmbeddedMode(true);
        m_settingsPage->hide();
        m_workspaceLayout->addWidget(m_settingsPage, 0, 0, 2, 1);

        auto closeSettingsTab = [this] {
            for (int index = 0; index < m_documentWorkspace->count(); ++index) {
                if (m_documentWorkspace->at(index)->type
                    == DocumentTabType::Settings) {
                    if (index != m_documentWorkspace->currentIndex()) {
                        m_documentTabsController->selectTab(index);
                    }
                    closeDocumentTab(index);
                    return;
                }
            }
        };
        connect(m_settingsPage, &SettingsDialog::embeddedCanceled,
                this, [closeSettingsTab] {
                    closeSettingsTab();
                });
        connect(m_settingsPage, &SettingsDialog::embeddedAccepted,
                this, [this, closeSettingsTab] {
                    const AppConfig config = m_settingsPage->config();
                    SharedAiConfig::save(config);
                    m_aiConfig = SharedAiConfig::load();
                    m_conversationController->setConfig(m_aiConfig);
                    closeSettingsTab();
                    applyTheme();
                    refreshThemeChoices();
                    applyRenderBackend(
                        MarkdownRenderer::backendFromId(
                            m_aiConfig.markdownRenderer));
                    statusBar()->showMessage(
                        tr("设置已保存"), 2500);
                });
    }

    if (settingsIndex < 0) {
        settingsIndex = addDocumentTab(
            QString(), QString(), tr("设置"), false,
            DocumentTabType::Settings);
    }
    if (activate) {
        m_documentTabsController->selectTab(settingsIndex);
    }
    return settingsIndex;
}

int MarkdownEditorWindow::ensureRelationshipGraphTab(bool activate)
{
    int graphIndex = -1;
    for (int index = 0; index < m_documentWorkspace->count(); ++index) {
        if (m_documentWorkspace->at(index)->type
            == DocumentTabType::RelationshipGraph) {
            graphIndex = index;
            break;
        }
    }

    const DocumentTab* activeTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    if (activeTab
        && activeTab->type != DocumentTabType::RelationshipGraph
        && !activeTab->filePath.isEmpty()) {
        m_relationshipGraphSourcePath = activeTab->filePath;
    }

    if (graphIndex < 0) {
        graphIndex = addDocumentTab(
            QString(), QString(), tr("关系图谱"), false,
            DocumentTabType::RelationshipGraph);
    }
    if (activate) {
        m_documentTabsController->selectTab(graphIndex);
    }
    return graphIndex;
}

int MarkdownEditorWindow::ensureAiExtensionsTab(bool activate)
{
    int extensionsIndex = -1;
    for (int index = 0; index < m_documentWorkspace->count(); ++index) {
        if (m_documentWorkspace->at(index)->type
            == DocumentTabType::AiExtensions) {
            extensionsIndex = index;
            break;
        }
    }
    if (extensionsIndex < 0) {
        extensionsIndex = addDocumentTab(
            QString(), QString(), tr("AI 扩展"), false,
            DocumentTabType::AiExtensions);
    }
    if (activate) {
        m_documentTabsController->selectTab(extensionsIndex);
    }
    return extensionsIndex;
}

QStringList MarkdownEditorWindow::notebookRootPaths() const
{
    QStringList roots;
    for (const NotebookInfo& notebook :
         m_notebookRepository.notebooks()) {
        if (!notebook.rootPath.isEmpty()
            && !roots.contains(notebook.rootPath)) {
            roots.append(notebook.rootPath);
        }
    }
    return roots;
}

QStringList MarkdownEditorWindow::workspaceSkillDirectories() const
{
    QStringList directories;
    for (const QString& root : notebookRootPaths()) {
        const QString directory =
            QDir(root).filePath(QStringLiteral(".nebula/skills"));
        if (!directories.contains(directory)) {
            directories.append(directory);
        }
    }
    return directories;
}

void MarkdownEditorWindow::refreshRelationshipGraph()
{
    if (!m_relationshipGraphWidget) {
        return;
    }
    m_relationshipGraphWidget->setRootPaths(
        notebookRootPaths());
    m_relationshipGraphWidget->refresh(
        m_relationshipGraphSourcePath);
    if (m_relationshipGraphWebActive
        && m_relationshipGraphWebView) {
        m_relationshipGraphWebView->render(
            m_relationshipGraphWidget->snapshot(),
            m_relationshipGraphSourcePath,
            relationshipGraphTheme());
    }
    updateDocumentStatus();
}

void MarkdownEditorWindow::setRelationshipGraphViewMode(int mode)
{
    m_relationshipGraphWebMode = qBound(0, mode, 2);
    m_relationshipGraphWebActive =
        m_relationshipGraphWebMode != 0;
    updateActiveDocumentLayout();
    if (m_relationshipGraphWebActive
        && m_relationshipGraphWebView) {
        m_relationshipGraphWebView->setViewMode(
            m_relationshipGraphWebMode);
        refreshRelationshipGraph();
    }
}

QJsonObject MarkdownEditorWindow::relationshipGraphTheme() const
{
    QJsonObject result;
    result.insert(QStringLiteral("dark"), m_darkTheme);
    result.insert(
        QStringLiteral("background"),
        themeColor(
            QStringLiteral("appBackground"),
            m_darkTheme ? QStringLiteral("#030711")
                        : QStringLiteral("#edf7fb")).name());
    result.insert(
        QStringLiteral("surface"),
        themeColor(
            QStringLiteral("appSurface"),
            m_darkTheme ? QStringLiteral("#07111f")
                        : QStringLiteral("#f8fcff")).name());
    result.insert(
        QStringLiteral("text"),
        themeColor(
            QStringLiteral("appText"),
            m_darkTheme ? QStringLiteral("#dffaff")
                        : QStringLiteral("#173247")).name());
    result.insert(
        QStringLiteral("muted"),
        themeColor(
            QStringLiteral("appTextMuted"),
            m_darkTheme ? QStringLiteral("#7894a9")
                        : QStringLiteral("#648197")).name());
    result.insert(
        QStringLiteral("border"),
        themeColor(
            QStringLiteral("appBorder"),
            m_darkTheme ? QStringLiteral("#1b4056")
                        : QStringLiteral("#bad8e7")).name());
    result.insert(
        QStringLiteral("accent"),
        themeColor(
            QStringLiteral("appAccent"),
            m_darkTheme ? QStringLiteral("#52f7ff")
                        : QStringLiteral("#087e9b")).name());
    result.insert(
        QStringLiteral("accentSecondary"),
        themeColor(
            QStringLiteral("appCodeText"),
            m_darkTheme ? QStringLiteral("#9b7bff")
                        : QStringLiteral("#7651cf")).name());
    return result;
}

void MarkdownEditorWindow::refreshAiExtensions()
{
    if (!m_skillRuntime || !m_aiExtensionsPage) {
        return;
    }
    const QStringList directories = workspaceSkillDirectories();
    m_aiExtensionsPage->setWorkspaceSkillDirectories(directories);
    m_aiExtensionsPage->refresh();
}

void MarkdownEditorWindow::applyAiExtensionContext()
{
    if (!m_skillRuntime || !m_conversationController) {
        return;
    }
    m_skillRuntime->refresh(workspaceSkillDirectories());
    QString skillContext =
        m_skillRuntime->contextForEnabledSkills();
    const QString resourceCatalog =
        m_skillRuntime->resourceCatalogForEnabledSkills();
    if (!resourceCatalog.isEmpty()) {
        skillContext +=
            tr("\n\n## Available Skill References\n\n"
               "When the selected Skill points to detailed reference "
               "material, call the `nebula_skill_read` tool with one of "
               "these skill/path pairs:\n\n%1")
                .arg(resourceCatalog);
    }
    m_conversationController->setSkillContext(skillContext);
    m_mcpToolBridge->refresh();
    m_conversationController->setMcpTools(
        m_mcpToolBridge->toolSpecs());
}

void MarkdownEditorWindow::applySkillToCurrentDocument()
{
    const int tabIndex = m_documentWorkspace->currentIndex();
    if (tabIndex < 0
        || tabIndex >= m_documentWorkspace->count()) {
        return;
    }
    DocumentTab* tab = m_documentWorkspace->at(tabIndex);
    if (!tab || tab->type != DocumentTabType::Markdown
        || !tab->document) {
        QMessageBox::information(
            this, tr("AI 处理"),
            tr("请先打开一个 Markdown 文档。"));
        return;
    }
    if (m_layoutMode != LayoutMode::Edit) {
        applyLayoutMode(LayoutMode::Edit);
    }

    m_skillRuntime->refresh(workspaceSkillDirectories());
    QVector<Nebula::Skills::Skill> skills;
    for (const Nebula::Skills::Skill& skill :
         m_skillRuntime->enabledSkills()) {
        if (!skill.editorActions.isEmpty()) {
            Nebula::Skills::Skill prepared = skill;
            prepared.instructions =
                m_skillRuntime->instructionsWithReferences(
                    skill.id, 48000);
            skills.append(prepared);
        }
    }
    if (skills.isEmpty()) {
        QMessageBox::information(
            this, tr("没有可用的文档 Skill"),
            tr("请先在“AI 扩展 > Skills”中启用支持文档处理的 Skill。"));
        return;
    }

    const QString documentText = tab->document->toPlainText();
    const QTextCursor sourceCursor = m_editor->textCursor();
    const int selectionStart =
        qMin(sourceCursor.anchor(), sourceCursor.position());
    const int selectionEnd =
        qMax(sourceCursor.anchor(), sourceCursor.position());
    const QString selection =
        sourceCursor.hasSelection()
        ? sourceCursor.selectedText().replace(
              QChar::ParagraphSeparator, QLatin1Char('\n'))
        : QString();
    m_documentSkillTabId = tab->id;
    m_documentSkillSnapshotHash = QCryptographicHash::hash(
        documentText.toUtf8(), QCryptographicHash::Sha256);
    m_documentSkillSelectionText = selection;
    m_documentSkillSelectionStart = selectionStart;
    m_documentSkillSelectionEnd = selectionEnd;

    m_documentSkillPanel->configure(
        m_conversationController->config(),
        skills,
        tab->title,
        documentText,
        selection,
        tab->filePath.isEmpty()
            ? QUrl::fromLocalFile(
                  QCoreApplication::applicationDirPath()
                  + QLatin1Char('/'))
            : QUrl::fromLocalFile(
                  QFileInfo(tab->filePath).absolutePath()
                  + QLatin1Char('/')));
    m_documentSkillDock->show();
    m_documentSkillDock->raise();
    statusBar()->showMessage(
        tr("已在右侧打开润色停靠窗。"), 2500);
}

void MarkdownEditorWindow::applyDocumentSkillOutput(
    const QString& scope, const QString& markdown)
{
    if (markdown.trimmed().isEmpty()) {
        return;
    }

    DocumentTab* targetTab = nullptr;
    for (int index = 0; index < m_documentWorkspace->count(); ++index) {
        if (m_documentWorkspace->at(index)->id
            == m_documentSkillTabId) {
            targetTab = m_documentWorkspace->at(index);
            break;
        }
    }
    if (!targetTab || !targetTab->document) {
        QMessageBox::warning(
            this, tr("无法应用结果"),
            tr("原文档标签页已经关闭。"));
        return;
    }
    const QByteArray currentHash = QCryptographicHash::hash(
        targetTab->document->toPlainText().toUtf8(),
        QCryptographicHash::Sha256);
    if (currentHash != m_documentSkillSnapshotHash) {
        QMessageBox::warning(
            this, tr("文档已经变化"),
            tr("处理期间文档内容发生了变化，结果未应用。"
               "请重新执行 AI 处理。"));
        return;
    }

    QTextCursor target(targetTab->document);
    if (scope == QStringLiteral("selection")) {
        if (m_documentSkillSelectionStart < 0
            || m_documentSkillSelectionEnd
                > targetTab->document->characterCount()) {
            QMessageBox::warning(
                this, tr("选区已经失效"),
                tr("原选区无法恢复，结果未应用。"));
            return;
        }
        target.setPosition(m_documentSkillSelectionStart);
        target.setPosition(
            m_documentSkillSelectionEnd, QTextCursor::KeepAnchor);
        if (target.selectedText().replace(
                QChar::ParagraphSeparator, QLatin1Char('\n'))
            != m_documentSkillSelectionText) {
            QMessageBox::warning(
                this, tr("选区已经变化"),
                tr("原选区内容与处理时不一致，结果未应用。"));
            return;
        }
    } else {
        target.select(QTextCursor::Document);
    }
    target.beginEditBlock();
    target.insertText(markdown);
    target.endEditBlock();
    m_documentSkillPanel->markApplied();
    if (m_documentWorkspace->currentIndex() >= 0
        && m_documentWorkspace->at(
               m_documentWorkspace->currentIndex())->id
            == m_documentSkillTabId) {
        m_editor->setTextCursor(target);
        m_editor->setFocus();
    }
    schedulePreview();
    statusBar()->showMessage(
        tr("Skill 结果已应用到编辑器。"), 3000);
}

void MarkdownEditorWindow::createAiConversation()
{
    if (m_conversationController->isBusy()
        || !m_conversationController->createConversation()) {
        return;
    }
    if (const Conversation* current =
            m_conversationController->current()) {
        ensureAiConversationTab(true, current->id);
    }
}

void MarkdownEditorWindow::showAiConversationInTab(
    const QString& conversationId)
{
    if (!m_conversationController->findById(conversationId)
        || !m_conversationController->selectConversation(
            conversationId)) {
        return;
    }
    const int tabIndex =
        ensureAiConversationTab(true, conversationId);
    if (tabIndex >= 0) {
        m_documentWorkspace->at(tabIndex)->conversationId = conversationId;
        refreshAiTranscript(true);
    }
}

QString MarkdownEditorWindow::buildAiTranscript(
    const Conversation& conversation) const
{
    QString transcript = QStringLiteral("# NEBULA\n\n");
    if (conversation.messages.isEmpty()) {
        transcript += tr("在下方输入内容开始一段新的对话。\n");
        return transcript;
    }
    for (const ChatMessage& message : conversation.messages) {
        if (message.role == ChatRole::System) {
            continue;
        }
        transcript += message.role == ChatRole::User
            ? tr("## 你\n\n")
            : (message.role == ChatRole::Tool
                   ? tr("## MCP 工具结果\n\n")
                   : tr("## NEBULA\n\n"));
        if (message.role == ChatRole::Tool) {
            transcript += QStringLiteral("```json\n%1\n```")
                              .arg(message.content.trimmed());
        } else if (message.content.trimmed().isEmpty()) {
            transcript += message.role == ChatRole::Assistant
                ? (message.toolCalls.isEmpty()
                       ? tr("_正在生成…_")
                       : tr("_正在请求 MCP 工具…_"))
                : QString();
        } else {
            transcript += message.content;
        }
        if (!message.reasoning.trimmed().isEmpty()) {
            QString reasoning = message.reasoning;
            reasoning.replace(QLatin1Char('\n'), QStringLiteral("\n> "));
            transcript += tr("\n\n> **思考过程**\n>\n> ") + reasoning;
        }
        transcript += QStringLiteral("\n\n---\n\n");
    }
    return transcript;
}

void MarkdownEditorWindow::refreshAiTranscript(bool follow)
{
    const Conversation* conversation = currentAiConversation();
    if (!conversation) {
        return;
    }
    const QString transcript = buildAiTranscript(*conversation);
    for (int index = 0; index < m_documentWorkspace->count(); ++index) {
        DocumentTab* tab = m_documentWorkspace->at(index);
        if (tab->type != DocumentTabType::AiConversation) {
            continue;
        }
        tab->conversationId = conversation->id;
        m_switchingDocument = true;
        tab->document->setPlainText(transcript);
        m_switchingDocument = false;
        tab->savedContent = transcript;
        tab->dirty = false;
        m_documentTabsController->updateTab(index);
        if (index == m_documentWorkspace->currentIndex()) {
            m_documentWorkspace->setCurrentSavedContent(transcript);
            m_documentWorkspace->setCurrentDirty(false);
            if (follow) {
                QTextCursor cursor(tab->document);
                cursor.movePosition(QTextCursor::End);
                m_editor->setTextCursor(cursor);
                m_editor->ensureCursorVisible();
                tab->cursorPosition = cursor.position();
            }
            updateDocumentStatus();
            renderPreview();
        }
    }
}

Conversation* MarkdownEditorWindow::currentAiConversation()
{
    return m_conversationController->current();
}

bool MarkdownEditorWindow::ensureAiRequestConfig()
{
    m_aiConfig = SharedAiConfig::load();
    const QUrl endpoint =
        normalizedChatEndpoint(m_aiConfig.endpoint);
    if (!endpoint.isValid() || endpoint.host().isEmpty()
        || (endpoint.scheme() != QStringLiteral("http")
            && endpoint.scheme() != QStringLiteral("https"))) {
        QMessageBox::warning(
            this, tr("AI 接口未配置"),
            tr("请先在主程序的“设置与模型”中填写有效的接口地址。"));
        return false;
    }
    m_aiConfig.endpoint = endpoint;
    m_conversationController->setConfig(m_aiConfig);
    if (m_aiConfig.provider == QStringLiteral("deepseek")
        && effectiveApiKey(m_aiConfig).isEmpty()) {
        QMessageBox::warning(
            this, tr("需要 API Key"),
            tr("DeepSeek 请求需要 API Key。请先在主程序中配置，"
               "或设置 DEEPSEEK_API_KEY 环境变量后重启。"));
        return false;
    }
    return true;
}

void MarkdownEditorWindow::sendAiMessage()
{
    if (m_conversationController->isBusy()) {
        return;
    }
    const QString text =
        m_conversationPanel->inputText().trimmed();
    if (text.isEmpty() || !ensureAiRequestConfig()) {
        return;
    }
    applyAiExtensionContext();
    ConversationSendError sendError = ConversationSendError::None;
    const bool started =
        m_conversationController->send(text, &sendError);
    if (!started && sendError != ConversationSendError::StartFailed) {
        return;
    }
    m_conversationPanel->clearInput();
    if (const Conversation* conversation =
            m_conversationController->current()) {
        ensureAiConversationTab(true, conversation->id);
    }
    refreshAiTranscript(true);
}

void MarkdownEditorWindow::createWorkspace()
{
    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->setObjectName(QStringLiteral("WorkspaceSplitter"));
    m_splitter->setChildrenCollapsible(false);
    m_splitter->setHandleWidth(1);
    m_splitter->setAttribute(Qt::WA_TranslucentBackground);

    auto createPane = [this](bool showSourceToolHeader) {
        QFrame* pane = new QFrame(m_splitter);
        pane->setObjectName(QStringLiteral("EditorPane"));
        pane->setFrameShape(QFrame::NoFrame);

        QVBoxLayout* layout = new QVBoxLayout(pane);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);

        if (showSourceToolHeader) {
            QWidget* header = new QWidget(pane);
            header->setObjectName(QStringLiteral("PaneHeader"));
            QHBoxLayout* headerLayout = new QHBoxLayout(header);
            headerLayout->setContentsMargins(4, 0, 4, 0);
            headerLayout->setSpacing(0);
            headerLayout->addStretch();
            layout->addWidget(header);
        }

        return pane;
    };

    m_editorPane = createPane(true);
    m_previewPane = createPane(false);
    if (QWidget* editorHeader = m_editorPane->findChild<QWidget*>(
            QStringLiteral("PaneHeader"))) {
        m_editorHeaderLayout =
            qobject_cast<QHBoxLayout*>(editorHeader->layout());
    }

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
    m_editor->setFont(editorFont);
    m_highlighter = new MarkdownHighlighter(m_editor->document());
    connect(m_editor->verticalScrollBar(), &QScrollBar::valueChanged,
            this, [this] {
                if (m_scrollSyncTimer) {
                    m_scrollSyncTimer->start();
                }
            });

    m_liveEditor = new WebEngineMarkdownEditor(
        m_editorStack, this);
    m_liveEditor->widget()->setObjectName(
        QStringLiteral("LiveMarkdownEditor"));
    connect(m_liveEditor, &WebEngineMarkdownEditor::textChanged,
            this, &MarkdownEditorWindow::handleLiveEditorText);
    connect(m_liveEditor, &WebEngineMarkdownEditor::cursorMoved,
            this, [this](int line, int column) {
                if (m_layoutMode == LayoutMode::Live) {
                    m_cursorLabel->setText(
                        tr("第 %1 行，第 %2 列")
                            .arg(line)
                            .arg(column));
                }
            });
    connect(
        m_liveEditor,
        &WebEngineMarkdownEditor::wikiLinkActivated,
        this, [this](const QString& target) {
            openWikiLink(
                target.section(QLatin1Char('#'), 0, 0).trimmed(),
                target.section(
                    QLatin1Char('#'), 1).trimmed());
        });
    connect(
        m_liveEditor,
        &WebEngineMarkdownEditor::documentLinkActivated,
        this, &MarkdownEditorWindow::openDocumentLink);
    connect(m_liveEditor, &WebEngineMarkdownEditor::ready,
            this, [this] {
                if (m_layoutMode == LayoutMode::Live) {
                    syncLiveEditorFromSource();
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
                    if ((*item)->data(0, kHeadingIndexRole).toInt()
                            == headingIndex
                        && (*item)->data(0, kHeadingIndexRole).isValid()) {
                        const QSignalBlocker blocker(m_outlineTree);
                        m_outlineTree->setCurrentItem(*item);
                        m_outlineTree->scrollToItem(*item);
                        break;
                    }
                    ++item;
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
    m_editorStack->addWidget(m_editor);
    m_editorStack->addWidget(m_liveEditor->widget());
    m_editorStack->setCurrentWidget(m_editor);
    m_editorPane->layout()->addWidget(m_editorStack);
    m_previewPane->layout()->addWidget(
        m_previewCoordinator->widget());

    m_splitter->addWidget(m_editorPane);
    m_splitter->addWidget(m_previewPane);
    m_splitter->setStretchFactor(0, 1);
    m_splitter->setStretchFactor(1, 1);
    m_splitter->setSizes({640, 640});

    m_relationshipGraphWidget =
        new Nebula::RelationshipGraph::GraphWidget(this);
    m_relationshipGraphWidget->hide();
    connect(
        m_relationshipGraphWidget,
        &Nebula::RelationshipGraph::GraphWidget::noteActivated,
        this, [this](const QString& path) {
            if (!openMarkdownFile(path)) {
                statusBar()->showMessage(
                    tr("无法打开关系笔记：%1").arg(path), 3000);
            }
        });
    connect(
        m_relationshipGraphWidget,
        &Nebula::RelationshipGraph::GraphWidget::webPreviewRequested,
        this, [this] { setRelationshipGraphViewMode(1); });
    connect(
        m_relationshipGraphWidget,
        &Nebula::RelationshipGraph::GraphWidget::neuralPreviewRequested,
        this, [this] { setRelationshipGraphViewMode(2); });
    m_relationshipGraphWebView =
        new RelationshipGraphWebView(this);
    m_relationshipGraphWebView->hide();
    connect(
        m_relationshipGraphWebView,
        &RelationshipGraphWebView::noteActivated,
        this, [this](const QString& path) {
            if (!openMarkdownFile(path)) {
                statusBar()->showMessage(
                    tr("无法打开关系笔记：%1").arg(path), 3000);
            }
        });
    connect(
        m_relationshipGraphWebView,
        &RelationshipGraphWebView::nativeViewRequested,
        this, [this] { setRelationshipGraphViewMode(0); });
    connect(
        m_relationshipGraphWebView,
        &RelationshipGraphWebView::canvasViewRequested,
        this, [this] { setRelationshipGraphViewMode(1); });
    connect(
        m_relationshipGraphWebView,
        &RelationshipGraphWebView::neuralViewRequested,
        this, [this] { setRelationshipGraphViewMode(2); });
    m_aiExtensionsPage =
        new AiExtensionsPage(
            m_skillRuntime, m_mcpRuntime, this);
    m_aiExtensionsPage->hide();
    connect(
        m_aiExtensionsPage, &AiExtensionsPage::statusMessage,
        this, [this](const QString& message) {
            statusBar()->showMessage(message, 2500);
        });

    QWidget* workspace = new QWidget(this);
    workspace->setObjectName(QStringLiteral("appRoot"));
    QGridLayout* workspaceLayout = new QGridLayout(workspace);
    m_workspaceLayout = workspaceLayout;
    workspaceLayout->setContentsMargins(0, 0, 0, 0);
    workspaceLayout->setSpacing(0);

    m_documentTabsController = new DocumentTabsController(
        m_documentWorkspace, m_conversationController,
        this, workspace, this);
    connect(m_documentTabsController,
            &DocumentTabsController::activateRequested,
            this, &MarkdownEditorWindow::activateDocumentTab);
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
                while (m_documentWorkspace->count() > 1) {
                    const int before = m_documentWorkspace->count();
                    closeDocumentTab(0);
                    if (m_documentWorkspace->count() == before) {
                        return;
                    }
                }
                closeDocumentTab(0);
            });
    connect(m_documentTabsController,
            &DocumentTabsController::closeOthersRequested,
            this, [this](int keepIndex) {
                DocumentTab* keep = m_documentWorkspace->at(keepIndex);
                if (!keep) {
                    return;
                }
                while (m_documentWorkspace->count() > 1) {
                    const int current = m_documentWorkspace->indexOf(keep);
                    const int closeIndex = current == 0 ? 1 : 0;
                    const int before = m_documentWorkspace->count();
                    closeDocumentTab(closeIndex);
                    if (m_documentWorkspace->count() == before) {
                        return;
                    }
                }
            });
    connect(m_documentTabsController,
            &DocumentTabsController::closeLeftRequested,
            this, [this](int index) {
                for (int current = index - 1; current >= 0; --current) {
                    closeDocumentTab(0);
                }
            });
    connect(m_documentTabsController,
            &DocumentTabsController::closeRightRequested,
            this, [this](int index) {
                DocumentTab* keep = m_documentWorkspace->at(index);
                if (!keep) {
                    return;
                }
                while (m_documentWorkspace->indexOf(keep) + 1
                       < m_documentWorkspace->count()) {
                    closeDocumentTab(
                        m_documentWorkspace->indexOf(keep) + 1);
                }
            });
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
            &DocumentTabsController::openPathRequested,
            this, &MarkdownEditorWindow::openPathLocation);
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
    m_background = new ThemeBackgroundWidget(workspace);
    workspaceLayout->addWidget(m_background, 0, 0);
    workspaceLayout->addWidget(m_splitter, 0, 0);
    workspaceLayout->addWidget(
        m_relationshipGraphWidget, 0, 0);
    workspaceLayout->addWidget(
        m_relationshipGraphWebView, 0, 0);
    workspaceLayout->addWidget(m_aiExtensionsPage, 0, 0);

    m_emptyWorkspacePage = new QWidget(workspace);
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
    workspaceLayout->addWidget(m_emptyWorkspacePage, 0, 0);
    m_background->lower();
    workspaceLayout->addWidget(
        m_conversationPanel->composerWidget(), 1, 0);
    workspaceLayout->setRowStretch(0, 1);
    setCentralWidget(workspace);
}

void MarkdownEditorWindow::createStatusBar()
{
    statusBar()->setSizeGripEnabled(false);

    auto* brand = new QWidget(statusBar());
    brand->setObjectName(QStringLiteral("StatusBrand"));
    auto* brandLayout = new QHBoxLayout(brand);
    brandLayout->setContentsMargins(7, 0, 10, 0);
    brandLayout->setSpacing(6);
    auto* brandIcon = new QLabel(brand);
    brandIcon->setObjectName(QStringLiteral("StatusBrandIcon"));
    brandIcon->setPixmap(
        markdownEditorApplicationIcon().pixmap(16, 16));
    brandIcon->setFixedSize(16, 16);
    auto* brandName = new QLabel(QStringLiteral("NEBULA"), brand);
    brandName->setObjectName(QStringLiteral("AppBrandName"));
    QFont brandFont = brandName->font();
    brandFont.setBold(true);
    brandName->setFont(brandFont);
    brandLayout->addWidget(brandIcon);
    brandLayout->addWidget(brandName);
    if (auto* statusLayout =
            qobject_cast<QBoxLayout*>(statusBar()->layout())) {
        statusLayout->insertWidget(0, brand, 0);
    } else {
        statusBar()->insertWidget(0, brand);
    }
    statusBar()->clearMessage();

    m_renderModeMenuButton = new QToolButton(this);
    m_renderModeMenuButton->setObjectName(
        QStringLiteral("RenderModeStatusButton"));
    m_renderModeMenuButton->setAutoRaise(true);
    m_renderModeMenuButton->setIcon(themedIcon(
        QStringLiteral("ic_fluent_markdown_20_regular"), 16));
    m_renderModeMenuButton->setIconSize(QSize(16, 16));
    m_renderModeMenuButton->setFixedSize(26, 20);
    m_renderModeMenuButton->setToolButtonStyle(
        Qt::ToolButtonIconOnly);
    m_renderModeMenuButton->setPopupMode(
        QToolButton::InstantPopup);
    m_renderModeMenuButton->setMenu(m_renderModeMenu);
    m_renderModeMenuButton->setAccessibleName(
        tr("渲染模式"));
    m_renderModeMenuButton->setToolTip(
        tr("选择渲染模式"));

    auto* devToolsButton = new QToolButton(this);
    devToolsButton->setDefaultAction(m_devToolsAction);
    devToolsButton->setObjectName(
        QStringLiteral("DevToolsStatusButton"));
    devToolsButton->setAutoRaise(true);
    devToolsButton->setFixedSize(26, 20);
    devToolsButton->setIconSize(QSize(16, 16));
    devToolsButton->setToolButtonStyle(
        Qt::ToolButtonIconOnly);
    devToolsButton->setAccessibleName(
        tr("WebEngine 开发者工具"));
    devToolsButton->setToolTip(
        tr("显示或隐藏 WebEngine 开发者工具 (F12)"));

    m_documentLabel = new QLabel(this);
    m_documentLabel->setObjectName(QStringLiteral("StatusLabel"));
    m_cursorLabel = new QLabel(this);
    m_cursorLabel->setObjectName(QStringLiteral("StatusLabel"));
    m_cursorLabel->setVisible(
        m_layoutMode == LayoutMode::Edit);

    statusBar()->addPermanentWidget(m_renderModeMenuButton);
    statusBar()->addPermanentWidget(devToolsButton);
    statusBar()->addPermanentWidget(m_documentLabel);
    statusBar()->addPermanentWidget(m_cursorLabel);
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
    m_highlighter = tab->highlighter;
    m_documentTabsController->addTab(index);
    m_documentWorkspace->setCurrentIndex(0);
    m_documentTabsController->selectTab(0);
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

    int fixedRightWidth = 0;
    const QStringList fixedRightButtons = {
        QStringLiteral("ViewModeTitleBarButton"),
        QStringLiteral("OpenDocumentsTitleBarButton"),
        QStringLiteral("OutlineTitleBarButton"),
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
    constexpr int kTabControlGap = 12;
    m_documentTabsController->setAvailableWidth(
        qMax(0, toolbarRight - editorLeft
                     - fixedRightWidth - kTabControlGap));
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
            updateCursorStatus();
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
    if (m_relationshipGraphWidget) {
        m_relationshipGraphWidget->hide();
    }
    if (m_relationshipGraphWebView) {
        m_relationshipGraphWebView->hide();
        m_relationshipGraphWebView->lower();
    }
    if (m_aiExtensionsPage) {
        m_aiExtensionsPage->hide();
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
    if (m_renderModeMenuButton) {
        m_renderModeMenuButton->setEnabled(false);
    }
    if (m_cursorLabel) {
        m_cursorLabel->hide();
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
        statusBar()->showMessage(
            tr("无法打开路径：%1").arg(directory), 3000);
    }
}

int MarkdownEditorWindow::addDocumentTab(
    const QString& content,
    const QString& filePath,
    const QString& title,
    bool activate,
    DocumentTabType type,
    const QString& conversationId,
    bool loading)
{
    const int index = m_documentWorkspace->add(
        content, filePath, title, type, conversationId,
        loading, m_editor->font());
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
                int tabIndex = -1;
                for (int index = 0; index < m_documentWorkspace->count(); ++index) {
                    if (m_documentWorkspace->at(index)->document == document) {
                        tabIndex = index;
                        break;
                    }
                }
                if (tabIndex < 0 || tabIndex != m_documentWorkspace->currentIndex()) {
                    return;
                }
                DocumentTab* tab = m_documentWorkspace->at(tabIndex);
                if (tab->loading
                    || !DocumentTypes::isEditable(tab->type)) {
                    return;
                }
                m_documentWorkspace->setCurrentDirty(true);
                tab->filePath = m_documentWorkspace->currentFilePath();
                tab->dirty = true;
                m_documentTabsController->updateTab(tabIndex);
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
    m_documentTabsController->updateTab(m_documentWorkspace->currentIndex());
}

void MarkdownEditorWindow::activateDocumentTab(int index)
{
    if (index < 0 || index >= m_documentWorkspace->count()) {
        return;
    }
    if (index == m_documentWorkspace->currentIndex()) {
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
    DocumentTab* tab = m_documentWorkspace->at(index);
    if (m_emptyWorkspacePage) {
        m_emptyWorkspacePage->hide();
    }
    m_switchingDocument = true;
    m_editor->setDocument(tab->document);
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
    if (m_cursorLabel) {
        m_cursorLabel->setVisible(
            m_layoutMode == LayoutMode::Edit
            && !graphTab && !extensionsTab);
    }
    const bool markdownDocument =
        tab->type == DocumentTabType::Markdown;
    const bool structuredSource =
        DocumentTypes::isStructuredSource(tab->type);
    const bool liveModeActive =
        m_layoutMode == LayoutMode::Live
        && markdownDocument;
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
            !settingsTab && !graphTab && !extensionsTab);
    }
    if (m_settingsPage) {
        m_settingsPage->setVisible(settingsTab);
    }
    if (m_relationshipGraphWidget) {
        m_relationshipGraphWidget->setVisible(
            graphTab && !m_relationshipGraphWebActive);
    }
    if (m_relationshipGraphWebView) {
        const bool showWeb =
            graphTab && m_relationshipGraphWebActive;
        m_relationshipGraphWebView->setAttribute(
            Qt::WA_DontShowOnScreen, !showWeb);
        m_relationshipGraphWebView->setVisible(showWeb);
        if (!showWeb) {
            m_relationshipGraphWebView->hide();
            m_relationshipGraphWebView->lower();
        }
    }
    if (m_aiExtensionsPage) {
        m_aiExtensionsPage->setVisible(extensionsTab);
    }
    if (m_documentSkillDock
        && m_documentSkillDock->isVisible()
        && (!markdownDocument || m_layoutMode != LayoutMode::Edit
            || m_documentSkillTabId != tab->id)) {
        m_documentSkillPanel->cancelTask();
        m_documentSkillDock->hide();
    }
    if (m_editorHeaderLayout && m_editorHeaderLayout->parentWidget()) {
        m_editorHeaderLayout->parentWidget()->setVisible(
            editableDocument && !liveModeActive);
    }
    if (m_formatToolBar) {
        m_formatToolBar->setVisible(
            markdownDocument && !liveModeActive);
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
    if (m_renderModeMenuButton) {
        m_renderModeMenuButton->setEnabled(
            !readOnlyPreview && !structuredSource);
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
    updateCursorStatus();
    m_documentTabsController->refreshOpenDocuments();
    if (aiConversation) {
        refreshAiTranscript(false);
        m_conversationPanel->focusInput();
    } else if (settingsTab) {
        if (m_settingsPage) {
            m_settingsPage->setFocus();
        }
    } else if (graphTab) {
        if (m_relationshipGraphWidget) {
            m_relationshipGraphWidget->setFocus();
        }
    } else if (extensionsTab) {
        if (m_aiExtensionsPage) {
            m_aiExtensionsPage->setFocus();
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

    if (m_documentWorkspace->count() == 1) {
        m_previewCoordinator->pauseVideo();
        clearDocumentTabs();
        showEmptyWorkspace();
        return;
    }

    const int nextIndex =
        index + 1 < m_documentWorkspace->count() ? index + 1 : index - 1;
    activateDocumentTab(nextIndex);
    m_documentWorkspace->removeAt(index);
    m_documentTabsController->refreshTabs();
    if (closingType == DocumentTabType::Settings && m_settingsPage) {
        m_settingsPage->hide();
        m_settingsPage->deleteLater();
        m_settingsPage = nullptr;
    }
    updateWindowTitle();
    updateDocumentStatus();
    updateCursorStatus();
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

void MarkdownEditorWindow::saveSession()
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
    for (int index = 0; index < m_documentWorkspace->count(); ++index) {
        const DocumentTab* tab = m_documentWorkspace->at(index);
        if (tab->type == DocumentTabType::Settings) {
            continue;
        }
        if (index == m_documentWorkspace->currentIndex()) {
            session.activeTab = session.tabs.size();
        }
        DocumentSessionTab savedTab;
        savedTab.type = DocumentTypes::id(tab->type);
        savedTab.conversationId = tab->conversationId;
        savedTab.title = tab->title;
        savedTab.filePath = tab->filePath;
        const bool needsStoredContent =
            DocumentTypes::isEditable(tab->type)
            && (tab->dirty || tab->filePath.isEmpty());
        if (needsStoredContent) {
            savedTab.content = tab->document->toPlainText();
            savedTab.savedContent = tab->savedContent;
        }
        savedTab.cursor = tab->cursorPosition;
        savedTab.scroll = tab->scrollValue;
        savedTab.dirty = tab->dirty;
        session.tabs.append(savedTab);
    }

    QString error;
    if (!m_sessionStore.save(session, &error) && !error.isEmpty()) {
        statusBar()->showMessage(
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

    clearDocumentTabs();
    {
        const QSignalBlocker blocker(m_documentTabsController->tabBar());
        for (const DocumentSessionTab& savedTab : session.tabs) {
            const bool aiConversation =
                savedTab.type == QStringLiteral("ai");
            const DocumentTabType restoredType = aiConversation
                ? DocumentTabType::AiConversation
                : DocumentTypes::fromId(
                      savedTab.type,
                      DocumentTypes::fromPath(savedTab.filePath));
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
            m_documentTabsController->updateTab(index);

        }
    }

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

    const int activeTab = qBound(
        0, session.activeTab, m_documentWorkspace->count() - 1);
    m_documentWorkspace->setCurrentIndex(-1);
    m_documentTabsController->selectTab(activeTab, false);
    activateDocumentTab(activeTab);
    const int layoutMode = qBound(
        0, session.layoutMode,
        static_cast<int>(LayoutMode::Live));
    applyLayoutMode(static_cast<LayoutMode>(layoutMode));
    return true;
}

void MarkdownEditorWindow::clearDocumentTabs()
{
    m_switchingDocument = true;
    QTextDocument* blank = new QTextDocument(m_editor);
    blank->setDocumentLayout(new QPlainTextDocumentLayout(blank));
    m_editor->setDocument(blank);
    m_highlighter = nullptr;
    m_htmlHighlighter = nullptr;
    m_structuredHighlighter = nullptr;

    m_documentWorkspace->clear();
    m_documentWorkspace->setCurrentIndex(-1);
    m_documentTabsController->refreshTabs();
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

void MarkdownEditorWindow::updateActiveDocumentLayout()
{
    const DocumentTab* activeTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    if (!activeTab) {
        if (m_splitter) {
            m_splitter->hide();
        }
        if (m_settingsPage) {
            m_settingsPage->hide();
        }
        if (m_relationshipGraphWidget) {
            m_relationshipGraphWidget->hide();
        }
        if (m_relationshipGraphWebView) {
            m_relationshipGraphWebView->hide();
        }
        if (m_aiExtensionsPage) {
            m_aiExtensionsPage->hide();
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
    if (extensionsTab) {
        if (m_splitter) {
            m_splitter->hide();
        }
        if (m_settingsPage) {
            m_settingsPage->hide();
        }
        if (m_relationshipGraphWidget) {
            m_relationshipGraphWidget->hide();
        }
        if (m_relationshipGraphWebView) {
            m_relationshipGraphWebView->hide();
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
        if (m_relationshipGraphWidget) {
            m_relationshipGraphWidget->setVisible(
                !m_relationshipGraphWebActive);
            if (!m_relationshipGraphWebActive) {
                m_relationshipGraphWidget->raise();
            }
        }
        if (m_relationshipGraphWebView) {
            m_relationshipGraphWebView->setVisible(
                m_relationshipGraphWebActive);
            if (m_relationshipGraphWebActive) {
                m_relationshipGraphWebView->raise();
            }
        }
        return;
    }
    if (m_relationshipGraphWidget) {
        m_relationshipGraphWidget->hide();
    }
    if (m_relationshipGraphWebView) {
        m_relationshipGraphWebView->hide();
        m_relationshipGraphWebView->lower();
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
    if (m_editorHeaderLayout
        && m_editorHeaderLayout->parentWidget()) {
        m_editorHeaderLayout->parentWidget()->setVisible(
            !liveVisible
            && activeTab
            && DocumentTypes::isEditable(activeTab->type));
    }
    if (m_formatToolBar) {
        m_formatToolBar->setVisible(
            !liveVisible
            && activeTab
            && activeTab->type == DocumentTabType::Markdown);
    }
    if (liveVisible) {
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
            m_splitter->setSizes({640, 640});
        } else if (showEditor) {
            m_splitter->setSizes({1, 0});
        } else if (showPreview) {
            m_splitter->setSizes({0, 1});
        }
    }
}

void MarkdownEditorWindow::applyLayoutMode(LayoutMode mode)
{
    if (m_layoutMode == LayoutMode::Live
        && mode != LayoutMode::Live
        && m_liveEditor) {
        m_liveEditor->flush();
    }
    m_layoutMode = mode;
    updateViewModeMenuButton();
    const DocumentTab* activeTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    const bool graphTab =
        activeTab
        && activeTab->type == DocumentTabType::RelationshipGraph;
    const bool extensionsTab =
        activeTab
        && activeTab->type == DocumentTabType::AiExtensions;
    if (!activeTab) {
        m_viewActions->setLayoutMode(static_cast<int>(mode));
        updateActiveDocumentLayout();
        return;
    }
    if (m_cursorLabel) {
        m_cursorLabel->setVisible(
            m_layoutMode == LayoutMode::Edit
            && !graphTab && !extensionsTab);
    }
    m_viewActions->setLayoutMode(static_cast<int>(mode));
    updateActiveDocumentLayout();

    const bool settingsTab =
        activeTab && activeTab->type == DocumentTabType::Settings;
    if (graphTab || extensionsTab) {
        statusBar()->showMessage(
            tr("当前页面不套用文档布局"), 1800);
        return;
    }
    if (settingsTab) {
        statusBar()->showMessage(tr("设置页不套用编辑布局"), 1800);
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
    statusBar()->showMessage(tr("已切换到%1").arg(modeName), 1800);
}

void MarkdownEditorWindow::applyTheme()
{
    DesignThemeManager* theme = DesignThemeManager::instance();
    const QColor background = themeColor(
        QStringLiteral("appBackground"), "#0F1217");
    const QColor surface = themeColor(
        QStringLiteral("appSurface"), "#181D24");
    const QColor raised = themeColor(
        QStringLiteral("appSurfaceRaised"), "#202833");
    const QColor input = themeColor(
        QStringLiteral("appInput"), "#111820");
    const QColor text = themeColor(
        QStringLiteral("appText"), "#E8EDF5");
    const QColor muted = themeColor(
        QStringLiteral("appTextMuted"), "#9AA7B8");
    const QColor border = themeColor(
        QStringLiteral("appBorder"), "#344052");
    const QColor borderStrong = themeColor(
        QStringLiteral("appBorderStrong"), "#4A586C");
    const QColor accent = themeColor(
        QStringLiteral("appAccent"), "#84B4FF");
    const QColor accentHover = themeColor(
        QStringLiteral("appAccentHover"), accent);
    const QColor accentPressed = themeColor(
        QStringLiteral("appAccentPressed"), accent);
    const QColor selection = themeColor(
        QStringLiteral("appSelection"), "#29445F");
    const QColor scrollbar = themeColor(
        QStringLiteral("appScrollbar"), border);
    const QColor scrollbarHover = themeColor(
        QStringLiteral("appScrollbarHover"), borderStrong);
    const QColor hover = themeColor(
        QStringLiteral("appHover"), raised);
    const QColor codeBackground = themeColor(
        QStringLiteral("appCodeSurface"), "#111827");
    const QColor codeText = themeColor(
        QStringLiteral("appCodeText"), "#F9A8D4");
    const QColor success = themeColor(
        QStringLiteral("appSuccess"), "#76D7B3");
    const QColor chromeBackground = themeColor(
        QStringLiteral("appSidebar"), background.darker(115));

    m_darkTheme = background.lightnessF() < 0.5;
    const bool hasImage = theme->hasBackgroundImage();
    const int panelAlpha = hasImage
        ? qBound(72, qRound(theme->panelOpacity() * 2.55), 235)
        : 255;
    const QString paneSurface = rgbaColor(surface, panelAlpha);
    const QString editorSurface = rgbaColor(input, panelAlpha);
    const int toolbarAlpha = hasImage
        ? qBound(112, panelAlpha + 16, 235) : 255;
    const int chromeAlpha = hasImage
        ? qBound(96, panelAlpha + 8, 235) : 255;
    const QString toolbarSurface = rgbaColor(raised, toolbarAlpha);
    const QString chromeSurface = rgbaColor(chromeBackground, chromeAlpha);
    const QString editorPaneSurface =
        hasImage ? QStringLiteral("transparent")
                 : rgbaColor(surface, 255);
    const QString rootBackground = hasImage
        ? QStringLiteral("transparent") : background.name();
    const QString sansFamily = theme->stringValue(
        QStringLiteral("typography.familySans"),
        QStringLiteral("Microsoft YaHei UI"));
    const QString monoFamily = theme->stringValue(
        QStringLiteral("typography.familyMono"),
        QStringLiteral("Consolas"));
    const QString smallSize = theme->stringValue(
        QStringLiteral("typography.sizeSmall"), QStringLiteral("8.5pt"));
    const QString bodySize = theme->stringValue(
        QStringLiteral("typography.sizeBody"), QStringLiteral("10pt"));
    const QString codeSize = theme->stringValue(
        QStringLiteral("typography.sizeCode"), QStringLiteral("10pt"));
    const QString radius = theme->stringValue(
        QStringLiteral("dimension.radiusSmall"), QStringLiteral("7px"));

    QString stylesheet = theme->applicationStyleSheet();
    stylesheet += loadTextResource(
        QStringLiteral(":/markdown-editor/resources/editor.qss"));
    stylesheet.replace(QStringLiteral("@ROOT_BG@"), rootBackground);
    stylesheet.replace(QStringLiteral("@TOOLBAR_BG@"), toolbarSurface);
    stylesheet.replace(QStringLiteral("@CHROME_BG@"), chromeSurface);
    stylesheet.replace(QStringLiteral("@PANE_BG@"), paneSurface);
    stylesheet.replace(
        QStringLiteral("@EDITOR_PANE_BG@"), editorPaneSurface);
    stylesheet.replace(QStringLiteral("@HEADER_BG@"),
                       rgbaColor(raised, toolbarAlpha));
    stylesheet.replace(QStringLiteral("@EDITOR_BG@"), editorSurface);
    stylesheet.replace(QStringLiteral("@RAISED@"), raised.name());
    stylesheet.replace(QStringLiteral("@TEXT@"), text.name());
    stylesheet.replace(QStringLiteral("@MUTED@"), muted.name());
    stylesheet.replace(QStringLiteral("@ACCENT_HOVER@"), accentHover.name());
    stylesheet.replace(QStringLiteral("@ACCENT_PRESSED@"), accentPressed.name());
    stylesheet.replace(QStringLiteral("@ACCENT@"), accent.name());
    stylesheet.replace(QStringLiteral("@BORDER@"), border.name());
    stylesheet.replace(QStringLiteral("@SELECTION@"), selection.name());
    stylesheet.replace(QStringLiteral("@HOVER@"), hover.name());
    stylesheet.replace(QStringLiteral("@SCROLLBAR@"), scrollbar.name());
    stylesheet.replace(QStringLiteral("@SCROLLBAR_HOVER@"), scrollbarHover.name());
    stylesheet.replace(QStringLiteral("@SANS@"),
                       QStringLiteral("'%1'").arg(sansFamily));
    stylesheet.replace(QStringLiteral("@MONO@"),
                       QStringLiteral("'%1'").arg(monoFamily));
    stylesheet.replace(QStringLiteral("@SMALL_SIZE@"), smallSize);
    stylesheet.replace(QStringLiteral("@CODE_SIZE@"), codeSize);
    stylesheet.replace(QStringLiteral("@RADIUS@"), radius);
    stylesheet.replace(QStringLiteral("@BORDER_STRONG@"), borderStrong.name());
    stylesheet.replace(QStringLiteral("@BODY_SIZE@"), bodySize);
    stylesheet.replace(QStringLiteral("@CODE_BG@"), codeBackground.name());
    stylesheet.replace(QStringLiteral("@CODE_TEXT@"), codeText.name());
    qApp->setStyleSheet(stylesheet);

    QFont editorFont(monoFamily);
    QString editorSize = codeSize;
    editorSize.remove(QStringLiteral("pt"), Qt::CaseInsensitive);
    bool sizeOk = false;
    const int editorPointSize = editorSize.toInt(&sizeOk);
    editorFont.setPointSize(sizeOk ? editorPointSize : 10);
    m_editor->setFont(editorFont);
    if (m_highlighter) {
        m_highlighter->setThemePalette(
            text, accent, muted, codeText, success, codeBackground);
    }
    if (m_htmlHighlighter) {
        m_htmlHighlighter->setThemePalette(
            text, accent, muted, codeText, success, codeBackground);
    }
    m_editor->setThemeColors(
        hover.alpha() == 0 ? raised : hover,
        muted,
        accent);
    if (m_background) {
        m_background->refreshFromTheme();
    }
    m_windowChrome->setDarkTheme(m_darkTheme);
    m_previewCoordinator->applyStyle(
        currentPreviewStyle(m_darkTheme));
    if (m_liveEditor) {
        m_liveEditor->setTheme(liveEditorTheme());
    }
    if (m_relationshipGraphWebActive
        && m_relationshipGraphWebView
        && m_relationshipGraphWidget) {
        m_relationshipGraphWebView->render(
            m_relationshipGraphWidget->snapshot(),
            m_relationshipGraphSourcePath,
            relationshipGraphTheme());
    }
    refreshActionIcons();
    m_previewStale = true;
    m_largePreviewPlaceholderShown = false;
    if (isPreviewVisible()
        && m_editor->document()->characterCount()
            <= kAutomaticPreviewCharacterLimit) {
        renderPreview();
    } else if (isPreviewVisible()) {
        if (m_previewCoordinator->backend() == MarkdownRenderer::Backend::WebEngine) {
            renderPreview();
        } else {
            showLargeDocumentPreviewHint();
        }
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
        it.key()->setIcon(themedIcon(it.value().first, it.value().second));
    }
    if (m_themeMenuButton) {
        m_themeMenuButton->setIcon(themedIcon(
            QStringLiteral("ic_fluent_paint_brush_20_regular"), 16));
    }
    if (m_renderModeMenuButton) {
        m_renderModeMenuButton->setIcon(themedIcon(
            QStringLiteral("ic_fluent_markdown_20_regular"), 16));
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
    updateViewModeMenuButton();
    m_conversationPanel->applyTheme();
    m_formatToolBar->refreshIcons();
    m_windowChrome->refreshIcons();
    if (m_notebookPanel) {
        refreshNotebookTree();
    }
    m_documentTabsController->refreshIcons();
    m_documentTabsController->refreshOpenDocuments();
}

void MarkdownEditorWindow::updateViewModeMenuButton()
{
    if (!m_viewModeMenuButton || !m_viewActions) {
        return;
    }
    QAction* action = nullptr;
    switch (m_layoutMode) {
    case LayoutMode::Edit:
        action = m_viewActions->editModeAction();
        break;
    case LayoutMode::Preview:
        action = m_viewActions->previewModeAction();
        break;
    case LayoutMode::Split:
        action = m_viewActions->splitModeAction();
        break;
    case LayoutMode::Live:
        action = m_viewActions->liveModeAction();
        break;
    }
    if (!action) {
        return;
    }
    m_viewModeMenuButton->setIcon(action->icon());
    m_viewModeMenuButton->setAccessibleName(
        tr("查看模式，当前：%1").arg(action->text()));
    m_viewModeMenuButton->setToolTip(
        tr("%1\n点击切换查看模式").arg(action->text()));
}

void MarkdownEditorWindow::updateWindowTitle()
{
    const int currentIndex =
        m_documentWorkspace->currentIndex();
    if (currentIndex < 0
        || currentIndex >= m_documentWorkspace->count()) {
        setWindowTitle(
            tr("Nebula Markdown Editor"));
        setWindowModified(false);
        return;
    }
    const QString title =
        m_documentWorkspace->at(currentIndex)->title;
    setWindowTitle(
        tr("%1[*] - Nebula Markdown Editor")
            .arg(title));
    setWindowModified(m_documentWorkspace->currentDirty());
}

void MarkdownEditorWindow::updateDocumentStatus()
{
    const DocumentTab* activeTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    if (!activeTab) {
        m_documentLabel->setText(
            tr("没有打开的编辑器"));
        return;
    }
    if (activeTab
        && activeTab->type == DocumentTabType::RelationshipGraph
        && m_relationshipGraphWidget) {
        const auto snapshot = m_relationshipGraphWidget->snapshot();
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
            tr("AI 扩展 · %1 Skills · %2 已启用")
                .arg(m_skillRuntime->skills().size())
                .arg(m_skillRuntime->enabledSkills().size()));
        return;
    }
    if (activeTab
        && DocumentTypes::isReadOnlyFile(activeTab->type)) {
        m_documentLabel->setText(
            tr("%1 · 只读")
                .arg(DocumentTypes::label(activeTab->type)));
        return;
    }
    const int characterCount =
        qMax(0, m_editor->document()->characterCount() - 1);
    m_documentLabel->setText(
        tr("%1 字符 · %2 行")
            .arg(characterCount)
            .arg(m_editor->blockCount()));
}

void MarkdownEditorWindow::updateCursorStatus()
{
    const DocumentTab* activeTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    if (!activeTab) {
        m_cursorLabel->hide();
        return;
    }
    if (activeTab
        && (activeTab->type == DocumentTabType::RelationshipGraph
            || activeTab->type == DocumentTabType::AiExtensions)) {
        m_cursorLabel->setVisible(false);
        return;
    }
    if (activeTab
        && DocumentTypes::isReadOnlyFile(activeTab->type)) {
        m_cursorLabel->setText(tr("只读预览"));
        return;
    }
    m_cursorLabel->setText(
        tr("第 %1 行，第 %2 列")
            .arg(m_editor->currentLineNumber())
            .arg(m_editor->currentColumnNumber()));
}

void MarkdownEditorWindow::setRendererStatus(
    const QString& description, const QString& tooltip)
{
    if (!m_renderModeMenuButton) {
        return;
    }
    const QString current =
        description.trimmed().isEmpty()
        ? tr("渲染模式") : description;
    const QString detail =
        tooltip.trimmed().isEmpty() ? current : tooltip;
    m_renderModeMenuButton->setAccessibleName(
        tr("渲染模式，当前：%1").arg(current));
    m_renderModeMenuButton->setAccessibleDescription(
        tr("%1。点击可切换渲染模式。").arg(detail));
    m_renderModeMenuButton->setToolTip(
        tr("%1\n点击切换渲染模式").arg(detail));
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
                statusBar()->showMessage(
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

void MarkdownEditorWindow::exportMermaidSvg(
    const QString& svg, const QString& suggestedName)
{
    if (svg.trimmed().isEmpty()) {
        return;
    }
    QString directory = m_documentWorkspace->currentFilePath().isEmpty()
        ? QStandardPaths::writableLocation(
              QStandardPaths::DocumentsLocation)
        : QFileInfo(m_documentWorkspace->currentFilePath()).absolutePath();
    if (directory.isEmpty()) {
        directory = QDir::homePath();
    }
    QString fileName = QFileInfo(suggestedName).fileName();
    if (fileName.isEmpty()) {
        fileName = QStringLiteral("mermaid-diagram.svg");
    }
    if (QFileInfo(fileName).suffix().isEmpty()) {
        fileName += QStringLiteral(".svg");
    }
    const QString path = QFileDialog::getSaveFileName(
        this, tr("导出 Mermaid 图表"),
        QDir(directory).filePath(fileName),
        tr("SVG 图片 (*.svg)"));
    if (path.isEmpty()) {
        return;
    }
    m_exportService->exportMermaidSvg(svg, path);
}

QString MarkdownEditorWindow::exportFilePath(
    const QString& suffix) const
{
    return MarkdownExportService::exportFilePath(
        m_documentWorkspace->currentFilePath(), suffix);
}

void MarkdownEditorWindow::exportHtml()
{
    QString path = QFileDialog::getSaveFileName(
        this, tr("导出 HTML"),
        exportFilePath(QStringLiteral("html")),
        tr("HTML 文件 (*.html);;所有文件 (*)"));
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += QStringLiteral(".html");
    }
    exportCurrentDocumentToHtml(path);
}

bool MarkdownEditorWindow::exportCurrentDocumentToHtml(
    const QString& path)
{
    if (path.isEmpty()) {
        return false;
    }
    return m_exportService->exportHtml(
        m_editor->toPlainText(), renderOptions(), path,
        themeColor(QStringLiteral("appSurface"), "#181D24"));
}

bool MarkdownEditorWindow::exportCurrentDocumentToPdf(
    const QString& path)
{
    if (path.isEmpty()) {
        return false;
    }
    return m_exportService->exportPdf(
        m_editor->toPlainText(), renderOptions(), path,
        themeColor(QStringLiteral("appSurface"), "#181D24"));
}

void MarkdownEditorWindow::exportPdf()
{
    QString path = QFileDialog::getSaveFileName(
        this, tr("导出 PDF"),
        exportFilePath(QStringLiteral("pdf")),
        tr("PDF 文件 (*.pdf);;所有文件 (*)"));
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += QStringLiteral(".pdf");
    }
    exportCurrentDocumentToPdf(path);
}
void MarkdownEditorWindow::updateHeadingOutline()
{
    m_largeOutlinePlaceholderShown = false;
    const DocumentTab* activeTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    const QVector<MarkdownOutline::Entry> entries =
        activeTab && activeTab->type == DocumentTabType::Markdown
        ? MarkdownOutline::parse(
              m_editor->toPlainText(), tr("未命名标题"))
        : QVector<MarkdownOutline::Entry>();

    bool unchanged = entries.size() == m_outlineEntries.size();
    for (int index = 0; unchanged && index < entries.size(); ++index) {
        unchanged = entries.at(index) == m_outlineEntries.at(index);
    }
    if (unchanged && !m_outlineNeedsRefresh) {
        return;
    }
    m_outlineNeedsRefresh = false;
    m_outlineEntries = entries;
    if (!m_outlineTree) {
        return;
    }

    const QSignalBlocker blocker(m_outlineTree);
    m_outlineTree->clear();
    QVector<QPair<int, QTreeWidgetItem*>> parents;
    for (const MarkdownOutline::Entry& entry : m_outlineEntries) {
        while (!parents.isEmpty()
               && parents.last().first >= entry.level) {
            parents.removeLast();
        }
        auto* item = new QTreeWidgetItem;
        item->setText(0, entry.text);
        item->setData(0, kHeadingLineRole, entry.line);
        item->setData(0, kHeadingIndexRole, entry.index);
        item->setData(0, kHeadingLevelRole, entry.level);
        item->setToolTip(
            0, tr("%1\n第 %2 行").arg(entry.text).arg(entry.line + 1));
        if (parents.isEmpty()) {
            m_outlineTree->addTopLevelItem(item);
        } else {
            parents.last().second->addChild(item);
        }
        item->setExpanded(true);
        parents.append({entry.level, item});
    }
    if (m_outlineEntries.isEmpty()) {
        auto* empty = new QTreeWidgetItem(m_outlineTree);
        empty->setText(
            0,
            activeTab && activeTab->type == DocumentTabType::Markdown
                ? tr("当前文档没有标题")
                : tr("当前文档类型不提供 Markdown 大纲"));
        empty->setFlags(Qt::NoItemFlags);
    }
    m_outlineTree->expandAll();
}

void MarkdownEditorWindow::jumpToHeading(QTreeWidgetItem* item)
{
    if (!item || !item->data(0, kHeadingIndexRole).isValid()) {
        return;
    }
    const int line = item->data(0, kHeadingLineRole).toInt();
    const int headingIndex = item->data(0, kHeadingIndexRole).toInt();
    const QString heading = item->text(0);

    const QTextBlock block = m_editor->document()->findBlockByNumber(line);
    if (block.isValid()) {
        QTextCursor cursor(block);
        cursor.movePosition(QTextCursor::StartOfBlock);
        m_editor->setTextCursor(cursor);
        m_editor->centerCursor();
        m_editor->setFocus();
    }
    jumpPreviewToHeading(headingIndex, heading);
    statusBar()->showMessage(
        tr("已定位到：%1").arg(heading), 1800);
}

void MarkdownEditorWindow::jumpPreviewToHeading(
    int headingIndex, const QString& title)
{
    QStringList headings;
    headings.reserve(m_outlineEntries.size());
    for (const MarkdownOutline::Entry& entry : m_outlineEntries) {
        headings.append(entry.text);
    }
    m_previewCoordinator->scrollToHeading(
        headingIndex, title, headings);
}
void MarkdownEditorWindow::syncPreviewScrollFromEditor()
{
    if (!m_editor) {
        return;
    }
    QScrollBar* editorScrollBar = m_editor->verticalScrollBar();
    const int maximum = editorScrollBar->maximum();
    const qreal ratio = maximum > 0
        ? qBound(
              0.0,
              static_cast<qreal>(editorScrollBar->value()) / maximum,
              1.0)
        : 0.0;
    m_previewCoordinator->setScrollRatio(ratio);
}

void MarkdownEditorWindow::syncLiveEditorFromSource()
{
    if (!m_liveEditor) {
        return;
    }
    const DocumentTab* activeTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    if (!activeTab
        || activeTab->type != DocumentTabType::Markdown) {
        return;
    }
    m_liveEditor->setDocument(
        QString::number(activeTab->id),
        m_editor->toPlainText(),
        renderOptions().baseUrl,
        liveEditorTheme());
    if (m_liveEditor->isReady()) {
        m_liveEditor->focus();
    }
}

void MarkdownEditorWindow::handleLiveEditorText(
    const QString& stateId, const QString& text)
{
    if (m_switchingDocument) {
        return;
    }
    int tabIndex = -1;
    for (int index = 0;
         index < m_documentWorkspace->count(); ++index) {
        if (QString::number(
                m_documentWorkspace->at(index)->id) == stateId) {
            tabIndex = index;
            break;
        }
    }
    DocumentTab* tab = m_documentWorkspace->at(tabIndex);
    if (!tab || tab->type != DocumentTabType::Markdown
        || !tab->document
        || tab->document->toPlainText() == text) {
        return;
    }

    const QSignalBlocker editorBlocker(m_editor);
    const QSignalBlocker documentBlocker(tab->document);
    tab->document->setPlainText(text);
    tab->dirty = true;
    tab->cursorPosition = text.size();
    if (tabIndex == m_documentWorkspace->currentIndex()) {
        m_documentWorkspace->setCurrentDirty(true);
        m_previewStale = true;
        m_outlineNeedsRefresh = true;
        updateWindowTitle();
        updateDocumentStatus();
    }
    m_documentTabsController->updateTab(
        tabIndex);
    if (tabIndex == m_documentWorkspace->currentIndex()
        && m_outlineDock && m_outlineDock->isVisible()
        && m_outlineTimer) {
        m_outlineTimer->start(350);
    }
}

QJsonObject MarkdownEditorWindow::liveEditorTheme() const
{
    DesignThemeManager* theme =
        DesignThemeManager::instance();
    QJsonObject result;
    result.insert(QStringLiteral("darkTheme"), m_darkTheme);
    const QColor liveBackground = themeColor(
        QStringLiteral("appInput"), "#111820");
    result.insert(
        QStringLiteral("background"),
        theme->hasBackgroundImage()
            ? rgbaColor(
                  liveBackground,
                  qBound(72, qRound(theme->panelOpacity() * 2.55), 235))
            : liveBackground.name());
    result.insert(
        QStringLiteral("backgroundImage"),
        themeBackgroundImageUrl(theme->backgroundImagePath()));
    result.insert(
        QStringLiteral("backgroundImageOpacity"),
        theme->backgroundImageOpacity() / 100.0);
    result.insert(
        QStringLiteral("backgroundBase"),
        themeColor(
            QStringLiteral("appBackground"), "#0F1217").name());
    result.insert(
        QStringLiteral("surface"),
        themeColor(QStringLiteral("appSurface"), "#181D24").name());
    result.insert(
        QStringLiteral("text"),
        themeColor(QStringLiteral("appText"), "#E8EDF5").name());
    result.insert(
        QStringLiteral("muted"),
        themeColor(QStringLiteral("appTextMuted"), "#9AA7B8").name());
    result.insert(
        QStringLiteral("accent"),
        themeColor(QStringLiteral("appAccent"), "#84B4FF").name());
    result.insert(
        QStringLiteral("selection"),
        themeColor(QStringLiteral("appSelection"), "#29445F").name());
    result.insert(
        QStringLiteral("border"),
        themeColor(QStringLiteral("appBorder"), "#344052").name());
    result.insert(
        QStringLiteral("codeSurface"),
        themeColor(QStringLiteral("appCodeSurface"), "#111827").name());
    result.insert(
        QStringLiteral("codeText"),
        themeColor(QStringLiteral("appCodeText"), "#D19A66").name());
    result.insert(
        QStringLiteral("scrollbar"),
        themeColor(
            QStringLiteral("appScrollbar"),
            themeColor(QStringLiteral("appBorder"), "#344052")).name());
    result.insert(
        QStringLiteral("scrollbarHover"),
        themeColor(
            QStringLiteral("appScrollbarHover"),
            themeColor(QStringLiteral("appAccent"), "#84B4FF")).name());
    result.insert(
        QStringLiteral("sansFamily"),
        theme->stringValue(
            QStringLiteral("typography.familySans"),
            QStringLiteral("Microsoft YaHei UI")));
    result.insert(
        QStringLiteral("monoFamily"),
        theme->stringValue(
            QStringLiteral("typography.familyMono"),
            QStringLiteral("Consolas")));
    result.insert(
        QStringLiteral("bodySize"),
        theme->stringValue(
            QStringLiteral("typography.sizeBody"),
            QStringLiteral("10pt")));
    return result;
}

void MarkdownEditorWindow::renderPreview()
{
    m_renderTimer->stop();
    m_largePreviewPlaceholderShown = false;
    if (m_outlineNeedsRefresh && m_outlineDock
        && m_outlineDock->isVisible()) {
        m_outlineTimer->start(0);
    }
    if (!isPreviewVisible()) {
        m_previewStale = true;
        return;
    }
    const DocumentTab* activeTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    if (!activeTab) {
        m_previewStale = true;
        return;
    }
    const QString markdown = activeTab->document
        ? activeTab->document->toPlainText()
        : m_editor->toPlainText();
    const DocumentTabType activeType =
        activeTab ? activeTab->type : DocumentTabType::Markdown;
    PreviewContentType previewType =
        PreviewContentType::Markdown;
    if (activeType == DocumentTabType::Html) {
        previewType = PreviewContentType::Html;
    } else if (activeType == DocumentTabType::Pdf) {
        previewType = PreviewContentType::Pdf;
    } else if (activeType == DocumentTabType::Image) {
        previewType = PreviewContentType::Image;
    } else if (activeType == DocumentTabType::Video) {
        previewType = PreviewContentType::Video;
    } else if (DocumentTypes::isStructuredSource(activeType)) {
        previewType = PreviewContentType::StructuredSource;
    } else if (activeType == DocumentTabType::Text) {
        previewType = PreviewContentType::Text;
    }
    if (DocumentTypes::isStructuredSource(activeType)) {
        const StructuredSourceAnalysis analysis =
            StructuredSourceFormatter::analyze(
                activeType, markdown);
        const bool json = DocumentTypes::isJson(activeType);
        m_previewCoordinator->renderStructuredSource(
            analysis.preview,
            json ? QStringLiteral("json")
                 : QStringLiteral("xml"),
            analysis.diagnostic,
            analysis.valid,
            currentPreviewStyle(m_darkTheme));
        m_previewStale = false;
        setRendererStatus(
            tr("%1 · %2")
                .arg(
                    json ? QStringLiteral("JSON")
                         : QStringLiteral("XML"),
                    analysis.valid ? tr("有效")
                                   : tr("语法错误")),
            analysis.diagnostic);
        return;
    }
    if (activeType == DocumentTabType::Pdf) {
        m_previewCoordinator->renderPdf(
            QUrl::fromLocalFile(activeTab->filePath),
            currentPreviewStyle(m_darkTheme));
        m_previewStale = false;
        setRendererStatus(
            tr("PDF + WebEngine"),
            tr("当前后端：WebEngine 内置 PDF 查看器"));
        return;
    }
    if (activeType == DocumentTabType::Image) {
        m_previewCoordinator->renderImage(
            QUrl::fromLocalFile(activeTab->filePath),
            QFileInfo(activeTab->filePath).fileName(),
            currentPreviewStyle(m_darkTheme));
        m_previewStale = false;
        setRendererStatus(
            tr("图片查看器"),
            tr("当前后端：QML 图片查看器"));
        return;
    }
    if (activeType == DocumentTabType::Video) {
        m_previewCoordinator->renderVideo(
            QUrl::fromLocalFile(activeTab->filePath),
            QFileInfo(activeTab->filePath).fileName(),
            currentPreviewStyle(m_darkTheme));
        m_previewStale = false;
        setRendererStatus(
            tr("视频播放器"),
            tr("当前后端：Qt Multimedia"));
        return;
    }
    QScrollBar* editorScrollBar = m_editor->verticalScrollBar();
    const int maximum = editorScrollBar->maximum();
    const qreal scrollRatio = maximum > 0
        ? qBound(
              0.0,
              static_cast<qreal>(editorScrollBar->value()) / maximum,
              1.0)
        : 0.0;
    const QString previewMarkdown =
        previewType == PreviewContentType::Markdown
        ? Nebula::RelationshipGraph::WikiLink::
              renderAsMarkdownLinks(markdown)
        : markdown;
    m_previewCoordinator->render(
        previewMarkdown, renderOptions(),
        currentPreviewStyle(m_darkTheme), scrollRatio,
        previewType);
    m_previewStale = false;

    QString backendName;
    if (activeType == DocumentTabType::Html) {
        backendName = tr("HTML + WebEngine");
    } else if (activeType == DocumentTabType::Text) {
        backendName = tr("纯文本");
    } else {
        switch (m_previewCoordinator->backend()) {
        case MarkdownRenderer::Backend::QtMarkdown:
            backendName = tr("Qt 原生");
            break;
        case MarkdownRenderer::Backend::WebEngine:
            backendName =
                m_previewCoordinator->isFastMode()
                ? tr("md4c + WebEngine（快速）")
                : tr("md4c + WebEngine");
            break;
        case MarkdownRenderer::Backend::QmlNative:
            backendName = tr("QML 增强");
            break;
        case MarkdownRenderer::Backend::Md4c:
        default:
            backendName = tr("md4c + Qt");
            break;
        }
    }
    setRendererStatus(
        activeType == DocumentTabType::Markdown
            ? tr("Markdown: %1").arg(backendName)
            : backendName,
        tr("当前后端：%1").arg(backendName));
}
void MarkdownEditorWindow::applyRenderBackend(
    MarkdownRenderer::Backend backend)
{
    const DocumentTab* activeTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    const bool webDocument =
        activeTab
        && DocumentTypes::usesWebEngineBrowser(activeTab->type);
    m_previewCoordinator->setBackend(backend);
    MarkdownRenderer::setActiveBackend(backend);
    if (backend != MarkdownRenderer::Backend::WebEngine
        && !webDocument) {
        m_previewCoordinator->showDevTools(false);
        if (m_devToolsAction) {
            const QSignalBlocker blocker(m_devToolsAction);
            m_devToolsAction->setChecked(false);
        }
    }

    m_viewActions->setRenderBackend(static_cast<int>(backend));
    m_previewStale = true;
    if (isPreviewVisible()) {
        renderPreview();
    }
}

void MarkdownEditorWindow::toggleWebEngineDevTools()
{
    const DocumentTab* activeTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    const bool webDocument =
        activeTab
        && DocumentTypes::usesWebEngineBrowser(activeTab->type);
    const bool markdownWebDocument =
        activeTab && activeTab->type == DocumentTabType::Markdown
        && m_previewCoordinator->backend()
            == MarkdownRenderer::Backend::WebEngine;
    if (!webDocument && !markdownWebDocument) {
        if (m_devToolsAction) {
            const QSignalBlocker blocker(m_devToolsAction);
            m_devToolsAction->setChecked(false);
        }
        statusBar()->showMessage(
            activeTab && activeTab->type == DocumentTabType::Markdown
                ? tr("请先切换到“md4c + WebEngine”渲染模式，"
                     "再按 F12 打开开发者工具。")
                : tr("当前文档类型不支持 WebEngine 开发者工具。"),
            3000);
        return;
    }
    const bool show =
        m_devToolsAction && m_devToolsAction->isChecked();
    m_previewCoordinator->showDevTools(show);
    if (show) {
        statusBar()->showMessage(
            tr("已在预览区下方显示 WebEngine 开发者工具"), 2500);
    } else {
        statusBar()->showMessage(
            tr("已隐藏 WebEngine 开发者工具"), 2000);
    }
}

MarkdownRenderer::RenderOptions MarkdownEditorWindow::renderOptions() const
{
    MarkdownRenderer::RenderOptions options;
    options.imagePolicy = MarkdownRenderer::ImagePolicy::AllowLocalFiles;
    const QFileInfo sourceFile(m_documentWorkspace->currentFilePath());
    const QString baseDirectory = sourceFile.absolutePath().isEmpty()
        ? QCoreApplication::applicationDirPath()
        : sourceFile.absolutePath();
    options.baseUrl = QUrl::fromLocalFile(
        QDir(baseDirectory).absolutePath() + QLatin1Char('/'));
    return options;
}

void MarkdownEditorWindow::newDocument()
{
    if (qApp->property(
            "nebula.markdownEditor.nonInteractiveNewDocument").toBool()) {
        addDocumentTab(QString(), QString());
        m_editor->setFocus();
        statusBar()->showMessage(tr("已新建标签页"), 2000);
        return;
    }

    QString name;
    DocumentTabType type = DocumentTabType::Markdown;
    if (!NewNoteDialog::getNoteInfo(
            this, &name, &type, tr("未命名"))) {
        return;
    }
    const QString title =
        QFileInfo(name).completeBaseName();
    addDocumentTab(
        DocumentTypes::defaultContent(type, title),
        QString(), name, true, type);
    m_editor->setFocus();
    statusBar()->showMessage(
        tr("已新建%1").arg(DocumentTypes::label(type)), 2000);
}

bool MarkdownEditorWindow::saveDocument()
{
    if (m_documentWorkspace->currentFilePath().isEmpty()) {
        return saveDocumentAs();
    }
    return writeDocument(m_documentWorkspace->currentFilePath());
}

bool MarkdownEditorWindow::saveDocumentAs()
{
    const DocumentTab* activeTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    const DocumentTabType type = activeTab
        ? activeTab->type : DocumentTabType::Markdown;
    const QString extension = DocumentTypes::extension(type);
    QString suggested = m_documentWorkspace->currentFilePath();
    if (suggested.isEmpty()) {
        const QString documents = QFileInfo(
            QStandardPaths::writableLocation(
                QStandardPaths::DocumentsLocation)).absoluteFilePath();
        suggested = documents + QStringLiteral("/未命名")
            + extension;
    }

    QString filePath = QFileDialog::getSaveFileName(
        this,
        tr("保存%1").arg(DocumentTypes::label(type)),
        suggested,
        tr("%1 (*%2);;%3")
            .arg(DocumentTypes::label(type), extension,
                 DocumentTypes::fileFilter()));
    if (filePath.isEmpty()) {
        return false;
    }
    if (QFileInfo(filePath).suffix().isEmpty()) {
        filePath += extension;
    }
    return writeDocument(filePath);
}

bool MarkdownEditorWindow::writeDocument(const QString& filePath)
{
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(
            this,
            tr("无法保存文件"),
            tr("文件无法写入：\n%1\n\n%2")
                .arg(QFileInfo(filePath).absoluteFilePath(), file.errorString()));
        return false;
    }

    QTextStream stream(&file);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    stream.setCodec("UTF-8");
#else
    stream.setEncoding(QStringConverter::Utf8);
#endif
    stream << m_editor->toPlainText();
    stream.flush();
    if (stream.status() != QTextStream::Ok || !file.commit()) {
        QMessageBox::warning(
            this, tr("保存失败"),
            tr("无法完成文件写入：%1").arg(file.errorString()));
        return false;
    }

    m_documentWorkspace->setCurrentFilePath(QFileInfo(filePath).absoluteFilePath());
    m_documentWorkspace->setCurrentSavedContent(m_editor->toPlainText());
    m_documentWorkspace->setCurrentDirty(false);
    if (m_documentWorkspace->currentIndex() >= 0) {
        DocumentTab* tab = m_documentWorkspace->at(m_documentWorkspace->currentIndex());
        tab->filePath = m_documentWorkspace->currentFilePath();
        tab->savedContent = m_documentWorkspace->currentSavedContent();
        tab->title = QFileInfo(filePath).fileName();
        tab->dirty = false;
        m_documentTabsController->updateTab(m_documentWorkspace->currentIndex());
    }
    updateWindowTitle();
    statusBar()->showMessage(
        tr("已保存 %1").arg(QFileInfo(filePath).fileName()), 3000);
    return true;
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
