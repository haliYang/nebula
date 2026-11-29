#include "MarkdownEditorWindow.h"

#include "MarkdownHighlighter.h"
#include "MarkdownTextEdit.h"
#include "HeadingTreeWidget.h"
#include "ThemeBackgroundWidget.h"

#include <nebula/conversation/ConversationStore.h>
#include <nebula/icons/IconCatalog.h>
#include <nebula/markdown/MarkdownRuntime.h>
#include <nebula/provider/ProviderRuntime.h>
#include <nebula/settings/widget/SettingsDialog.h>
#include <nebula/theme/widget/DesignThemeManager.h>
#include <nebula/theme/widget/Theme.h>

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QColor>
#include <QCloseEvent>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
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
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPageLayout>
#include <QPageSize>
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
#include <QStandardPaths>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTabBar>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextBrowser>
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
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineSettings>
#include <QWebEngineView>
#include <QQuickItem>
#include <QQuickTextDocument>
#include <QQuickWidget>
#include <QQmlContext>
#include <QResizeEvent>
#include <QSet>
#include <QShowEvent>
#include <QWindow>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <dwmapi.h>
#include <windows.h>
#endif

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
constexpr int kFastPreviewChunkCharacters = 65536;

bool isAtxHeading(const QString& line)
{
    int index = 0;
    while (index < line.size() && index < 3
           && line.at(index) == QLatin1Char(' ')) {
        ++index;
    }
    if (index >= line.size() || line.at(index) != QLatin1Char('#')) {
        return false;
    }
    int markers = 0;
    while (index < line.size() && line.at(index) == QLatin1Char('#')) {
        ++index;
        ++markers;
    }
    return markers >= 1 && markers <= 6
        && index < line.size()
        && line.at(index).isSpace();
}

QStringList splitMarkdownForFastPreview(
    const QString& markdown, int targetCharacters)
{
    QStringList chunks;
    QString current;
    current.reserve(qMax(targetCharacters * 2, 4096));
    int lineStart = 0;
    bool insideFence = false;
    QChar fenceCharacter;
    while (lineStart < markdown.size()) {
        int lineEnd = markdown.indexOf(QLatin1Char('\n'), lineStart);
        const bool hasNewline = lineEnd >= 0;
        if (!hasNewline) {
            lineEnd = markdown.size();
        }
        const QString line =
            markdown.mid(lineStart, lineEnd - lineStart);
        const QString trimmed = line.trimmed();
        const bool fenceLine =
            trimmed.startsWith(QStringLiteral("```"))
            || trimmed.startsWith(QStringLiteral("~~~"));
        if (!insideFence && current.size() >= targetCharacters
            && isAtxHeading(line)) {
            chunks.append(current);
            current.clear();
        }
        current += line;
        if (hasNewline) {
            current += QLatin1Char('\n');
        }
        if (fenceLine) {
            const QChar marker = trimmed.at(0);
            if (!insideFence) {
                insideFence = true;
                fenceCharacter = marker;
            } else if (marker == fenceCharacter) {
                insideFence = false;
            }
        }
        lineStart = lineEnd + (hasNewline ? 1 : 0);
    }
    if (!current.isEmpty()) {
        chunks.append(current);
    }
    return chunks;
}

QString fastPreviewSectionHtml(const QString& html, int index)
{
    return QStringLiteral(
        "<section class=\"nebula-preview-section\" "
        "data-nebula-section-index=\"%1\">%2</section>")
        .arg(index)
        .arg(html);
}

class ClosableListWidget;

class ClosableListDelegate final : public QStyledItemDelegate
{
public:
    explicit ClosableListDelegate(
        ClosableListWidget* list)
        : m_list(list)
    {
    }

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;

private:
    ClosableListWidget* m_list;
};

class ClosableListWidget final : public QListWidget
{
public:
    using CloseHandler = std::function<void(int)>;
    using ContextMenuHandler =
        std::function<void(int, const QPoint&)>;

    explicit ClosableListWidget(QWidget* parent = nullptr)
        : QListWidget(parent)
        , m_delegate(new ClosableListDelegate(this))
    {
        setMouseTracking(true);
        setContextMenuPolicy(Qt::CustomContextMenu);
        setItemDelegate(m_delegate);
        connect(this, &QWidget::customContextMenuRequested, this,
                [this](const QPoint& position) {
                    const int row = indexAt(position).row();
                    if (row >= 0 && m_contextMenuHandler) {
                        m_contextMenuHandler(row, mapToGlobal(position));
                    }
                });
    }

    void setCloseHandler(CloseHandler handler)
    {
        m_closeHandler = std::move(handler);
    }

    void setAlwaysShowClose(bool always)
    {
        m_alwaysShowClose = always;
        viewport()->update();
    }

    bool alwaysShowClose() const
    {
        return m_alwaysShowClose;
    }

    int hoveredRow() const
    {
        return m_hoveredRow;
    }

    void setCloseIcon(const QIcon& icon)
    {
        m_closeIcon = icon;
        viewport()->update();
    }

    const QIcon& closeIcon() const
    {
        return m_closeIcon;
    }

    bool hoveredCloseButton() const
    {
        return m_hoveredCloseButton;
    }

    void setContextMenuHandler(ContextMenuHandler handler)
    {
        m_contextMenuHandler = std::move(handler);
    }

    QRect closeButtonRect(const QRect& itemRect) const
    {
        const int size = 16;
        return QRect(itemRect.right() - size - 7,
                     itemRect.center().y() - size / 2,
                     size, size);
    }

protected:
    void mouseMoveEvent(QMouseEvent* event) override
    {
        const QModelIndex index = indexAt(event->pos());
        const int row = index.row();
        const bool overClose =
            index.isValid()
            && closeButtonRect(visualRect(index)).contains(event->pos());
        if (row != m_hoveredRow || overClose != m_hoveredCloseButton) {
            m_hoveredRow = row;
            m_hoveredCloseButton = overClose;
            viewport()->update();
        }
        QListWidget::mouseMoveEvent(event);
    }

    void leaveEvent(QEvent* event) override
    {
        if (m_hoveredRow >= 0 || m_hoveredCloseButton) {
            m_hoveredRow = -1;
            m_hoveredCloseButton = false;
            viewport()->update();
        }
        QListWidget::leaveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        const QModelIndex index = indexAt(event->pos());
        if (event->button() == Qt::LeftButton && index.isValid()
            && closeButtonRect(visualRect(index)).contains(event->pos())
            && m_closeHandler) {
            m_closeHandler(index.row());
            event->accept();
            return;
        }
        QListWidget::mouseReleaseEvent(event);
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        const QModelIndex index = indexAt(event->pos());
        if (event->button() == Qt::LeftButton && index.isValid()
            && closeButtonRect(visualRect(index)).contains(event->pos())) {
            event->accept();
            return;
        }
        if (event->button() == Qt::RightButton) {
            event->accept();
            return;
        }
        QListWidget::mousePressEvent(event);
    }

private:
    ClosableListDelegate* m_delegate;
    CloseHandler m_closeHandler;
    ContextMenuHandler m_contextMenuHandler;
    QIcon m_closeIcon;
    int m_hoveredRow = -1;
    bool m_alwaysShowClose = false;
    bool m_hoveredCloseButton = false;
};

void ClosableListDelegate::paint(
    QPainter* painter,
    const QStyleOptionViewItem& option,
    const QModelIndex& index) const
{
    QStyledItemDelegate::paint(painter, option, index);
    if (!m_list
        || (!m_list->alwaysShowClose()
            && index.row() != m_list->hoveredRow())) {
        return;
    }
    const QRect button = m_list->closeButtonRect(option.rect);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    if (m_list->hoveredCloseButton()) {
        QColor background = option.palette.color(QPalette::Highlight);
        background.setAlpha(165);
        painter->setPen(Qt::NoPen);
        painter->setBrush(background);
        painter->drawRoundedRect(button, 3, 3);
    }
    if (!m_list->closeIcon().isNull()) {
        m_list->closeIcon().paint(
            painter, button, Qt::AlignCenter, QIcon::Normal);
    } else {
        QPen pen(option.palette.color(QPalette::ButtonText), 1.2);
        pen.setCapStyle(Qt::RoundCap);
        painter->setPen(pen);
        const int inset = 5;
        painter->drawLine(button.topLeft() + QPoint(inset, inset),
                          button.bottomRight() - QPoint(inset, inset));
        painter->drawLine(button.topRight() + QPoint(-inset, inset),
                          button.bottomLeft() + QPoint(inset, -inset));
    }
    painter->restore();
}

class MarkdownPreviewBrowser final : public QTextBrowser
{
public:
    using QTextBrowser::QTextBrowser;

protected:
    QVariant loadResource(int type, const QUrl& name) override
    {
        if (type == QTextDocument::ImageResource && name.isLocalFile()) {
            QImage image(name.toLocalFile());
            if (!image.isNull()) {
                const int availableWidth = qMax(120, viewport()->width() - 72);
                if (image.width() > availableWidth) {
                    image = image.scaledToWidth(
                        availableWidth, Qt::SmoothTransformation);
                }
                return image;
            }
        }
        return QTextBrowser::loadResource(type, name);
    }
};

class SafeMarkdownWebPage final : public QWebEnginePage
{
public:
    using QWebEnginePage::QWebEnginePage;

protected:
    bool acceptNavigationRequest(
        const QUrl& url, NavigationType type, bool isMainFrame) override
    {
        Q_UNUSED(isMainFrame)
        if (type == NavigationTypeLinkClicked) {
            if (url.scheme() == QStringLiteral("http")
                || url.scheme() == QStringLiteral("https")) {
                QDesktopServices::openUrl(url);
            }
            return false;
        }
        return url.scheme() == QStringLiteral("about")
            || url.scheme() == QStringLiteral("data");
    }
};

class MarkdownWindowTitleBar final : public QToolBar
{
public:
    using QToolBar::QToolBar;

protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && !childAt(event->pos())) {
            if (QWindow* window = this->window()->windowHandle()) {
                window->startSystemMove();
                event->accept();
                return;
            }
        }
        QToolBar::mousePressEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && !childAt(event->pos())) {
            QWidget* topLevel = window();
            if (topLevel->isMaximized()) {
                topLevel->showNormal();
            } else {
                topLevel->showMaximized();
            }
            event->accept();
            return;
        }
        QToolBar::mouseDoubleClickEvent(event);
    }
};

class MarkdownWindowBorderOverlay final : public QWidget
{
public:
    explicit MarkdownWindowBorderOverlay(QWidget* parent = nullptr)
        : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event)
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(
            DesignThemeManager::instance()->color(
                QStringLiteral("appBorderStrong"),
                QColor(QStringLiteral("#D5D5D0"))),
            1.0));
        painter.drawRoundedRect(
            QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5),
            12, 12);
    }
};

const char kWelcomeDocument[] = R"MD(# 用 Markdown 记录想法

这是一个直接复用 `Nebula::MarkdownRuntime` 的独立示例。左侧输入 Markdown，右侧由可复用的渲染模块实时生成安全 HTML。

> 模块负责解析，示例只负责编辑器交互和显示适配。
>
> 预览区右上角可以切换 Qt 原生、md4c + Qt、WebEngine 和 QML 原生四种后端。

## 可以试用的格式

- **粗体**、*斜体*、~~删除线~~ 和 `行内代码`
- 任务列表：
  - [x] 打开示例工程
  - [ ] 写下第一条笔记
- 链接：[Qt 官网](https://www.qt.io)
- 图片：点击工具栏中的“图片”可以选择本地图片并插入

### 代码

```cpp {3-4}
#include <nebula/markdown/MarkdownRenderer.h>

const QString html =
    MarkdownRenderer::toHtml(markdown);
```

### 表格

| 能力 | 状态 | 说明 |
| --- | :---: | --- |
| GFM 解析 | 完成 | 表格、任务列表、删除线 |
| 安全 HTML | 完成 | 禁止原始 HTML，移除图片 |
| 动态插件 | 可选 | 缺失时自动回退到内置 md4c |

### 图表与提示

> [!TIP]
> WebEngine 预览中的代码块支持语言标签与一键复制，宽表格可以独立横向滚动。

```mermaid
flowchart LR
    Markdown --> md4c
    md4c --> WebEngine
    WebEngine --> Preview
```

> [!NOTE]
> 点击预览中的图片可以放大查看；按 `Esc` 或点击遮罩关闭。

图片可以在标题中声明图注和尺寸，例如：
`![示例图片](image.png "示例图注|320x180")`。

脚注也可以直接使用[^usage]。

[^usage]: 脚注支持跳转与返回，并在文档末尾自动汇总。

---

按 `Ctrl+B`、`Ctrl+I` 或 `Ctrl+K` 可以快速插入常用格式。
)MD";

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
constexpr int kNotebookTypeRole = Qt::UserRole + 10;
constexpr int kNotebookPathRole = Qt::UserRole + 11;

enum class NotebookNodeType {
    Notebook = 1,
    Folder = 2,
    Note = 3
};

bool isMarkdownFile(const QFileInfo& fileInfo)
{
    const QString suffix = fileInfo.suffix().toLower();
    return fileInfo.isFile()
        && (suffix == QStringLiteral("md")
            || suffix == QStringLiteral("markdown")
            || suffix == QStringLiteral("mdown"));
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
        if (isMarkdownFile(fileInfo)) {
            filePaths.append(fileInfo.absoluteFilePath());
        }
    }
    return filePaths;
}

QString inlineKaTeXStylesheet(QString html)
{
    static const QRegularExpression stylesheetLink(
        QStringLiteral("<link[^>]+katex\\.min\\.css[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    QFile stylesheet(QStringLiteral(":/webvendor/katex/katex.min.css"));
    if (!stylesheet.open(QIODevice::ReadOnly)) {
        return html;
    }
    QString css = QString::fromUtf8(stylesheet.readAll());
    QDirIterator fonts(
        QStringLiteral(":/webvendor/katex/fonts"),
        QDir::Files);
    while (fonts.hasNext()) {
        const QString path = fonts.next();
        QFile font(path);
        if (!font.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QFileInfo information(path);
        const QString data = QStringLiteral(
            "url(data:font/woff2;base64,%1)")
            .arg(QString::fromLatin1(
                font.readAll().toBase64(QByteArray::Base64Encoding)));
        css.replace(
            QStringLiteral("url(fonts/%1)").arg(information.fileName()),
            data);
    }
    return html.replace(
        stylesheetLink,
        QStringLiteral("<style>%1</style>").arg(css));
}

QString inlineLocalImages(QString html)
{
    static const QRegularExpression imageTag(
        QStringLiteral("<img\\b[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression sourceAttribute(
        QStringLiteral("\\bsrc\\s*=\\s*(['\"])(.*?)\\1"),
        QRegularExpression::CaseInsensitiveOption);
    static const QHash<QString, QString> mimeTypes = {
        {QStringLiteral("bmp"), QStringLiteral("image/bmp")},
        {QStringLiteral("gif"), QStringLiteral("image/gif")},
        {QStringLiteral("ico"), QStringLiteral("image/x-icon")},
        {QStringLiteral("jpeg"), QStringLiteral("image/jpeg")},
        {QStringLiteral("jpg"), QStringLiteral("image/jpeg")},
        {QStringLiteral("png"), QStringLiteral("image/png")},
        {QStringLiteral("svg"), QStringLiteral("image/svg+xml")},
        {QStringLiteral("webp"), QStringLiteral("image/webp")}
    };

    QString result;
    int cursor = 0;
    auto matches = imageTag.globalMatch(html);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        result += html.mid(cursor, match.capturedStart() - cursor);
        cursor = match.capturedEnd();
        const QRegularExpressionMatch source =
            sourceAttribute.match(match.captured());
        if (!source.hasMatch()) {
            result += match.captured();
            continue;
        }
        const QUrl url(QUrl::fromPercentEncoding(
            source.captured(2).toUtf8()));
        if (!url.isLocalFile()) {
            result += match.captured();
            continue;
        }
        const QFileInfo information(url.toLocalFile());
        QFile image(information.absoluteFilePath());
        const QString mime =
            mimeTypes.value(information.suffix().toLower());
        if (mime.isEmpty() || !image.open(QIODevice::ReadOnly)) {
            result += match.captured();
            continue;
        }
        const QByteArray bytes = image.readAll();
        if (bytes.isEmpty() || bytes.size() > 32 * 1024 * 1024) {
            result += match.captured();
            continue;
        }
        QString tag = match.captured();
        tag.replace(
            source.captured(),
            QStringLiteral("src=\"data:%1;base64,%2\"")
                .arg(mime, QString::fromLatin1(
                    bytes.toBase64(QByteArray::Base64Encoding))));
        result += tag;
    }
    result += html.mid(cursor);
    return result;
}

QString defaultAiSystemPrompt()
{
    return QStringLiteral(
        "你是 Nebula，一位严谨、务实的编程助手。"
        "回答时优先给出可执行的方案，清楚说明假设、取舍和验证方式。"
        "涉及代码时使用 Markdown 围栏代码块，并尽量给出完整、可运行的片段。"
        "如果信息不足，先指出缺少的关键上下文，再给出最合理的推进方式。");
}

AppConfig loadSharedAiConfig()
{
    QSettings settings(QStringLiteral("Nebula"), QStringLiteral("Nebula Chat"));
    settings.beginGroup(QStringLiteral("api"));
    AppConfig config;
    config.provider = settings.value(
        QStringLiteral("provider"), QStringLiteral("deepseek")).toString();
    const QString providerOverride =
        qEnvironmentVariable("NEBULA_AI_PROVIDER").trimmed();
    if (!providerOverride.isEmpty()) {
        config.provider = providerOverride;
    }
    const QUrl defaultEndpoint =
        config.provider == QStringLiteral("ollama")
        ? QUrl(QStringLiteral(
                   "http://localhost:11434/v1/chat/completions"))
        : (config.provider == QStringLiteral("custom")
               ? QUrl()
               : QUrl(QStringLiteral(
                          "https://api.deepseek.com/chat/completions")));
    config.endpoint = QUrl(settings.value(
        QStringLiteral("endpoint"), defaultEndpoint.toString()).toString());
    const QString endpointOverride =
        qEnvironmentVariable("NEBULA_AI_ENDPOINT").trimmed();
    if (!endpointOverride.isEmpty()) {
        config.endpoint = QUrl(endpointOverride);
    }
    if (!config.endpoint.isValid() || config.endpoint.isEmpty()) {
        config.endpoint = defaultEndpoint;
    }
    const QString defaultModel =
        config.provider == QStringLiteral("ollama")
        ? QStringLiteral("gpt-oss:20b")
        : (config.provider == QStringLiteral("custom")
               ? QStringLiteral("gpt-4.1-mini")
               : QStringLiteral("deepseek-chat"));
    config.model = settings.value(
        QStringLiteral("model"), defaultModel).toString();
    const QString modelOverride =
        qEnvironmentVariable("NEBULA_AI_MODEL").trimmed();
    if (!modelOverride.isEmpty()) {
        config.model = modelOverride;
    }
    config.apiKey =
        settings.value(QStringLiteral("apiKey")).toString().trimmed();
    const QString apiKeyOverride =
        qEnvironmentVariable("NEBULA_AI_API_KEY").trimmed();
    if (!apiKeyOverride.isEmpty()) {
        config.apiKey = apiKeyOverride;
    }
    config.systemPrompt = settings.value(
        QStringLiteral("systemPrompt"), defaultAiSystemPrompt()).toString();
    config.markdownRenderer = settings.value(
        QStringLiteral("markdownRenderer"),
        QStringLiteral("webengine")).toString();
    config.stream = settings.value(QStringLiteral("stream"), true).toBool();
    config.rememberApiKey = settings.value(
        QStringLiteral("rememberApiKey"), false).toBool();
    config.temperature = settings.value(
        QStringLiteral("temperature"), 0.7).toDouble();
    config.maxTokens =
        settings.value(QStringLiteral("maxTokens"), 4096).toInt();
    settings.endGroup();
    return config;
}

void saveSharedAiConfig(const AppConfig& config)
{
    QSettings settings(QStringLiteral("Nebula"), QStringLiteral("Nebula Chat"));
    settings.beginGroup(QStringLiteral("api"));
    settings.setValue(QStringLiteral("provider"), config.provider);
    settings.setValue(QStringLiteral("endpoint"), config.endpoint.toString());
    settings.setValue(QStringLiteral("model"), config.model);
    settings.setValue(QStringLiteral("systemPrompt"), config.systemPrompt);
    settings.setValue(
        QStringLiteral("markdownRenderer"), config.markdownRenderer);
    settings.setValue(QStringLiteral("stream"), config.stream);
    settings.setValue(
        QStringLiteral("rememberApiKey"), config.rememberApiKey);
    settings.setValue(QStringLiteral("temperature"), config.temperature);
    settings.setValue(QStringLiteral("maxTokens"), config.maxTokens);
    if (config.rememberApiKey) {
        settings.setValue(QStringLiteral("apiKey"), config.apiKey);
    } else {
        settings.remove(QStringLiteral("apiKey"));
    }
    settings.endGroup();
    settings.sync();
}

QString sharedAiConversationPath()
{
    const QString overridePath =
        qEnvironmentVariable("NEBULA_MARKDOWN_AI_CONVERSATIONS_FILE").trimmed();
    if (!overridePath.isEmpty()) {
        return overridePath;
    }
    const QString currentAppData = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    return QDir(QFileInfo(currentAppData).absolutePath())
        .filePath(QStringLiteral("Nebula Chat/conversations.json"));
}

Qt::CaseSensitivity pathCaseSensitivity()
{
#ifdef Q_OS_WIN
    return Qt::CaseInsensitive;
#else
    return Qt::CaseSensitive;
#endif
}

QString normalizedPath(const QString& path)
{
    if (path.isEmpty()) {
        return QString();
    }
    return QDir::cleanPath(
        QDir::fromNativeSeparators(QFileInfo(path).absoluteFilePath()));
}

bool pathsEqual(const QString& left, const QString& right)
{
    return QString::compare(
               normalizedPath(left), normalizedPath(right),
               pathCaseSensitivity()) == 0;
}

bool pathIsEqualOrChild(const QString& path, const QString& parentPath)
{
    const QString normalizedCandidate = normalizedPath(path);
    const QString normalizedParent = normalizedPath(parentPath);
    if (normalizedCandidate.isEmpty() || normalizedParent.isEmpty()) {
        return false;
    }
    if (QString::compare(
            normalizedCandidate, normalizedParent,
            pathCaseSensitivity()) == 0) {
        return true;
    }
    const QString prefix = normalizedParent.endsWith(QLatin1Char('/'))
        ? normalizedParent : normalizedParent + QLatin1Char('/');
    return normalizedCandidate.startsWith(prefix, pathCaseSensitivity());
}

QString plainHeadingText(QString text)
{
    static const QRegularExpression link(
        QStringLiteral("!?\\[([^\\]]*)\\]\\([^\\)]*\\)"));
    static const QRegularExpression decoration(
        QStringLiteral("(\\*\\*|__|~~|`)"));
    text.replace(link, QStringLiteral("\\1"));
    text.remove(decoration);
    text.replace(QLatin1Char('*'), QString());
    text.replace(QLatin1Char('_'), QString());
    return text.simplified();
}

QString stripLineMarker(QString text)
{
    static const QRegularExpression marker(
        QStringLiteral(
            "^\\s{0,3}(?:#{1,6}\\s+"
            "|>\\s?"
            "|[-*+]\\s+(?:\\[[ xX]\\]\\s+)?"
            "|\\d+\\.\\s+)"));
    text.remove(marker);
    return text;
}

bool selectionEndsAtBlockStart(const QTextCursor& cursor)
{
    return cursor.hasSelection()
        && cursor.selectionEnd() > cursor.selectionStart()
        && cursor.document()->findBlock(cursor.selectionEnd()).position()
            == cursor.selectionEnd();
}

QString safeNotebookEntryName(QString value)
{
    value = value.trimmed();
    value.replace(QRegularExpression(
        QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1F]")),
        QStringLiteral("_"));
    while (value.endsWith(QLatin1Char('.'))
           || value.endsWith(QLatin1Char(' '))) {
        value.chop(1);
    }
    return value;
}
}

void MarkdownPreviewBridge::copyCode(const QString& text)
{
    QApplication::clipboard()->setText(text);
}

MarkdownEditorWindow::MarkdownEditorWindow(QWidget* parent)
    : QMainWindow(parent)
    , m_runtime(new MarkdownRuntime(QCoreApplication::applicationDirPath(), this))
    , m_aiClient(new ProviderRuntime(
          QCoreApplication::applicationDirPath(), this))
    , m_aiStore(new ConversationStore(sharedAiConversationPath()))
    , m_renderTimer(new QTimer(this))
    , m_outlineTimer(new QTimer(this))
    , m_scrollSyncTimer(new QTimer(this))
    , m_aiTranscriptTimer(new QTimer(this))
{
    m_aiConfig = loadSharedAiConfig();
    setObjectName(QStringLiteral("MarkdownEditorWindow"));
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint
                   | Qt::WindowMinMaxButtonsHint);
    const QIcon applicationIcon = markdownEditorApplicationIcon();
    setWindowIcon(applicationIcon);
    qApp->setWindowIcon(applicationIcon);
    setMinimumSize(900, 600);
    setAcceptDrops(true);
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
    createActions();
    createMenus();
    createToolBars();
    createOutlineDock();
    createOpenDocumentsDock();
    createStatusBar();
    setupDocumentTabs();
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
    connect(m_aiClient, &ProviderRuntime::started, this, [this] {
        setAiBusy(true);
    });
    connect(m_aiClient, &ProviderRuntime::contentDelta, this,
            [this](const QString& text) {
                Conversation* conversation = currentAiConversation();
                if (!conversation || m_aiAssistantMessageIndex < 0
                    || m_aiAssistantMessageIndex
                        >= conversation->messages.size()) {
                    return;
                }
                conversation->messages[m_aiAssistantMessageIndex].content += text;
                if (!m_aiTranscriptTimer->isActive()) {
                    m_aiTranscriptTimer->start();
                }
            });
    connect(m_aiClient, &ProviderRuntime::reasoningDelta, this,
            [this](const QString& text) {
                Conversation* conversation = currentAiConversation();
                if (!conversation || m_aiAssistantMessageIndex < 0
                    || m_aiAssistantMessageIndex
                        >= conversation->messages.size()) {
                    return;
                }
                conversation->messages[m_aiAssistantMessageIndex].reasoning += text;
                if (!m_aiTranscriptTimer->isActive()) {
                    m_aiTranscriptTimer->start();
                }
            });
    connect(m_aiClient, &ProviderRuntime::completed, this,
            [this](const QString& finishReason) {
                Conversation* conversation = currentAiConversation();
                if (conversation && m_aiAssistantMessageIndex >= 0
                    && m_aiAssistantMessageIndex
                        < conversation->messages.size()) {
                    ChatMessage& message =
                        conversation->messages[m_aiAssistantMessageIndex];
                    message.finishReason = finishReason;
                    if (message.content.trimmed().isEmpty()) {
                        message.error = true;
                        message.content =
                            tr("模型没有返回可显示的回答。");
                    }
                }
                finishAiRequest(tr("完成"));
            });
    connect(m_aiClient, &ProviderRuntime::failed, this,
            [this](const QString& message) {
                Conversation* conversation = currentAiConversation();
                if (conversation && m_aiAssistantMessageIndex >= 0
                    && m_aiAssistantMessageIndex
                        < conversation->messages.size()) {
                    ChatMessage& response =
                        conversation->messages[m_aiAssistantMessageIndex];
                    response.error = true;
                    if (response.content.trimmed().isEmpty()) {
                        response.content = message;
                    } else {
                        response.content += QStringLiteral(
                            "\n\n> **请求中断**\n>\n> %1").arg(message);
                    }
                }
                finishAiRequest(tr("请求失败"));
            });
    connect(m_aiClient, &ProviderRuntime::canceled, this, [this] {
        Conversation* conversation = currentAiConversation();
        if (conversation && m_aiAssistantMessageIndex >= 0
            && m_aiAssistantMessageIndex < conversation->messages.size()) {
            ChatMessage& response =
                conversation->messages[m_aiAssistantMessageIndex];
            response.finishReason = QStringLiteral("canceled");
            if (response.content.trimmed().isEmpty()) {
                response.content = tr("已停止生成。");
            }
        }
        finishAiRequest(tr("已停止"));
    });
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        ++m_fastPreviewSerial;
        m_pendingFastPreviewChunks.clear();
        m_pendingWebPreviewHtml.clear();
    });

    m_editor->setPlainText(QString::fromUtf8(kWelcomeDocument));
    m_savedContent = m_editor->toPlainText();
    m_dirty = false;
    if (DocumentTab* tab = m_currentDocumentIndex >= 0
            ? m_documents.at(m_currentDocumentIndex) : nullptr) {
        tab->savedContent = m_savedContent;
        tab->dirty = false;
        updateDocumentTabPresentation(m_currentDocumentIndex);
    }

    connect(m_editor, &QPlainTextEdit::textChanged, this, [this] {
        if (m_switchingDocument) {
            return;
        }
        bool hasMarkdownTab = false;
        if (m_currentDocumentIndex >= 0) {
            DocumentTab* tab = m_documents.at(m_currentDocumentIndex);
            hasMarkdownTab = tab->type == DocumentTabType::Markdown;
            if (hasMarkdownTab) {
                tab->filePath = m_currentFile;
            }
            updateDocumentTabPresentation(m_currentDocumentIndex);
        }
        updateWindowTitle();
        updateDocumentStatus();
        if (hasMarkdownTab) {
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
    m_savedContent = m_editor->toPlainText();
    m_dirty = false;
    if (DocumentTab* tab = m_currentDocumentIndex >= 0
            ? m_documents.at(m_currentDocumentIndex) : nullptr) {
        tab->savedContent = m_savedContent;
        tab->dirty = false;
        updateDocumentTabPresentation(m_currentDocumentIndex);
    }
    restoreSession();
    refreshAiHistoryList();

    m_windowBorderOverlay = new MarkdownWindowBorderOverlay(this);
    m_windowBorderOverlay->setGeometry(rect());
    m_windowBorderOverlay->show();
    m_windowBorderOverlay->raise();
#ifdef Q_OS_WIN
    applyNativeWindowAppearance();
#endif
}

MarkdownEditorWindow::~MarkdownEditorWindow()
{
    if (m_editor) {
        QTextDocument* blank = new QTextDocument(m_editor);
        blank->setDocumentLayout(new QPlainTextDocumentLayout(blank));
        m_editor->setDocument(blank);
    }
    for (DocumentTab* tab : m_documents) {
        delete tab->document;
        delete tab;
    }
    m_documents.clear();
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
    for (int index = 0; index < m_documents.size(); ++index) {
        if (!m_documents.at(index)->filePath.isEmpty()
            && QFileInfo(m_documents.at(index)->filePath).canonicalFilePath()
                == absolutePath) {
            m_documentTabs->setCurrentIndex(index);
            return true;
        }
    }

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::warning(
            this,
            tr("无法打开文件"),
            tr("文件无法读取：\n%1\n\n%2")
                .arg(QFileInfo(filePath).absoluteFilePath(), file.errorString()));
        return false;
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
            DocumentTabType::Markdown,
            QString(),
            true);
        DocumentTab* tab = m_documents.at(index);
        tab->savedContent = content;
        tab->dirty = false;
        tab->loadContent = content;
        tab->loadOffset = qMin(content.size(), kInitialLoadChunkCharacters);
        tab->loadSerial = m_nextLoadSerial++;
        startFastPreviewFromSource(
            content,
            content.size() <= kAutomaticPreviewCharacterLimit);
        showLoadingDocumentPreviewHint(
            tab->loadOffset * 100 / qMax(1, content.size()));
        statusBar()->showMessage(
            tr("正在加载 %1：%2%")
                .arg(title)
                .arg(tab->loadOffset * 100 / qMax(1, content.size())),
            0);
        const quint64 loadSerial = tab->loadSerial;
        QTimer::singleShot(0, this, [this, loadSerial] {
            continueLargeDocumentLoad(loadSerial);
        });
        return true;
    }

    addDocumentTab(
        content, absolutePath, QFileInfo(filePath).fileName());
    statusBar()->showMessage(
        tr("已打开 %1").arg(QFileInfo(filePath).fileName()), 3000);
    return true;
}

void MarkdownEditorWindow::continueLargeDocumentLoad(quint64 loadSerial)
{
    DocumentTab* tab = nullptr;
    int tabIndex = -1;
    for (int index = 0; index < m_documents.size(); ++index) {
        if (m_documents.at(index)->loadSerial == loadSerial) {
            tab = m_documents.at(index);
            tabIndex = index;
            break;
        }
    }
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
    if (tabIndex == m_currentDocumentIndex) {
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

    tab->loading = false;
    tab->loadSerial = 0;
    tab->loadContent.clear();
    tab->loadOffset = 0;
    tab->dirty = false;
    tab->savedContent.clear();
    updateDocumentTabPresentation(tabIndex);

    if (tabIndex == m_currentDocumentIndex) {
        m_savedContent.clear();
        m_dirty = false;
        m_editor->setReadOnly(false);
        updateDocumentStatus();
        m_outlineNeedsRefresh = true;
        m_previewStale = true;
        if (isPreviewVisible()) {
            if (m_backend == MarkdownRenderer::Backend::WebEngine
                && m_fastPreviewRenderedCount > 0) {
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
    const QString scheme = url.scheme().toLower();
    if (scheme == QStringLiteral("http")
        || scheme == QStringLiteral("https")) {
        QDesktopServices::openUrl(url);
    } else if (scheme.isEmpty()
               && url.toString().startsWith(QLatin1Char('#'))
               && m_preview->isVisible()) {
        m_preview->scrollToAnchor(url.fragment());
    }
}

void MarkdownEditorWindow::closeEvent(QCloseEvent* event)
{
    if (maybeSaveAll()) {
        if (m_aiClient && m_aiClient->isBusy()) {
            m_aiClient->cancel();
        }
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
        updateWindowChromeIcons();
        if (m_windowBorderOverlay) {
            m_windowBorderOverlay->raise();
        }
#ifdef Q_OS_WIN
        applyNativeWindowAppearance();
#endif
    }
}

void MarkdownEditorWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    if (m_windowBorderOverlay) {
        m_windowBorderOverlay->setGeometry(rect());
        m_windowBorderOverlay->raise();
    }
#ifdef Q_OS_WIN
    applyNativeWindowAppearance();
#endif
}

void MarkdownEditorWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
#ifdef Q_OS_WIN
    applyNativeWindowAppearance();
    // Qt 在 showEvent 返回后还会完成一次原生窗口状态同步，延后一拍再次
    // 应用 DWM 属性，避免圆角偏好被窗口显示流程重置。
    QTimer::singleShot(50, this, [this] {
        applyNativeWindowAppearance();
    });
#endif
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
    Q_UNUSED(eventType)
    MSG* nativeMessage = static_cast<MSG*>(message);
    if (!nativeMessage || !result
        || nativeMessage->message != WM_NCHITTEST
        || isMaximized()) {
        return QMainWindow::nativeEvent(eventType, message, result);
    }

    const qreal scale = qMax<qreal>(1.0, devicePixelRatioF());
    const int nativeX = static_cast<short>(LOWORD(nativeMessage->lParam));
    const int nativeY = static_cast<short>(HIWORD(nativeMessage->lParam));
    const QPoint local = mapFromGlobal(QPoint(
        qRound(nativeX / scale), qRound(nativeY / scale)));
    constexpr int border = 7;
    const QRect bounds = rect();
    const bool left = local.x() >= 0 && local.x() < border;
    const bool right = local.x() <= bounds.width()
        && local.x() > bounds.width() - border;
    const bool top = local.y() >= 0 && local.y() < border;
    const bool bottom = local.y() <= bounds.height()
        && local.y() > bounds.height() - border;

    if (top && left) {
        *result = HTTOPLEFT;
    } else if (top && right) {
        *result = HTTOPRIGHT;
    } else if (bottom && left) {
        *result = HTBOTTOMLEFT;
    } else if (bottom && right) {
        *result = HTBOTTOMRIGHT;
    } else if (left) {
        *result = HTLEFT;
    } else if (right) {
        *result = HTRIGHT;
    } else if (top) {
        *result = HTTOP;
    } else if (bottom) {
        *result = HTBOTTOM;
    } else {
        return QMainWindow::nativeEvent(eventType, message, result);
    }
    return true;
}
#endif

#ifdef Q_OS_WIN
void MarkdownEditorWindow::applyNativeWindowAppearance()
{
    const HWND windowHandle = reinterpret_cast<HWND>(winId());
    if (!windowHandle) {
        return;
    }

    const int cornerPreference = DWMWCP_ROUND;
    DwmSetWindowAttribute(
        windowHandle, DWMWA_WINDOW_CORNER_PREFERENCE,
        &cornerPreference, sizeof(cornerPreference));
    int appliedCornerPreference = DWMWCP_DEFAULT;
    const HRESULT cornerQueryResult = DwmGetWindowAttribute(
        windowHandle, DWMWA_WINDOW_CORNER_PREFERENCE,
        &appliedCornerPreference, sizeof(appliedCornerPreference));
    const BOOL darkTitleBar = m_darkTheme ? TRUE : FALSE;
    DwmSetWindowAttribute(
        windowHandle, DWMWA_USE_IMMERSIVE_DARK_MODE,
        &darkTitleBar, sizeof(darkTitleBar));
    const DWMNCRENDERINGPOLICY renderingPolicy = DWMNCRP_ENABLED;
    DwmSetWindowAttribute(
        windowHandle, DWMWA_NCRENDERING_POLICY,
        &renderingPolicy, sizeof(renderingPolicy));

    if (SUCCEEDED(cornerQueryResult)
        && appliedCornerPreference == DWMWCP_ROUND) {
        SetWindowRgn(windowHandle, nullptr, TRUE);
    } else if (isMaximized()) {
        SetWindowRgn(windowHandle, nullptr, TRUE);
    } else {
        const qreal scale = qMax<qreal>(1.0, devicePixelRatioF());
        const int pixelWidth = qRound(width() * scale);
        const int pixelHeight = qRound(height() * scale);
        const int radius = qRound(12 * scale);
        HRGN region = CreateRoundRectRgn(
            0, 0, pixelWidth + 1, pixelHeight + 1,
            radius, radius);
        SetWindowRgn(windowHandle, region, TRUE);
    }
}
#endif

bool MarkdownEditorWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_aiInput && event->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if ((keyEvent->key() == Qt::Key_Return
             || keyEvent->key() == Qt::Key_Enter)
            && !(keyEvent->modifiers()
                 & (Qt::ShiftModifier | Qt::ControlModifier))) {
            if (!m_aiBusy) {
                sendAiMessage();
            }
            return true;
        }
    }

    const QEvent::Type eventType = event->type();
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
                        tr("松开以在新的标签页中打开 Markdown 文件"), 2000);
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
    if (watched == m_qmlPreview
        && event->type() == QEvent::Resize
        && m_backend == MarkdownRenderer::Backend::QmlNative) {
        schedulePreview();
    }
    return QMainWindow::eventFilter(watched, event);
}

void MarkdownEditorWindow::dragEnterEvent(QDragEnterEvent* event)
{
    if (!markdownFilesFromMimeData(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
        statusBar()->showMessage(
            tr("松开以在新的标签页中打开 Markdown 文件"), 2000);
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
            tr("打开 Markdown 文件"),
            m_currentFile.isEmpty() ? QString() : QFileInfo(m_currentFile).path(),
            tr("Markdown 文件 (*.md *.markdown *.mdown);;文本文件 (*.txt);;所有文件 (*)"));
        if (!path.isEmpty()) {
            const QString previousFile = m_currentFile;
            if (!openMarkdownFile(path)) {
                m_currentFile = previousFile;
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
        closeDocumentTab(m_currentDocumentIndex);
    });

    m_newNotebookAction = new QAction(tr("新建笔记本..."), this);
    connect(m_newNotebookAction, &QAction::triggered,
            this, &MarkdownEditorWindow::createNotebook);
    m_addNotebookAction = new QAction(tr("从文件夹添加笔记本..."), this);
    connect(m_addNotebookAction, &QAction::triggered,
            this, &MarkdownEditorWindow::addExistingNotebook);
    m_newNotebookFolderAction = new QAction(tr("新建文件夹..."), this);
    connect(m_newNotebookFolderAction, &QAction::triggered,
            this, &MarkdownEditorWindow::createNotebookFolder);
    m_newNotebookNoteAction = new QAction(tr("新建笔记..."), this);
    m_newNotebookNoteAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_N));
    connect(m_newNotebookNoteAction, &QAction::triggered,
            this, &MarkdownEditorWindow::createNotebookNote);
    m_refreshNotebooksAction = new QAction(tr("刷新笔记本结构"), this);
    connect(m_refreshNotebooksAction, &QAction::triggered,
            this, &MarkdownEditorWindow::refreshNotebookTree);
    m_devToolsAction = new QAction(tr("WebEngine 开发者工具"), this);
    m_devToolsAction->setCheckable(true);
    m_devToolsAction->setShortcut(QKeySequence(Qt::Key_F12));
    m_devToolsAction->setToolTip(
        tr("在预览区下方显示或隐藏 WebEngine 开发者工具 (F12)"));
    connect(m_devToolsAction, &QAction::triggered,
            this, &MarkdownEditorWindow::toggleWebEngineDevTools);

    m_boldAction = new QAction(tr("B"), this);
    m_boldAction->setToolTip(tr("粗体 (Ctrl+B)"));
    m_boldAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_B));
    QFont boldFont = m_boldAction->font();
    boldFont.setBold(true);
    m_boldAction->setFont(boldFont);
    connect(m_boldAction, &QAction::triggered, this, [this] {
        wrapSelection(QStringLiteral("**"), QStringLiteral("**"),
                      tr("粗体文字"));
    });

    m_italicAction = new QAction(tr("I"), this);
    m_italicAction->setToolTip(tr("斜体 (Ctrl+I)"));
    m_italicAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_I));
    QFont italicFont = m_italicAction->font();
    italicFont.setItalic(true);
    m_italicAction->setFont(italicFont);
    connect(m_italicAction, &QAction::triggered, this, [this] {
        wrapSelection(QStringLiteral("*"), QStringLiteral("*"),
                      tr("斜体文字"));
    });

    m_strikeAction = new QAction(tr("S"), this);
    m_strikeAction->setToolTip(tr("删除线"));
    QFont strikeFont = m_strikeAction->font();
    strikeFont.setStrikeOut(true);
    m_strikeAction->setFont(strikeFont);
    connect(m_strikeAction, &QAction::triggered, this, [this] {
        wrapSelection(QStringLiteral("~~"), QStringLiteral("~~"),
                      tr("删除文字"));
    });

    m_inlineCodeAction = new QAction(tr("<>"), this);
    m_inlineCodeAction->setToolTip(tr("行内代码 (Ctrl+`)"));
    m_inlineCodeAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::Key_QuoteLeft));
    connect(m_inlineCodeAction, &QAction::triggered, this, [this] {
        wrapSelection(QStringLiteral("`"), QStringLiteral("`"),
                      tr("code"));
    });

    m_linkAction = new QAction(tr("链接"), this);
    m_linkAction->setToolTip(tr("插入链接 (Ctrl+K)"));
    m_linkAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_K));
    connect(m_linkAction, &QAction::triggered,
            this, &MarkdownEditorWindow::insertLink);

    m_imageAction = new QAction(tr("图片"), this);
    m_imageAction->setToolTip(tr("插入本地图片"));
    m_imageAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I));
    connect(m_imageAction, &QAction::triggered,
            this, &MarkdownEditorWindow::insertImage);

    m_codeBlockAction = new QAction(tr("代码块"), this);
    m_codeBlockAction->setToolTip(tr("插入围栏代码块"));
    connect(m_codeBlockAction, &QAction::triggered,
            this, &MarkdownEditorWindow::insertCodeBlock);

    m_layoutModeGroup = new QActionGroup(this);
    m_layoutModeGroup->setExclusive(true);

    m_editModeAction = new QAction(tr("编辑模式"), this);
    m_editModeAction->setIconText(tr("编辑"));
    m_editModeAction->setObjectName(QStringLiteral("EditModeAction"));
    m_editModeAction->setCheckable(true);
    m_editModeAction->setToolTip(tr("只显示源码栏 (Ctrl+Alt+S)"));
    m_editModeAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_S));
    m_layoutModeGroup->addAction(m_editModeAction);
    connect(m_editModeAction, &QAction::triggered, this, [this] {
        applyLayoutMode(LayoutMode::Edit);
    });

    m_previewModeAction = new QAction(tr("预览模式"), this);
    m_previewModeAction->setIconText(tr("预览"));
    m_previewModeAction->setObjectName(QStringLiteral("PreviewModeAction"));
    m_previewModeAction->setCheckable(true);
    m_previewModeAction->setToolTip(tr("只显示预览栏 (Ctrl+Alt+P)"));
    m_previewModeAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_P));
    m_layoutModeGroup->addAction(m_previewModeAction);
    connect(m_previewModeAction, &QAction::triggered, this, [this] {
        applyLayoutMode(LayoutMode::Preview);
    });

    m_splitModeAction = new QAction(tr("分屏模式"), this);
    m_splitModeAction->setIconText(tr("分屏"));
    m_splitModeAction->setObjectName(QStringLiteral("SplitModeAction"));
    m_splitModeAction->setCheckable(true);
    m_splitModeAction->setChecked(true);
    m_splitModeAction->setToolTip(tr("同时显示源码栏和预览栏 (Ctrl+Alt+L)"));
    m_splitModeAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_L));
    m_layoutModeGroup->addAction(m_splitModeAction);
    connect(m_splitModeAction, &QAction::triggered, this, [this] {
        applyLayoutMode(LayoutMode::Split);
    });

    m_renderModeGroup = new QActionGroup(this);
    m_renderModeGroup->setObjectName(QStringLiteral("RenderModeGroup"));
    m_renderModeGroup->setExclusive(true);
    auto addRenderAction = [this](
                               const QString& text,
                               MarkdownRenderer::Backend backend) {
        auto* action = new QAction(text, this);
        action->setCheckable(true);
        action->setData(static_cast<int>(backend));
        m_renderModeGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, backend] {
            applyRenderBackend(backend);
        });
        return action;
    };
    m_renderQtAction = addRenderAction(
        tr("Qt 原生"), MarkdownRenderer::Backend::QtMarkdown);
    m_renderMd4cAction = addRenderAction(
        tr("md4c + Qt"), MarkdownRenderer::Backend::Md4c);
    m_renderWebEngineAction = addRenderAction(
        tr("md4c + WebEngine"), MarkdownRenderer::Backend::WebEngine);
    m_renderQmlAction = addRenderAction(
        tr("QML 原生"), MarkdownRenderer::Backend::QmlNative);
    m_renderWebEngineAction->setChecked(true);

    m_navigationBarAction = new QAction(
        tr("显示或隐藏左侧导航栏"), this);
    connect(m_navigationBarAction, &QAction::triggered, this, [this] {
        if (!m_navigationActivityBar) {
            return;
        }
        m_navigationActivityBar->setVisible(
            !m_navigationActivityBar->isVisible());
    });

    m_outlineAction = new QAction(tr("左侧导航"), this);
    m_outlineAction->setCheckable(true);
    m_outlineAction->setChecked(true);
    m_outlineAction->setToolTip(tr("显示或隐藏左侧导航 (Ctrl+Shift+O)"));
    m_outlineAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O));
    connect(m_outlineAction, &QAction::toggled, this, [this](bool visible) {
        if (!visible) {
            if (m_notebookDock) {
                m_notebookDock->hide();
            }
            if (m_outlineDock) {
                m_outlineDock->hide();
            }
            if (m_aiDock) {
                m_aiDock->hide();
            }
            return;
        }
        QDockWidget* dock = nullptr;
        if (m_outlineNavAction && m_outlineNavAction->isChecked()) {
            dock = m_outlineDock;
        } else if (m_aiNavAction && m_aiNavAction->isChecked()) {
            dock = m_aiDock;
        } else {
            dock = m_notebookDock;
        }
        if (dock) {
            dock->show();
            dock->raise();
        }
        if (dock == m_outlineDock) {
            updateHeadingOutline();
        }
    });

    m_openDocumentsAction = new QAction(tr("打开的标签"), this);
    m_openDocumentsAction->setCheckable(true);
    m_openDocumentsAction->setChecked(true);
    m_openDocumentsAction->setToolTip(tr("显示或隐藏打开的标签列表"));
    connect(m_openDocumentsAction, &QAction::toggled,
            this, [this](bool visible) {
                if (m_openDocumentsDock) {
                    m_openDocumentsDock->setVisible(visible);
                }
            });

    m_navigationActionGroup = new QActionGroup(this);
    m_navigationActionGroup->setExclusive(true);
    m_notebooksNavAction = new QAction(tr("笔记本"), this);
    m_notebooksNavAction->setObjectName(
        QStringLiteral("NotebooksNavAction"));
    m_notebooksNavAction->setCheckable(true);
    m_notebooksNavAction->setChecked(true);
    m_notebooksNavAction->setToolTip(tr("显示笔记本结构"));
    m_navigationActionGroup->addAction(m_notebooksNavAction);
    connect(m_notebooksNavAction, &QAction::triggered, this, [this] {
        selectNavigationPage(0);
    });
    m_outlineNavAction = new QAction(tr("大纲"), this);
    m_outlineNavAction->setObjectName(
        QStringLiteral("OutlineNavAction"));
    m_outlineNavAction->setCheckable(true);
    m_outlineNavAction->setToolTip(tr("显示当前文档大纲"));
    m_navigationActionGroup->addAction(m_outlineNavAction);
    connect(m_outlineNavAction, &QAction::triggered, this, [this] {
        selectNavigationPage(1);
    });
    m_aiNavAction = new QAction(tr("AI 对话"), this);
    m_aiNavAction->setObjectName(QStringLiteral("AiNavAction"));
    m_aiNavAction->setCheckable(true);
    m_aiNavAction->setToolTip(tr("显示 AI 对话与会话历史"));
    m_navigationActionGroup->addAction(m_aiNavAction);
    connect(m_aiNavAction, &QAction::triggered, this, [this] {
        selectNavigationPage(2);
    });
    m_settingsAction = new QAction(tr("设置"), this);
    m_settingsAction->setObjectName(QStringLiteral("SettingsAction"));
    m_settingsAction->setToolTip(tr("打开程序设置"));
    connect(m_settingsAction, &QAction::triggered, this, [this] {
        ensureSettingsTab(true);
    });

    m_toolBarAction = new QAction(tr("上方快捷行为栏"), this);
    m_toolBarAction->setObjectName(
        QStringLiteral("ToggleToolBarAction"));
    m_toolBarAction->setCheckable(true);
    m_toolBarAction->setChecked(true);
    m_toolBarAction->setToolTip(
        tr("显示或隐藏上方快捷行为栏 (Ctrl+Shift+T)"));
    m_toolBarAction->setShortcut(
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T));
    connect(m_toolBarAction, &QAction::toggled, this, [this](bool visible) {
        if (m_mainToolBar) {
            m_mainToolBar->setVisible(visible);
        }
    });

    m_wrapAction = new QAction(tr("自动换行"), this);
    m_wrapAction->setCheckable(true);
    m_wrapAction->setChecked(true);
    connect(m_wrapAction, &QAction::toggled, this, [this](bool enabled) {
        m_editor->setLineWrapMode(
            enabled ? QPlainTextEdit::WidgetWidth
                    : QPlainTextEdit::NoWrap);
    });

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
                   QStringLiteral("ic_fluent_notebook_20_regular"));
    bindActionIcon(m_newNotebookFolderAction,
                   QStringLiteral("ic_fluent_folder_add_20_regular"));
    bindActionIcon(m_newNotebookNoteAction,
                   QStringLiteral("ic_fluent_document_add_20_regular"));
    bindActionIcon(m_refreshNotebooksAction,
                   QStringLiteral("ic_fluent_arrow_clockwise_20_regular"));
    bindActionIcon(m_devToolsAction,
                   QStringLiteral("ic_fluent_window_dev_tools_20_regular"));
    bindActionIcon(m_boldAction,
                   QStringLiteral("ic_fluent_text_bold_20_regular"));
    bindActionIcon(m_italicAction,
                   QStringLiteral("ic_fluent_text_italic_20_regular"));
    bindActionIcon(m_strikeAction,
                   QStringLiteral("ic_fluent_text_strikethrough_20_regular"));
    bindActionIcon(m_inlineCodeAction,
                   QStringLiteral("ic_fluent_code_20_regular"));
    bindActionIcon(m_linkAction,
                   QStringLiteral("ic_fluent_link_20_regular"));
    bindActionIcon(m_imageAction,
                   QStringLiteral("ic_fluent_image_20_regular"));
    bindActionIcon(m_codeBlockAction,
                   QStringLiteral("ic_fluent_code_20_regular"));
    bindActionIcon(m_editModeAction,
                   QStringLiteral("ic_fluent_edit_20_regular"));
    bindActionIcon(m_previewModeAction,
                   QStringLiteral("ic_fluent_eye_20_regular"));
    bindActionIcon(m_splitModeAction,
                   QStringLiteral("ic_fluent_layout_column_two_20_regular"));
    bindActionIcon(m_navigationBarAction,
                   QStringLiteral("ic_fluent_panel_left_20_regular"));
    bindActionIcon(m_outlineAction,
                   QStringLiteral("ic_fluent_text_bullet_list_ltr_20_regular"));
    bindActionIcon(m_openDocumentsAction,
                   QStringLiteral("ic_fluent_tab_20_regular"));
    bindActionIcon(m_notebooksNavAction,
                   QStringLiteral("ic_fluent_notebook_20_regular"), 18);
    bindActionIcon(m_outlineNavAction,
                   QStringLiteral("ic_fluent_text_bullet_list_ltr_20_regular"), 18);
    bindActionIcon(m_aiNavAction,
                   QStringLiteral("ic_fluent_sparkle_20_regular"), 18);
    bindActionIcon(m_settingsAction,
                   QStringLiteral("ic_fluent_settings_20_regular"), 18);
}

void MarkdownEditorWindow::createMenus()
{
    m_fileMenu = new QMenu(tr("文件"), this);
    QMenu* fileMenu = m_fileMenu;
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

    m_notebookMenu = new QMenu(tr("笔记本"), this);
    QMenu* notebookMenu = m_notebookMenu;
    notebookMenu->addAction(m_newNotebookAction);
    notebookMenu->addAction(m_addNotebookAction);
    notebookMenu->addSeparator();
    notebookMenu->addAction(m_newNotebookFolderAction);
    notebookMenu->addAction(m_newNotebookNoteAction);
    notebookMenu->addSeparator();
    notebookMenu->addAction(m_refreshNotebooksAction);

    auto* formatMenu = new QMenu(tr("格式"), this);
    formatMenu->addAction(m_boldAction);
    formatMenu->addAction(m_italicAction);
    formatMenu->addAction(m_strikeAction);
    formatMenu->addAction(m_inlineCodeAction);
    formatMenu->addAction(m_linkAction);
    formatMenu->addAction(m_imageAction);
    formatMenu->addSeparator();

    QMenu* headingMenu = formatMenu->addMenu(tr("标题"));
    for (int level = 1; level <= 3; ++level) {
        QAction* headingAction =
            headingMenu->addAction(tr("H%1 标题").arg(level));
        headingAction->setShortcut(
            QKeySequence(Qt::CTRL | (Qt::Key_0 + level)));
        connect(headingAction, &QAction::triggered, this, [this, level] {
            applyLinePrefix(QString(level, QLatin1Char('#'))
                            + QLatin1Char(' '));
        });
    }

    QAction* quoteAction = formatMenu->addAction(tr("引用"));
    connect(quoteAction, &QAction::triggered, this,
            [this] { applyLinePrefix(QStringLiteral("> ")); });
    QAction* bulletAction = formatMenu->addAction(tr("无序列表"));
    bulletAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_8));
    connect(bulletAction, &QAction::triggered, this,
            [this] { applyLinePrefix(QStringLiteral("- ")); });
    QAction* orderedAction = formatMenu->addAction(tr("有序列表"));
    connect(orderedAction, &QAction::triggered,
            this, &MarkdownEditorWindow::applyNumberedList);
    QAction* taskAction = formatMenu->addAction(tr("任务列表"));
    connect(taskAction, &QAction::triggered, this,
            [this] { applyLinePrefix(QStringLiteral("- [ ] ")); });
    formatMenu->addSeparator();
    formatMenu->addAction(m_codeBlockAction);
    QAction* tableAction = formatMenu->addAction(tr("插入表格"));
    connect(tableAction, &QAction::triggered,
            this, &MarkdownEditorWindow::insertTable);
    QAction* ruleAction = formatMenu->addAction(tr("插入分隔线"));
    connect(ruleAction, &QAction::triggered,
            this, &MarkdownEditorWindow::insertHorizontalRule);

    m_renderModeMenu = new QMenu(tr("渲染模式"), this);
    m_renderModeMenu->setObjectName(QStringLiteral("RenderModeMenu"));
    m_renderModeMenu->addAction(m_renderQtAction);
    m_renderModeMenu->addAction(m_renderMd4cAction);
    m_renderModeMenu->addAction(m_renderWebEngineAction);
    m_renderModeMenu->addAction(m_renderQmlAction);

    m_viewMenu = new QMenu(tr("视图"), this);
    QMenu* viewMenu = m_viewMenu;
    viewMenu->addAction(m_outlineAction);
    viewMenu->addAction(m_openDocumentsAction);
    viewMenu->addSeparator();
    viewMenu->addAction(m_toolBarAction);
    viewMenu->addSeparator();
    QMenu* layoutMenu = viewMenu->addMenu(tr("布局模式"));
    layoutMenu->addAction(m_editModeAction);
    layoutMenu->addAction(m_previewModeAction);
    layoutMenu->addAction(m_splitModeAction);
    viewMenu->addSeparator();
    viewMenu->addAction(m_wrapAction);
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
    m_navigationActivityBar->addAction(m_notebooksNavAction);
    m_navigationActivityBar->addAction(m_outlineNavAction);
    m_navigationActivityBar->addAction(m_aiNavAction);
    auto* settingsSpacer = new QWidget(m_navigationActivityBar);
    settingsSpacer->setAttribute(Qt::WA_TransparentForMouseEvents);
    settingsSpacer->setSizePolicy(
        QSizePolicy::Preferred, QSizePolicy::Expanding);
    m_navigationActivityBar->addWidget(settingsSpacer);
    m_navigationActivityBar->addAction(m_settingsAction);
    addToolBar(Qt::LeftToolBarArea, m_navigationActivityBar);

    auto* fileToolBar = new MarkdownWindowTitleBar(this);
    addToolBar(Qt::TopToolBarArea, fileToolBar);
    m_mainToolBar = fileToolBar;
    fileToolBar->setObjectName(QStringLiteral("FileToolBar"));
    fileToolBar->setMovable(false);
    fileToolBar->setFloatable(false);
    fileToolBar->setFixedHeight(34);
    fileToolBar->setIconSize(QSize(16, 16));
    fileToolBar->setToolButtonStyle(Qt::ToolButtonTextOnly);

    auto createMenuButton = [fileToolBar](
                                const QString& objectName,
                                const QString& text,
                                QMenu* menu) {
        auto* button = new QToolButton(fileToolBar);
        button->setObjectName(objectName);
        button->setText(text);
        button->setToolTip(text);
        button->setToolButtonStyle(Qt::ToolButtonTextOnly);
        button->setPopupMode(QToolButton::InstantPopup);
        button->setMenu(menu);
        return button;
    };

    m_fileMenuButton = createMenuButton(
        QStringLiteral("FileMenuButton"), tr("文件"), m_fileMenu);
    m_viewMenuButton = createMenuButton(
        QStringLiteral("ViewMenuButton"), tr("视图"), m_viewMenu);
    m_themeMenuButton = createMenuButton(
        QStringLiteral("ThemeMenuButton"), tr("主题"), m_themeMenu);
    m_renderModeMenuButton = createMenuButton(
        QStringLiteral("RenderModeMenuButton"),
        tr("渲染模式"), m_renderModeMenu);
    m_notebookButton = new QToolButton(fileToolBar);
    m_notebookButton->setObjectName(QStringLiteral("NotebookButton"));
    m_notebookButton->setText(tr("笔记本"));
    m_notebookButton->setToolTip(tr("笔记本与笔记操作"));
    m_notebookButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_notebookButton->setPopupMode(QToolButton::InstantPopup);
    m_notebookButton->setMenu(m_notebookMenu);

    auto* navigationPaneButton = new QToolButton(fileToolBar);
    navigationPaneButton->setDefaultAction(m_navigationBarAction);
    navigationPaneButton->setObjectName(
        QStringLiteral("NavigationPaneToggleButton"));
    navigationPaneButton->setAutoRaise(true);
    navigationPaneButton->setFixedSize(34, 34);
    navigationPaneButton->setIconSize(QSize(16, 16));
    navigationPaneButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    fileToolBar->addWidget(navigationPaneButton);
    fileToolBar->addWidget(m_fileMenuButton);
    fileToolBar->addWidget(m_notebookButton);
    fileToolBar->addWidget(m_viewMenuButton);
    fileToolBar->addWidget(m_themeMenuButton);
    fileToolBar->addWidget(m_renderModeMenuButton);

    auto* toolbarSpacer = new QWidget(fileToolBar);
    toolbarSpacer->setObjectName(QStringLiteral("QuickToolBarSpacer"));
    toolbarSpacer->setAttribute(Qt::WA_TransparentForMouseEvents);
    toolbarSpacer->setSizePolicy(
        QSizePolicy::Expanding, QSizePolicy::Preferred);
    fileToolBar->addWidget(toolbarSpacer);
    fileToolBar->addSeparator();

    auto createModeButton = [fileToolBar](const QString& objectName) {
        auto* button = new QToolButton(fileToolBar);
        button->setObjectName(objectName);
        button->setAutoRaise(true);
        button->setCheckable(true);
        button->setIconSize(QSize(14, 14));
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        return button;
    };
    m_editModeButton = createModeButton(QStringLiteral("EditModeButton"));
    m_previewModeButton =
        createModeButton(QStringLiteral("PreviewModeButton"));
    m_splitModeButton = createModeButton(QStringLiteral("SplitModeButton"));
    m_editModeButton->setDefaultAction(m_editModeAction);
    m_previewModeButton->setDefaultAction(m_previewModeAction);
    m_splitModeButton->setDefaultAction(m_splitModeAction);
    m_editModeButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_previewModeButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_splitModeButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    fileToolBar->addWidget(m_editModeButton);
    fileToolBar->addWidget(m_previewModeButton);
    fileToolBar->addWidget(m_splitModeButton);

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
    m_minimizeButton = createWindowButton(
        QStringLiteral("windowControlButton"), tr("最小化"));
    m_maximizeButton = createWindowButton(
        QStringLiteral("windowControlButton"), tr("最大化"));
    m_closeButton = createWindowButton(
        QStringLiteral("windowCloseButton"), tr("关闭"));
    connect(m_minimizeButton, &QToolButton::clicked,
            this, &QWidget::showMinimized);
    connect(m_maximizeButton, &QToolButton::clicked,
            this, &MarkdownEditorWindow::toggleMaximized);
    connect(m_closeButton, &QToolButton::clicked,
            this, &QWidget::close);
    fileToolBar->addWidget(m_minimizeButton);
    fileToolBar->addWidget(m_maximizeButton);
    fileToolBar->addWidget(m_closeButton);
    updateWindowChromeIcons();

    m_formatToolBar = new QToolBar(m_editorPane);
    m_formatToolBar->setObjectName(QStringLiteral("SourceFormatToolBar"));
    m_formatToolBar->setMovable(false);
    m_formatToolBar->setFloatable(false);
    m_formatToolBar->setIconSize(QSize(16, 16));
    m_formatToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_formatToolBar->setSizePolicy(
        QSizePolicy::Expanding, QSizePolicy::Preferred);

    m_formatToolBar->addAction(m_saveAction);
    m_formatToolBar->addSeparator();
    m_formatToolBar->addAction(m_boldAction);
    m_formatToolBar->addAction(m_italicAction);
    m_formatToolBar->addAction(m_strikeAction);
    m_formatToolBar->addAction(m_inlineCodeAction);
    QAction* linkAction = m_formatToolBar->addAction(tr("链"));
    linkAction->setToolTip(tr("插入链接 (Ctrl+K)"));
    bindActionIcon(linkAction,
                   QStringLiteral("ic_fluent_link_20_regular"));
    connect(linkAction, &QAction::triggered,
            this, &MarkdownEditorWindow::insertLink);
    QAction* imageAction = m_formatToolBar->addAction(tr("图"));
    imageAction->setToolTip(tr("插入本地图片 (Ctrl+Shift+I)"));
    bindActionIcon(imageAction,
                   QStringLiteral("ic_fluent_image_20_regular"));
    connect(imageAction, &QAction::triggered,
            this, &MarkdownEditorWindow::insertImage);
    m_formatToolBar->addSeparator();

    for (int level = 1; level <= 3; ++level) {
        QAction* headingAction = m_formatToolBar->addAction(
            QStringLiteral("H%1").arg(level));
        headingAction->setToolTip(tr("%1 级标题").arg(level));
        bindActionIcon(
            headingAction,
            QStringLiteral("ic_fluent_text_header_%1_20_regular")
                .arg(level));
        connect(headingAction, &QAction::triggered, this, [this, level] {
            applyLinePrefix(QString(level, QLatin1Char('#'))
                            + QLatin1Char(' '));
        });
    }

    QAction* quoteAction = m_formatToolBar->addAction(QStringLiteral(">"));
    quoteAction->setToolTip(tr("引用"));
    bindActionIcon(quoteAction,
                   QStringLiteral("ic_fluent_text_quote_20_regular"));
    connect(quoteAction, &QAction::triggered, this,
            [this] { applyLinePrefix(QStringLiteral("> ")); });
    QAction* bulletAction = m_formatToolBar->addAction(QStringLiteral("•"));
    bulletAction->setToolTip(tr("无序列表"));
    bindActionIcon(
        bulletAction,
        QStringLiteral("ic_fluent_text_bullet_list_ltr_20_regular"));
    connect(bulletAction, &QAction::triggered, this,
            [this] { applyLinePrefix(QStringLiteral("- ")); });
    QAction* orderedAction = m_formatToolBar->addAction(tr("1."));
    orderedAction->setToolTip(tr("有序列表"));
    bindActionIcon(
        orderedAction,
        QStringLiteral("ic_fluent_text_number_list_ltr_20_regular"));
    connect(orderedAction, &QAction::triggered,
            this, &MarkdownEditorWindow::applyNumberedList);
    QAction* taskAction = m_formatToolBar->addAction(QStringLiteral("☐"));
    taskAction->setToolTip(tr("任务列表"));
    bindActionIcon(taskAction,
                   QStringLiteral("ic_fluent_task_list_ltr_20_regular"));
    connect(taskAction, &QAction::triggered, this,
            [this] { applyLinePrefix(QStringLiteral("- [ ] ")); });
    m_formatToolBar->addSeparator();
    QAction* codeBlockAction = m_formatToolBar->addAction(QStringLiteral("</>"));
    codeBlockAction->setToolTip(tr("代码块"));
    bindActionIcon(codeBlockAction,
                   QStringLiteral("ic_fluent_code_20_regular"));
    connect(codeBlockAction, &QAction::triggered,
            this, &MarkdownEditorWindow::insertCodeBlock);
    QAction* tableAction = m_formatToolBar->addAction(QStringLiteral("▦"));
    tableAction->setToolTip(tr("插入表格"));
    bindActionIcon(tableAction,
                   QStringLiteral("ic_fluent_table_20_regular"));
    connect(tableAction, &QAction::triggered,
            this, &MarkdownEditorWindow::insertTable);
    QAction* ruleAction = m_formatToolBar->addAction(QStringLiteral("—"));
    ruleAction->setToolTip(tr("插入分隔线"));
    bindActionIcon(
        ruleAction,
        QStringLiteral("ic_fluent_line_horizontal_1_20_regular"));
    connect(ruleAction, &QAction::triggered,
            this, &MarkdownEditorWindow::insertHorizontalRule);

    if (m_editorHeaderLayout) {
        m_editorHeaderLayout->addWidget(m_formatToolBar);
        const int layoutCount = m_editorHeaderLayout->count();
        if (layoutCount >= 2) {
            m_editorHeaderLayout->setStretch(layoutCount - 2, 0);
            m_editorHeaderLayout->setStretch(layoutCount - 1, 1);
        }
    }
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
    auto syncLeftNavigationAction = [this] {
        if (!m_outlineAction) {
            return;
        }
        const bool visible =
            (m_notebookDock && m_notebookDock->isVisible())
            || (m_outlineDock && m_outlineDock->isVisible())
            || (m_aiDock && m_aiDock->isVisible());
        const QSignalBlocker blocker(m_outlineAction);
        m_outlineAction->setChecked(visible);
    };

    m_notebookDock = createNavigationDock(
        tr("笔记本"), QStringLiteral("NotebookDock"));
    m_outlineDock = createNavigationDock(
        tr("大纲"), QStringLiteral("OutlineDock"));
    m_aiDock = createNavigationDock(
        tr("AI 对话"), QStringLiteral("AIConversationDock"));

    m_notebookTree = new HeadingTreeWidget(m_notebookDock);
    m_notebookTree->setObjectName(QStringLiteral("NotebookTree"));
    m_notebookTree->setHeaderHidden(true);
    m_notebookTree->setIndentation(16);
    m_notebookTree->setUniformRowHeights(true);
    m_notebookTree->setAnimated(true);
    m_notebookTree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_notebookTree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_notebookTree->setTextElideMode(Qt::ElideRight);
    m_notebookTree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_notebookDock->setWidget(m_notebookTree);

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

    auto* aiNavigationPage = new QWidget(m_aiDock);
    aiNavigationPage->setObjectName(
        QStringLiteral("AiNavigationPage"));
    auto* aiNavigationLayout = new QVBoxLayout(aiNavigationPage);
    aiNavigationLayout->setContentsMargins(10, 10, 10, 10);
    aiNavigationLayout->setSpacing(8);
    m_aiNewConversationButton = new QPushButton(
        tr("新对话"), aiNavigationPage);
    m_aiNewConversationButton->setObjectName(
        QStringLiteral("newChatButton"));
    m_aiNewConversationButton->setCursor(Qt::PointingHandCursor);
    m_aiNewConversationButton->setIcon(
        themedIcon(QStringLiteral("ic_fluent_add_20_regular"), 16));
    connect(m_aiNewConversationButton, &QPushButton::clicked,
            this, &MarkdownEditorWindow::createAiConversation);
    aiNavigationLayout->addWidget(m_aiNewConversationButton);

    auto* aiHistoryLabel = new QLabel(tr("最近对话"), aiNavigationPage);
    aiHistoryLabel->setObjectName(QStringLiteral("sectionLabel"));
    aiNavigationLayout->addWidget(aiHistoryLabel);
    auto* historyList = new ClosableListWidget(aiNavigationPage);
    m_aiHistoryList = historyList;
    m_aiHistoryList->setObjectName(QStringLiteral("historyList"));
    m_aiHistoryList->setFrameShape(QFrame::NoFrame);
    m_aiHistoryList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_aiHistoryList->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_aiHistoryList->setWordWrap(false);
    m_aiHistoryList->setSpacing(1);
    m_aiHistoryList->setUniformItemSizes(true);
    historyList->setCloseIcon(themedIcon(
        QStringLiteral("ic_fluent_dismiss_12_regular"), 12));
    historyList->setCloseHandler([this](int index) {
        deleteAiConversation(index);
    });
    connect(m_aiHistoryList, &QListWidget::currentRowChanged,
            this, [this](int row) {
                if (!m_refreshingAiHistory && row >= 0) {
                    selectAiConversation(row);
                }
            });
    connect(m_aiHistoryList, &QListWidget::itemClicked,
            this, [this](QListWidgetItem* item) {
                if (!m_refreshingAiHistory && item) {
                    selectAiConversation(m_aiHistoryList->row(item));
                }
            });
    aiNavigationLayout->addWidget(m_aiHistoryList, 1);
    m_aiDock->setWidget(aiNavigationPage);

    connect(m_notebookTree, &QTreeWidget::itemClicked,
            this, &MarkdownEditorWindow::openNotebookItem);
    connect(m_notebookTree, &QTreeWidget::customContextMenuRequested,
            this, &MarkdownEditorWindow::showNotebookContextMenu);

    connect(m_outlineTree, &QTreeWidget::currentItemChanged,
            this, [this](QTreeWidgetItem* current, QTreeWidgetItem*) {
                jumpToHeading(current);
            });
    connect(m_notebookDock, &QDockWidget::visibilityChanged,
            this, [syncLeftNavigationAction](bool) {
                syncLeftNavigationAction();
            });
    connect(m_outlineDock, &QDockWidget::visibilityChanged,
            this, [this, syncLeftNavigationAction](bool visible) {
                syncLeftNavigationAction();
                if (visible) {
                    updateHeadingOutline();
                }
            });
    connect(m_aiDock, &QDockWidget::visibilityChanged,
            this, [syncLeftNavigationAction](bool) {
                syncLeftNavigationAction();
            });

    addDockWidget(Qt::LeftDockWidgetArea, m_notebookDock);
    addDockWidget(Qt::LeftDockWidgetArea, m_outlineDock);
    addDockWidget(Qt::LeftDockWidgetArea, m_aiDock);
    tabifyDockWidget(m_notebookDock, m_outlineDock);
    tabifyDockWidget(m_notebookDock, m_aiDock);
    m_outlineDock->hide();
    m_aiDock->hide();
    syncLeftNavigationAction();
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
        ? m_notebooksNavAction
        : (index == 1 ? m_outlineNavAction : m_aiNavAction);
    if (action && !action->isChecked()) {
        const QSignalBlocker blocker(m_navigationActionGroup);
        action->setChecked(true);
    }
    dock->show();
    dock->raise();
    if (dock == m_outlineDock) {
        updateHeadingOutline();
    }
    if (m_outlineAction) {
        const QSignalBlocker blocker(m_outlineAction);
        m_outlineAction->setChecked(true);
    }
}

void MarkdownEditorWindow::createOpenDocumentsDock()
{
    m_openDocumentsDock = new QDockWidget(tr("打开的标签"), this);
    m_openDocumentsDock->setObjectName(
        QStringLiteral("OpenDocumentsDock"));
    m_openDocumentsDock->setAllowedAreas(
        Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_openDocumentsDock->setFeatures(
        QDockWidget::DockWidgetClosable
        | QDockWidget::DockWidgetMovable
        | QDockWidget::DockWidgetFloatable);
    m_openDocumentsDock->setMinimumWidth(190);

    auto* openDocumentsList =
        new ClosableListWidget(m_openDocumentsDock);
    m_openDocumentsList = openDocumentsList;
    m_openDocumentsList->setObjectName(
        QStringLiteral("OpenDocumentsList"));
    m_openDocumentsList->setIconSize(QSize(14, 14));
    m_openDocumentsList->setSelectionMode(
        QAbstractItemView::SingleSelection);
    m_openDocumentsList->setHorizontalScrollBarPolicy(
        Qt::ScrollBarAlwaysOff);
    m_openDocumentsList->setUniformItemSizes(true);
    m_openDocumentsList->setSpacing(0);
    openDocumentsList->setCloseIcon(themedIcon(
        QStringLiteral("ic_fluent_dismiss_12_regular"), 12));
    openDocumentsList->setAlwaysShowClose(true);
    openDocumentsList->setCloseHandler([this](int row) {
        if (row >= 0 && row < m_documents.size()) {
            closeDocumentTab(row);
        }
    });
    openDocumentsList->setContextMenuHandler(
        [this](int row, const QPoint& position) {
            showOpenDocumentContextMenu(row, position);
        });
    m_openDocumentsDock->setWidget(m_openDocumentsList);

    connect(m_openDocumentsList, &QListWidget::currentRowChanged,
            this, [this](int row) {
                if (!m_refreshingOpenDocuments
                    && row >= 0 && row < m_documentTabs->count()) {
                    m_documentTabs->setCurrentIndex(row);
                }
            });
    connect(m_openDocumentsDock, &QDockWidget::visibilityChanged,
            this, [this](bool visible) {
                if (m_openDocumentsAction) {
                    const QSignalBlocker blocker(m_openDocumentsAction);
                    m_openDocumentsAction->setChecked(visible);
                }
            });

    addDockWidget(Qt::RightDockWidgetArea, m_openDocumentsDock);
}

QString MarkdownEditorWindow::notebookMetadataPath() const
{
    const QString overridePath =
        qEnvironmentVariable("NEBULA_NOTEBOOKS_FILE").trimmed();
    if (!overridePath.isEmpty()) {
        return overridePath;
    }
    return QDir(QStandardPaths::writableLocation(
                    QStandardPaths::AppDataLocation))
        .filePath(QStringLiteral("notebooks.json"));
}

void MarkdownEditorWindow::loadNotebooks()
{
    m_notebooks.clear();
    QFile file(notebookMetadataPath());
    if (file.open(QIODevice::ReadOnly)) {
        const QJsonDocument document =
            QJsonDocument::fromJson(file.readAll());
        const QJsonArray notebooks =
            document.object().value(QStringLiteral("notebooks")).toArray();
        for (const QJsonValue& value : notebooks) {
            const QJsonObject object = value.toObject();
            NotebookInfo notebook;
            notebook.id = object.value(QStringLiteral("id")).toString();
            notebook.name = object.value(QStringLiteral("name")).toString();
            notebook.rootPath =
                object.value(QStringLiteral("rootPath")).toString();
            if (!notebook.id.isEmpty() && !notebook.name.isEmpty()
                && QDir(notebook.rootPath).exists()) {
                m_notebooks.append(notebook);
            }
        }
    }

    if (m_notebooks.isEmpty()) {
        const QString baseDirectory =
            QDir(QStandardPaths::writableLocation(
                     QStandardPaths::AppDataLocation))
                .filePath(QStringLiteral("notebooks"));
        const QString rootPath =
            QDir(baseDirectory).filePath(tr("我的笔记"));
        QDir().mkpath(rootPath);
        NotebookInfo notebook;
        notebook.id =
            QUuid::createUuid().toString(QUuid::WithoutBraces);
        notebook.name = tr("我的笔记");
        notebook.rootPath = QDir(rootPath).absolutePath();
        m_notebooks.append(notebook);
        saveNotebooks();
    }
    refreshNotebookTree();
}

void MarkdownEditorWindow::saveNotebooks()
{
    QJsonArray notebooks;
    for (const NotebookInfo& notebook : m_notebooks) {
        QJsonObject object;
        object.insert(QStringLiteral("id"), notebook.id);
        object.insert(QStringLiteral("name"), notebook.name);
        object.insert(QStringLiteral("rootPath"), notebook.rootPath);
        notebooks.append(object);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("notebooks"), notebooks);

    const QString path = notebookMetadataPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.commit();
}

void MarkdownEditorWindow::refreshNotebookTree()
{
    if (!m_notebookTree) {
        return;
    }
    QSet<QString> expandedPaths;
    QString selectedPath;
    if (QTreeWidgetItem* selected = m_notebookTree->currentItem()) {
        selectedPath = selected->data(0, kNotebookPathRole).toString();
    }
    std::function<void(QTreeWidgetItem*)> collectExpanded =
        [&](QTreeWidgetItem* item) {
            if (item->isExpanded()) {
                expandedPaths.insert(
                    item->data(0, kNotebookPathRole).toString());
            }
            for (int index = 0; index < item->childCount(); ++index) {
                collectExpanded(item->child(index));
            }
        };
    for (int index = 0; index < m_notebookTree->topLevelItemCount();
         ++index) {
        collectExpanded(m_notebookTree->topLevelItem(index));
    }

    const QSignalBlocker blocker(m_notebookTree);
    m_notebookTree->clear();
    const QIcon notebookIcon = themedIcon(
        QStringLiteral("ic_fluent_notebook_20_regular"), 14);
    const QIcon folderIcon = themedIcon(
        QStringLiteral("ic_fluent_folder_20_regular"), 14);
    const QIcon noteIcon = themedIcon(
        QStringLiteral("ic_fluent_document_markdown_20_regular"), 14);

    std::function<void(QTreeWidgetItem*, const QDir&)> addDirectory =
        [&](QTreeWidgetItem* parent, const QDir& directory) {
            QFileInfoList entries = directory.entryInfoList(
                QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot,
                QDir::Name | QDir::IgnoreCase);
            std::sort(
                entries.begin(), entries.end(),
                [](const QFileInfo& left, const QFileInfo& right) {
                    if (left.isDir() != right.isDir()) {
                        return left.isDir();
                    }
                    return QString::compare(
                        left.fileName(), right.fileName(),
                        Qt::CaseInsensitive) < 0;
                });
            for (const QFileInfo& entry : entries) {
                if (entry.isHidden()) {
                    continue;
                }
                if (entry.isDir()) {
                    auto* folder = new QTreeWidgetItem(parent);
                    folder->setText(0, entry.fileName());
                    folder->setIcon(0, folderIcon);
                    folder->setData(
                        0, kNotebookTypeRole,
                        static_cast<int>(NotebookNodeType::Folder));
                    folder->setData(
                        0, kNotebookPathRole, entry.absoluteFilePath());
                    folder->setToolTip(
                        0, QDir::toNativeSeparators(entry.absoluteFilePath()));
                    addDirectory(folder, QDir(entry.absoluteFilePath()));
                } else {
                    const QString suffix = entry.suffix().toLower();
                    if (suffix != QStringLiteral("md")
                        && suffix != QStringLiteral("markdown")
                        && suffix != QStringLiteral("mdown")) {
                        continue;
                    }
                    auto* note = new QTreeWidgetItem(parent);
                    note->setText(0, entry.fileName());
                    note->setIcon(0, noteIcon);
                    note->setData(
                        0, kNotebookTypeRole,
                        static_cast<int>(NotebookNodeType::Note));
                    note->setData(
                        0, kNotebookPathRole, entry.absoluteFilePath());
                    note->setToolTip(
                        0, QDir::toNativeSeparators(entry.absoluteFilePath()));
                }
            }
        };

    for (const NotebookInfo& notebook : m_notebooks) {
        auto* notebookItem = new QTreeWidgetItem(m_notebookTree);
        notebookItem->setText(0, notebook.name);
        notebookItem->setIcon(0, notebookIcon);
        notebookItem->setData(
            0, kNotebookTypeRole,
            static_cast<int>(NotebookNodeType::Notebook));
        notebookItem->setData(
            0, kNotebookPathRole, notebook.rootPath);
        notebookItem->setToolTip(
            0, QDir::toNativeSeparators(notebook.rootPath));
        addDirectory(notebookItem, QDir(notebook.rootPath));
    }

    std::function<void(QTreeWidgetItem*)> restoreState =
        [&](QTreeWidgetItem* item) {
            const QString path =
                item->data(0, kNotebookPathRole).toString();
            item->setExpanded(
                expandedPaths.isEmpty()
                    ? (item->parent() == nullptr
                       || item->parent()->parent() == nullptr)
                    : expandedPaths.contains(path));
            for (int index = 0; index < item->childCount(); ++index) {
                restoreState(item->child(index));
            }
        };
    for (int index = 0; index < m_notebookTree->topLevelItemCount();
         ++index) {
        restoreState(m_notebookTree->topLevelItem(index));
    }

    if (!selectedPath.isEmpty()) {
        std::function<QTreeWidgetItem*(QTreeWidgetItem*)> findPath =
            [&](QTreeWidgetItem* item) -> QTreeWidgetItem* {
                if (item->data(0, kNotebookPathRole).toString()
                    == selectedPath) {
                    return item;
                }
                for (int index = 0; index < item->childCount(); ++index) {
                    if (QTreeWidgetItem* found =
                            findPath(item->child(index))) {
                        return found;
                    }
                }
                return nullptr;
            };
        for (int index = 0; index < m_notebookTree->topLevelItemCount();
             ++index) {
            if (QTreeWidgetItem* found =
                    findPath(m_notebookTree->topLevelItem(index))) {
                m_notebookTree->setCurrentItem(found);
                break;
            }
        }
    }
}

QString MarkdownEditorWindow::selectedNotebookDirectory() const
{
    QTreeWidgetItem* item =
        m_notebookTree ? m_notebookTree->currentItem() : nullptr;
    QString path = item
        ? item->data(0, kNotebookPathRole).toString() : QString();
    if (path.isEmpty() && !m_notebooks.isEmpty()) {
        path = m_notebooks.first().rootPath;
    }
    const QFileInfo info(path);
    return info.isFile() ? info.absolutePath() : info.absoluteFilePath();
}

void MarkdownEditorWindow::createNotebook()
{
    bool accepted = false;
    const QString name = QInputDialog::getText(
        this, tr("新建笔记本"), tr("笔记本名称："),
        QLineEdit::Normal, tr("我的新笔记本"), &accepted).trimmed();
    if (!accepted || name.isEmpty()) {
        return;
    }
    const QString safeName = safeNotebookEntryName(name);
    if (safeName.isEmpty()) {
        return;
    }
    const QString baseDirectory =
        QDir(QStandardPaths::writableLocation(
                 QStandardPaths::AppDataLocation))
            .filePath(QStringLiteral("notebooks"));
    QDir().mkpath(baseDirectory);
    QString rootPath = QDir(baseDirectory).filePath(safeName);
    int suffix = 2;
    while (QFileInfo::exists(rootPath)) {
        rootPath = QDir(baseDirectory).filePath(
            QStringLiteral("%1 %2").arg(safeName).arg(suffix++));
    }
    if (!QDir().mkpath(rootPath)) {
        QMessageBox::warning(
            this, tr("无法创建笔记本"),
            tr("无法创建目录：%1").arg(QDir::toNativeSeparators(rootPath)));
        return;
    }
    NotebookInfo notebook;
    notebook.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    notebook.name = name;
    notebook.rootPath = QDir(rootPath).absolutePath();
    m_notebooks.append(notebook);
    saveNotebooks();
    refreshNotebookTree();
    selectNavigationPage(0);
    m_outlineDock->show();
}

void MarkdownEditorWindow::addExistingNotebook()
{
    const QString rootPath = QFileDialog::getExistingDirectory(
        this, tr("选择笔记本文件夹"));
    if (rootPath.isEmpty()) {
        return;
    }
    const QString absolutePath = QDir(rootPath).absolutePath();
    for (const NotebookInfo& notebook : m_notebooks) {
        if (QDir(notebook.rootPath).absolutePath() == absolutePath) {
            QMessageBox::information(
                this, tr("笔记本已存在"),
                tr("该文件夹已经作为笔记本添加。"));
            return;
        }
    }
    NotebookInfo notebook;
    notebook.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    notebook.name = QFileInfo(absolutePath).fileName();
    if (notebook.name.isEmpty()) {
        notebook.name = tr("未命名笔记本");
    }
    notebook.rootPath = absolutePath;
    m_notebooks.append(notebook);
    saveNotebooks();
    refreshNotebookTree();
    selectNavigationPage(0);
    m_outlineDock->show();
}

void MarkdownEditorWindow::createNotebookFolder()
{
    const QString parentPath = selectedNotebookDirectory();
    if (parentPath.isEmpty()) {
        return;
    }
    bool accepted = false;
    const QString name = QInputDialog::getText(
        this, tr("新建文件夹"), tr("文件夹名称："),
        QLineEdit::Normal, tr("新建文件夹"), &accepted).trimmed();
    const QString safeName = safeNotebookEntryName(name);
    if (!accepted || safeName.isEmpty()) {
        return;
    }
    const QString path = QDir(parentPath).filePath(safeName);
    if (!QDir().mkpath(path)) {
        QMessageBox::warning(
            this, tr("无法创建文件夹"),
            tr("无法创建目录：%1").arg(QDir::toNativeSeparators(path)));
        return;
    }
    refreshNotebookTree();
}

void MarkdownEditorWindow::createNotebookNote()
{
    const QString parentPath = selectedNotebookDirectory();
    if (parentPath.isEmpty()) {
        return;
    }
    bool accepted = false;
    QString name = QInputDialog::getText(
        this, tr("新建笔记"), tr("笔记名称："),
        QLineEdit::Normal, tr("新笔记"), &accepted).trimmed();
    if (!accepted || name.isEmpty()) {
        return;
    }
    name = safeNotebookEntryName(name);
    if (!name.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
        name += QStringLiteral(".md");
    }
    const QString path = QDir(parentPath).filePath(name);
    if (QFileInfo::exists(path)) {
        QMessageBox::information(
            this, tr("笔记已存在"),
            tr("同目录下已经存在：%1").arg(name));
        return;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(
            this, tr("无法创建笔记"),
            tr("无法写入：%1").arg(QDir::toNativeSeparators(path)));
        return;
    }
    const QString title =
        QFileInfo(name).completeBaseName();
    QByteArray data = QStringLiteral("# %1\n\n").arg(title).toUtf8();
    file.write(data);
    if (!file.commit()) {
        return;
    }
    refreshNotebookTree();
    openMarkdownFile(path);
}

void MarkdownEditorWindow::openNotebookItem(QTreeWidgetItem* item)
{
    if (!item) {
        return;
    }
    const int type = item->data(0, kNotebookTypeRole).toInt();
    const QString path = item->data(0, kNotebookPathRole).toString();
    if (type == static_cast<int>(NotebookNodeType::Note)) {
        openMarkdownFile(path);
    } else if (type == static_cast<int>(NotebookNodeType::Folder)
               || type == static_cast<int>(NotebookNodeType::Notebook)) {
        item->setExpanded(!item->isExpanded());
    }
}

void MarkdownEditorWindow::showNotebookContextMenu(const QPoint& position)
{
    if (!m_notebookTree) {
        return;
    }
    QTreeWidgetItem* item = m_notebookTree->itemAt(position);
    if (!item) {
        return;
    }
    m_notebookTree->setCurrentItem(item);

    const auto nodeType = static_cast<NotebookNodeType>(
        item->data(0, kNotebookTypeRole).toInt());
    const QString path =
        item->data(0, kNotebookPathRole).toString();
    if (path.isEmpty()) {
        return;
    }

    QMenu menu(m_notebookTree);
    if (nodeType == NotebookNodeType::Notebook) {
        menu.addAction(m_newNotebookFolderAction);
        menu.addAction(m_newNotebookNoteAction);
        menu.addSeparator();
        menu.addAction(tr("在资源管理器中打开"), this, [path] {
            QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        });
        menu.addAction(m_refreshNotebooksAction);
        menu.addSeparator();
        menu.addAction(tr("重命名"), this, [this, item] {
            renameNotebookItem(item);
        });
        menu.addAction(tr("删除"), this, [this, item] {
            deleteNotebookItem(item);
        });
    } else if (nodeType == NotebookNodeType::Folder) {
        menu.addAction(m_newNotebookFolderAction);
        menu.addAction(m_newNotebookNoteAction);
        menu.addSeparator();
        menu.addAction(tr("在资源管理器中打开"), this, [path] {
            QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        });
        menu.addSeparator();
        menu.addAction(tr("重命名"), this, [this, item] {
            renameNotebookItem(item);
        });
        menu.addAction(tr("删除"), this, [this, item] {
            deleteNotebookItem(item);
        });
    } else if (nodeType == NotebookNodeType::Note) {
        menu.addAction(tr("打开"), this, [this, path] {
            openMarkdownFile(path);
        });
        menu.addAction(tr("在资源管理器中显示"), this, [path] {
            QDesktopServices::openUrl(
                QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
        });
        menu.addSeparator();
        menu.addAction(tr("重命名"), this, [this, item] {
            renameNotebookItem(item);
        });
        menu.addAction(tr("删除"), this, [this, item] {
            deleteNotebookItem(item);
        });
    }

    if (!menu.isEmpty()) {
        menu.exec(m_notebookTree->viewport()->mapToGlobal(position));
    }
}

void MarkdownEditorWindow::renameNotebookItem(QTreeWidgetItem* item)
{
    if (!item) {
        return;
    }
    const auto nodeType = static_cast<NotebookNodeType>(
        item->data(0, kNotebookTypeRole).toInt());
    const QString oldPath =
        item->data(0, kNotebookPathRole).toString();
    if (oldPath.isEmpty()) {
        return;
    }

    if (nodeType == NotebookNodeType::Notebook) {
        const QString currentName = item->text(0);
        bool accepted = false;
        const QString newName = QInputDialog::getText(
            this, tr("重命名笔记本"), tr("笔记本名称："),
            QLineEdit::Normal, currentName, &accepted).trimmed();
        if (!accepted || newName.isEmpty() || newName == currentName) {
            return;
        }

        for (NotebookInfo& notebook : m_notebooks) {
            if (pathsEqual(notebook.rootPath, oldPath)) {
                notebook.name = newName;
                saveNotebooks();
                refreshNotebookTree();
                statusBar()->showMessage(
                    tr("已将笔记本重命名为“%1”").arg(newName), 3000);
                return;
            }
        }
        return;
    }

    const QFileInfo oldInfo(oldPath);
    const bool directory = oldInfo.isDir();
    bool accepted = false;
    const QString enteredName = QInputDialog::getText(
        this, tr("重命名"), tr("新名称："),
        QLineEdit::Normal, oldInfo.fileName(), &accepted).trimmed();
    if (!accepted || enteredName.isEmpty()) {
        return;
    }

    QString newName = safeNotebookEntryName(enteredName);
    if (newName.isEmpty()) {
        return;
    }
    if (!directory) {
        const QString suffix = QFileInfo(newName).suffix().toLower();
        if (suffix.isEmpty()) {
            newName += oldInfo.suffix().isEmpty()
                ? QStringLiteral(".md")
                : QLatin1Char('.') + oldInfo.suffix();
        } else if (suffix != QStringLiteral("md")
                   && suffix != QStringLiteral("markdown")
                   && suffix != QStringLiteral("mdown")) {
            QMessageBox::warning(
                this, tr("无法重命名"),
                tr("Markdown 笔记必须使用 .md、.markdown 或 .mdown 扩展名。"));
            return;
        }
    }

    const QString newPath = oldInfo.dir().filePath(newName);
    if (pathsEqual(oldPath, newPath)) {
        return;
    }
    if (QFileInfo::exists(newPath)) {
        QMessageBox::information(
            this, tr("名称已存在"),
            tr("同一位置已经存在：%1").arg(newName));
        return;
    }

    const bool renamed = directory
        ? QDir().rename(oldPath, newPath)
        : QFile::rename(oldPath, newPath);
    if (!renamed) {
        QMessageBox::warning(
            this, tr("无法重命名"),
            tr("无法将“%1”重命名为“%2”。")
                .arg(oldInfo.fileName(), newName));
        return;
    }

    updateDocumentPathsAfterRename(oldPath, newPath, directory);
    refreshNotebookTree();

    std::function<QTreeWidgetItem*(QTreeWidgetItem*)> findPath =
        [&](QTreeWidgetItem* candidate) -> QTreeWidgetItem* {
            if (pathsEqual(
                    candidate->data(0, kNotebookPathRole).toString(),
                    newPath)) {
                return candidate;
            }
            for (int index = 0; index < candidate->childCount(); ++index) {
                if (QTreeWidgetItem* found = findPath(candidate->child(index))) {
                    return found;
                }
            }
            return nullptr;
        };
    for (int index = 0; index < m_notebookTree->topLevelItemCount();
         ++index) {
        if (QTreeWidgetItem* renamedItem =
                findPath(m_notebookTree->topLevelItem(index))) {
            m_notebookTree->setCurrentItem(renamedItem);
            m_notebookTree->scrollToItem(renamedItem);
            break;
        }
    }
    statusBar()->showMessage(
        tr("已重命名为“%1”").arg(newName), 3000);
}

void MarkdownEditorWindow::deleteNotebookItem(QTreeWidgetItem* item)
{
    if (!item) {
        return;
    }
    const auto nodeType = static_cast<NotebookNodeType>(
        item->data(0, kNotebookTypeRole).toInt());
    const QString path =
        item->data(0, kNotebookPathRole).toString();
    if (path.isEmpty()) {
        return;
    }

    if (nodeType == NotebookNodeType::Notebook) {
        for (int index = 0; index < m_notebooks.size(); ++index) {
            if (!pathsEqual(m_notebooks.at(index).rootPath, path)) {
                continue;
            }
            const QString notebookName = m_notebooks.at(index).name;
            const QMessageBox::StandardButton choice = QMessageBox::question(
                this, tr("移除笔记本"),
                tr("确定要从列表中移除笔记本“%1”吗？\n\n"
                   "此操作不会删除磁盘中的文件夹。")
                    .arg(notebookName),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (choice == QMessageBox::Yes) {
                m_notebooks.removeAt(index);
                saveNotebooks();
                refreshNotebookTree();
                statusBar()->showMessage(
                    tr("已从列表中移除笔记本“%1”").arg(notebookName),
                    3000);
            }
            return;
        }
        return;
    }

    const QFileInfo info(path);
    const bool directory = info.isDir();
    const QString canonicalPath = info.canonicalFilePath().isEmpty()
        ? normalizedPath(path) : normalizedPath(info.canonicalFilePath());
    bool withinNotebook = false;
    for (const NotebookInfo& notebook : m_notebooks) {
        const QFileInfo rootInfo(notebook.rootPath);
        const QString canonicalRoot =
            rootInfo.canonicalFilePath().isEmpty()
            ? normalizedPath(notebook.rootPath)
            : normalizedPath(rootInfo.canonicalFilePath());
        if (pathIsEqualOrChild(canonicalPath, canonicalRoot)) {
            withinNotebook = true;
            break;
        }
    }
    if (!withinNotebook) {
        QMessageBox::warning(
            this, tr("无法删除"),
            tr("该节点不在已注册的笔记本目录中，已阻止删除。"));
        return;
    }
    if (directory && info.isSymLink()) {
        QMessageBox::warning(
            this, tr("无法删除"),
            tr("为避免误删链接目标，当前版本不会递归删除符号链接文件夹。"));
        return;
    }

    const QString prompt = directory
        ? tr("确定要永久删除文件夹“%1”及其中的全部内容吗？\n\n"
             "此操作无法撤销。")
        : tr("确定要永久删除笔记“%1”吗？\n\n此操作无法撤销。");
    const QMessageBox::StandardButton choice = QMessageBox::question(
        this, directory ? tr("删除文件夹") : tr("删除笔记"),
        prompt.arg(info.fileName()),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (choice != QMessageBox::Yes) {
        return;
    }

    const bool removed = directory
        ? QDir(path).removeRecursively()
        : QFile::remove(path);
    if (!removed) {
        QMessageBox::warning(
            this, tr("无法删除"),
            tr("无法删除：%1").arg(QDir::toNativeSeparators(path)));
        return;
    }

    detachDocumentsUnderPath(path, directory);
    refreshNotebookTree();
    statusBar()->showMessage(
        tr("已删除“%1”").arg(info.fileName()), 3000);
}

void MarkdownEditorWindow::updateDocumentPathsAfterRename(
    const QString& oldPath, const QString& newPath, bool directory)
{
    const QString normalizedOldPath = normalizedPath(oldPath);
    const QString normalizedNewPath = normalizedPath(newPath);
    for (int index = 0; index < m_documents.size(); ++index) {
        DocumentTab* tab = m_documents.at(index);
        if (tab->filePath.isEmpty()) {
            continue;
        }
        const QString tabPath = normalizedPath(tab->filePath);
        const bool affected = directory
            ? pathIsEqualOrChild(tabPath, normalizedOldPath)
            : pathsEqual(tabPath, normalizedOldPath);
        if (!affected) {
            continue;
        }

        const QString suffix = directory
            ? tabPath.mid(normalizedOldPath.size())
            : QString();
        tab->filePath = normalizedNewPath + suffix;
        tab->title = QFileInfo(tab->filePath).fileName();
        if (index == m_currentDocumentIndex) {
            m_currentFile = tab->filePath;
        }
        updateDocumentTabPresentation(index);
    }
    updateWindowTitle();
    refreshOpenDocumentsDock();
    schedulePreview();
}

void MarkdownEditorWindow::detachDocumentsUnderPath(
    const QString& path, bool directory)
{
    const QString normalizedDeletedPath = normalizedPath(path);
    bool detached = false;
    for (int index = 0; index < m_documents.size(); ++index) {
        DocumentTab* tab = m_documents.at(index);
        if (tab->filePath.isEmpty()) {
            continue;
        }
        const QString tabPath = normalizedPath(tab->filePath);
        const bool affected = directory
            ? pathIsEqualOrChild(tabPath, normalizedDeletedPath)
            : pathsEqual(tabPath, normalizedDeletedPath);
        if (!affected) {
            continue;
        }

        tab->filePath.clear();
        tab->savedContent.clear();
        tab->dirty = true;
        if (index == m_currentDocumentIndex) {
            m_currentFile.clear();
            m_savedContent.clear();
            m_dirty = true;
        }
        updateDocumentTabPresentation(index);
        detached = true;
    }
    if (detached) {
        updateWindowTitle();
        refreshOpenDocumentsDock();
        schedulePreview();
        statusBar()->showMessage(
            tr("相关标签页仍保留在编辑器中，但已解除原文件路径。"),
            4000);
    }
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
            tr("已打开 %1 个 Markdown 文件").arg(openedCount), 3000);
    }
}

void MarkdownEditorWindow::loadAiConversations()
{
    m_aiConversations.clear();
    QString error;
    if (m_aiStore && !m_aiStore->load(&m_aiConversations, &error)) {
        statusBar()->showMessage(
            tr("AI 会话加载失败：%1").arg(error), 5000);
    }
    for (Conversation& conversation : m_aiConversations) {
        if (conversation.provider.isEmpty()) {
            conversation.provider = m_aiConfig.provider;
        }
        if (conversation.model.isEmpty()) {
            conversation.model = m_aiConfig.model;
        }
    }
    std::sort(
        m_aiConversations.begin(), m_aiConversations.end(),
        [](const Conversation& left, const Conversation& right) {
            return left.updatedAt > right.updatedAt;
        });
    if (m_aiConversations.isEmpty()) {
        m_aiConversations.append(
            Conversation::create(m_aiConfig.provider, m_aiConfig.model));
    }
    m_aiConversationIndex = 0;
    refreshAiHistoryList();
}

void MarkdownEditorWindow::saveAiConversations()
{
    if (!m_aiStore) {
        return;
    }
    QString error;
    if (!m_aiStore->save(m_aiConversations, &error)) {
        statusBar()->showMessage(
            tr("AI 会话保存失败：%1").arg(error), 5000);
    }
}

void MarkdownEditorWindow::refreshAiHistoryList()
{
    if (!m_aiHistoryList || m_refreshingAiHistory) {
        return;
    }
    m_refreshingAiHistory = true;
    m_aiHistoryList->clear();
    for (const Conversation& conversation : m_aiConversations) {
        auto* item =
            new QListWidgetItem(m_aiHistoryList);
        item->setText(conversation.title.trimmed().isEmpty()
                          ? tr("新对话") : conversation.title);
        item->setData(Qt::UserRole, conversation.id);
        item->setToolTip(conversation.title);
        item->setSizeHint(QSize(0, 32));
    }
    if (m_aiConversationIndex >= 0
        && m_aiConversationIndex < m_aiHistoryList->count()) {
        m_aiHistoryList->setCurrentRow(m_aiConversationIndex);
    }
    m_aiNewConversationButton->setEnabled(!m_aiBusy);
    m_aiHistoryList->setEnabled(!m_aiBusy);
    m_refreshingAiHistory = false;
}

void MarkdownEditorWindow::deleteAiConversation(int index)
{
    if (m_aiBusy || index < 0 || index >= m_aiConversations.size()) {
        return;
    }
    const Conversation conversation = m_aiConversations.at(index);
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

    for (int documentIndex = m_documents.size() - 1;
         documentIndex >= 0; --documentIndex) {
        const DocumentTab* tab = m_documents.at(documentIndex);
        if (tab->type == DocumentTabType::AiConversation
            && tab->conversationId == conversation.id) {
            closeDocumentTab(documentIndex);
        }
    }

    const int previousIndex = m_aiConversationIndex;
    m_aiConversations.removeAt(index);
    if (m_aiConversations.isEmpty()) {
        m_aiConversationIndex = -1;
    } else if (index < previousIndex) {
        m_aiConversationIndex = previousIndex - 1;
    } else if (index == previousIndex) {
        m_aiConversationIndex = qMin(index, m_aiConversations.size() - 1);
    }
    m_aiAssistantMessageIndex = -1;
    saveAiConversations();
    refreshAiHistoryList();
    statusBar()->showMessage(tr("已删除对话：%1").arg(title), 2500);
}

int MarkdownEditorWindow::ensureAiConversationTab(
    bool activate, const QString& conversationId)
{
    if (m_aiConversations.isEmpty()) {
        loadAiConversations();
    }
    if (m_aiConversationIndex < 0
        || m_aiConversationIndex >= m_aiConversations.size()) {
        m_aiConversationIndex = 0;
    }
    int aiTabIndex = -1;
    for (int index = 0; index < m_documents.size(); ++index) {
        if (m_documents.at(index)->type
            == DocumentTabType::AiConversation) {
            aiTabIndex = index;
            break;
        }
    }
    QString targetId = conversationId;
    if (targetId.isEmpty() && aiTabIndex >= 0) {
        targetId = m_documents.at(aiTabIndex)->conversationId;
    }
    if (targetId.isEmpty() && m_aiConversationIndex >= 0
        && m_aiConversationIndex < m_aiConversations.size()) {
        targetId = m_aiConversations.at(m_aiConversationIndex).id;
    }
    for (int index = 0; index < m_aiConversations.size(); ++index) {
        if (m_aiConversations.at(index).id == targetId) {
            m_aiConversationIndex = index;
            break;
        }
    }
    if (aiTabIndex < 0) {
        const QString transcript =
            m_aiConversations.isEmpty()
            ? QStringLiteral("# NEBULA\n\n")
            : buildAiTranscript(m_aiConversations.at(m_aiConversationIndex));
        aiTabIndex = addDocumentTab(
            transcript, QString(), tr("NEBULA"), false,
            DocumentTabType::AiConversation, targetId);
    } else if (!targetId.isEmpty()) {
        m_documents[aiTabIndex]->conversationId = targetId;
    }

    if (activate) {
        m_documentTabs->setCurrentIndex(aiTabIndex);
        refreshAiTranscript(true);
    }
    return aiTabIndex;
}

int MarkdownEditorWindow::ensureSettingsTab(bool activate)
{
    int settingsIndex = -1;
    for (int index = 0; index < m_documents.size(); ++index) {
        if (m_documents.at(index)->type == DocumentTabType::Settings) {
            settingsIndex = index;
            break;
        }
    }

    if (!m_settingsPage && m_workspaceLayout) {
        m_aiConfig = loadSharedAiConfig();
        m_settingsPage = new SettingsDialog(
            m_aiConfig, m_workspaceLayout->parentWidget());
        m_settingsPage->setObjectName(QStringLiteral("InlineSettingsPage"));
        m_settingsPage->setEmbeddedMode(true);
        m_settingsPage->hide();
        m_workspaceLayout->addWidget(m_settingsPage, 1, 0, 2, 1);

        auto closeSettingsTab = [this] {
            for (int index = 0; index < m_documents.size(); ++index) {
                if (m_documents.at(index)->type
                    == DocumentTabType::Settings) {
                    if (index != m_currentDocumentIndex) {
                        m_documentTabs->setCurrentIndex(index);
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
                    saveSharedAiConfig(config);
                    m_aiConfig = loadSharedAiConfig();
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
        m_documentTabs->setCurrentIndex(settingsIndex);
    }
    return settingsIndex;
}

void MarkdownEditorWindow::createAiConversation()
{
    if (m_aiBusy) {
        return;
    }
    Conversation* current = currentAiConversation();
    if (!current || !current->isEmpty()) {
        m_aiConversations.prepend(
            Conversation::create(m_aiConfig.provider, m_aiConfig.model));
        m_aiConversationIndex = 0;
    }
    saveAiConversations();
    refreshAiHistoryList();
    ensureAiConversationTab(
        true, currentAiConversation()->id);
}

void MarkdownEditorWindow::selectAiConversation(int row)
{
    if (row < 0 || row >= m_aiConversations.size()) {
        return;
    }
    if (m_aiBusy) {
        refreshAiHistoryList();
        return;
    }
    m_aiConversationIndex = row;
    refreshAiHistoryList();
    showAiConversationInTab(m_aiConversations.at(row).id);
}

void MarkdownEditorWindow::showAiConversationInTab(
    const QString& conversationId)
{
    int conversationIndex = -1;
    for (int index = 0; index < m_aiConversations.size(); ++index) {
        if (m_aiConversations.at(index).id == conversationId) {
            conversationIndex = index;
            break;
        }
    }
    if (conversationIndex < 0) {
        return;
    }
    m_aiConversationIndex = conversationIndex;
    const int tabIndex =
        ensureAiConversationTab(true, conversationId);
    if (tabIndex >= 0) {
        m_documents[tabIndex]->conversationId = conversationId;
        refreshAiTranscript(true);
    }
    refreshAiHistoryList();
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
            : tr("## NEBULA\n\n");
        transcript += message.content.trimmed().isEmpty()
            ? (message.role == ChatRole::Assistant
                   ? tr("_正在生成…_") : QString())
            : message.content;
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
    for (int index = 0; index < m_documents.size(); ++index) {
        DocumentTab* tab = m_documents.at(index);
        if (tab->type != DocumentTabType::AiConversation) {
            continue;
        }
        tab->conversationId = conversation->id;
        m_switchingDocument = true;
        tab->document->setPlainText(transcript);
        m_switchingDocument = false;
        tab->savedContent = transcript;
        tab->dirty = false;
        updateDocumentTabPresentation(index);
        if (index == m_currentDocumentIndex) {
            m_savedContent = transcript;
            m_dirty = false;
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
    if (m_aiConversationIndex < 0
        || m_aiConversationIndex >= m_aiConversations.size()) {
        return nullptr;
    }
    return &m_aiConversations[m_aiConversationIndex];
}

bool MarkdownEditorWindow::ensureAiRequestConfig()
{
    m_aiConfig = loadSharedAiConfig();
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
    if (m_aiBusy || !m_aiInput || !m_aiClient) {
        return;
    }
    const QString text = m_aiInput->toPlainText().trimmed();
    if (text.isEmpty() || !ensureAiRequestConfig()) {
        return;
    }
    if (m_aiConversations.isEmpty()) {
        loadAiConversations();
    }
    if (m_aiConversationIndex < 0
        || m_aiConversationIndex >= m_aiConversations.size()) {
        m_aiConversationIndex = 0;
    }

    m_aiInput->clear();
    Conversation* conversation = currentAiConversation();
    if (!conversation) {
        return;
    }
    ChatMessage userMessage;
    userMessage.role = ChatRole::User;
    userMessage.content = text;
    conversation->messages.append(userMessage);
    conversation->updateTitleFromFirstMessage();
    conversation->provider = m_aiConfig.provider;
    conversation->model =
        conversation->model.isEmpty()
        ? m_aiConfig.model : conversation->model;
    conversation->touch();

    ChatMessages requestMessages = conversation->messages;
    m_aiAssistantMessageIndex = conversation->messages.size();
    ChatMessage assistantMessage;
    assistantMessage.role = ChatRole::Assistant;
    conversation->messages.append(assistantMessage);

    if (m_aiConversationIndex > 0) {
        const Conversation active = *conversation;
        m_aiConversations.removeAt(m_aiConversationIndex);
        m_aiConversations.prepend(active);
        m_aiConversationIndex = 0;
        conversation = currentAiConversation();
    }
    refreshAiHistoryList();
    ensureAiConversationTab(true, conversation->id);
    refreshAiTranscript(true);
    saveAiConversations();

    ChatRequest request;
    request.endpoint = normalizedChatEndpoint(m_aiConfig.endpoint);
    request.apiKey = m_aiConfig.provider == QStringLiteral("ollama")
        ? QString() : effectiveApiKey(m_aiConfig);
    request.model = conversation->model;
    request.systemPrompt = m_aiConfig.systemPrompt;
    request.messages = requestMessages;
    request.stream = m_aiConfig.stream;
    request.temperature = m_aiConfig.temperature;
    request.maxTokens = m_aiConfig.maxTokens;
    setAiBusy(true);
    if (!m_aiClient->send(request)) {
        ChatMessage& response =
            conversation->messages[m_aiAssistantMessageIndex];
        response.error = true;
        response.content = tr("无法启动 AI 请求。");
        finishAiRequest(tr("请求失败"));
    }
}

void MarkdownEditorWindow::setAiBusy(bool busy)
{
    m_aiBusy = busy;
    if (m_aiInput) {
        m_aiInput->setReadOnly(busy);
    }
    if (m_aiNewConversationButton) {
        m_aiNewConversationButton->setEnabled(!busy);
    }
    if (m_aiHistoryList) {
        m_aiHistoryList->setEnabled(!busy);
    }
    if (m_aiSendButton) {
        m_aiSendButton->setEnabled(true);
        m_aiSendButton->setProperty(
            "mode", busy ? QStringLiteral("stop") : QString());
        refreshAiSendButtonIcon();
        m_aiSendButton->setToolTip(
            busy ? tr("停止生成") : tr("发送"));
        m_aiSendButton->style()->unpolish(m_aiSendButton);
        m_aiSendButton->style()->polish(m_aiSendButton);
    }
}

void MarkdownEditorWindow::refreshAiSendButtonIcon()
{
    if (!m_aiSendButton) {
        return;
    }
    const QColor color = m_aiBusy
        ? themeColor(QStringLiteral("appError"), "#F48771")
        : themeColor(QStringLiteral("appBackground"), "#0F1217");
    m_aiSendButton->setIcon(Nebula::Icons::icon(
        m_aiBusy
            ? QStringLiteral("ic_fluent_stop_20_regular")
            : QStringLiteral("ic_fluent_send_20_regular"),
        16, color));
}

void MarkdownEditorWindow::finishAiRequest(const QString& status)
{
    if (m_aiTranscriptTimer) {
        m_aiTranscriptTimer->stop();
    }
    if (Conversation* conversation = currentAiConversation()) {
        conversation->touch();
        conversation->updateTitleFromFirstMessage();
    }
    refreshAiTranscript(true);
    m_aiAssistantMessageIndex = -1;
    setAiBusy(false);
    saveAiConversations();
    refreshAiHistoryList();
    statusBar()->showMessage(tr("NEBULA：%1").arg(status), 2500);
    if (m_aiInput) {
        m_aiInput->setFocus();
    }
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

    m_editor = new MarkdownTextEdit(m_editorPane);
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

    m_preview = new MarkdownPreviewBrowser(m_previewPane);
    m_preview->setObjectName(QStringLiteral("MarkdownPreview"));
    m_preview->setFrameShape(QFrame::NoFrame);
    m_preview->setOpenLinks(false);
    m_preview->setOpenExternalLinks(false);
    connect(m_preview, &QTextBrowser::anchorClicked,
            this, [this](const QUrl& url) {
                const QString scheme = url.scheme().toLower();
                if (scheme == QStringLiteral("http")
                    || scheme == QStringLiteral("https")) {
                    QDesktopServices::openUrl(url);
                } else if (scheme.isEmpty()
                           && url.toString().startsWith(QLatin1Char('#'))) {
                    m_preview->scrollToAnchor(url.fragment());
                }
            });

    m_webPreview = new QWebEngineView(m_previewPane);
    m_webPreview->setObjectName(QStringLiteral("WebMarkdownPreview"));
    m_webPreview->setPage(new SafeMarkdownWebPage(m_webPreview));
    m_webPreview->setContextMenuPolicy(Qt::NoContextMenu);
    m_webChannel = new QWebChannel(m_webPreview->page());
    m_previewBridge = new MarkdownPreviewBridge(this);
    m_webChannel->registerObject(
        QStringLiteral("nebulaPreview"), m_previewBridge);
    m_webPreview->page()->setWebChannel(m_webChannel);
    connect(m_previewBridge, &MarkdownPreviewBridge::currentHeadingChanged,
            this, [this](int headingIndex) {
                if (!m_outlineTree || headingIndex < 0) {
                    return;
                }
                QTreeWidgetItemIterator item(m_outlineTree);
                while (*item) {
                    if ((*item)->data(0, kHeadingIndexRole).toInt() == headingIndex
                        && (*item)->data(0, kHeadingIndexRole).isValid()) {
                        const QSignalBlocker blocker(m_outlineTree);
                        m_outlineTree->setCurrentItem(*item);
                        m_outlineTree->scrollToItem(*item);
                        break;
                    }
                    ++item;
                }
            });
    connect(m_previewBridge, &MarkdownPreviewBridge::taskToggleRequested,
            this, &MarkdownEditorWindow::toggleTaskAtIndex);
    connect(m_previewBridge, &MarkdownPreviewBridge::mermaidExportRequested,
            this, &MarkdownEditorWindow::exportMermaidSvg);
    connect(m_previewBridge,
            &MarkdownPreviewBridge::morePreviewContentRequested,
            this, [this] {
                m_fastPreviewAppendBatchRemaining =
                    qMax(m_fastPreviewAppendBatchRemaining, 4);
                scheduleFastPreviewAppend();
            });
    QWebEngineSettings* webSettings = m_webPreview->settings();
    webSettings->setAttribute(
        QWebEngineSettings::LocalContentCanAccessFileUrls, true);
    webSettings->setAttribute(
        QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
    webSettings->setAttribute(QWebEngineSettings::JavascriptEnabled, true);
    webSettings->setAttribute(
        QWebEngineSettings::JavascriptCanOpenWindows, false);
    webSettings->setAttribute(QWebEngineSettings::PluginsEnabled, false);
    connect(m_webPreview, &QWebEngineView::loadFinished,
            this, [this](bool ok) {
                m_webPreviewReady = ok;
                if (!ok) {
                    return;
                }
                if (m_backend == MarkdownRenderer::Backend::WebEngine
                    && !m_pendingWebPreviewHtml.isEmpty()) {
                    const QString pendingHtml = m_pendingWebPreviewHtml;
                    m_pendingWebPreviewHtml.clear();
                    renderWebPreviewHtml(
                        pendingHtml, QUrl(), m_webPreviewFastMode);
                } else if (m_backend == MarkdownRenderer::Backend::WebEngine
                           && m_previewStack) {
                    m_previewStack->setCurrentWidget(m_webPreview);
                }
                if (m_pendingWebHeading >= 0) {
                    scrollWebPreviewToHeading(m_pendingWebHeading);
                } else {
                    syncPreviewScrollFromEditor();
                }
            });

    m_qmlPreview = new QQuickWidget(m_previewPane);
    m_qmlPreview->setObjectName(QStringLiteral("QmlMarkdownPreview"));
    m_qmlPreview->setResizeMode(QQuickWidget::SizeRootObjectToView);
    m_qmlPreview->setClearColor(Qt::transparent);
    m_qmlPreview->rootContext()->setContextProperty(
        QStringLiteral("markdownEditor"), this);
    m_qmlPreview->setSource(
        QUrl(QStringLiteral("qrc:/markdown-editor/qml/MarkdownPreview.qml")));
    m_qmlPreview->installEventFilter(this);

    m_previewStack = new QStackedWidget(m_previewPane);
    m_previewStack->setObjectName(QStringLiteral("MarkdownPreviewStack"));
    m_previewStack->addWidget(m_preview);
    m_previewStack->addWidget(m_webPreview);
    m_previewStack->addWidget(m_qmlPreview);
    m_previewNoticePage = new QWidget(m_previewStack);
    m_previewNoticePage->setObjectName(
        QStringLiteral("MarkdownPreviewNotice"));
    auto* noticeLayout = new QVBoxLayout(m_previewNoticePage);
    noticeLayout->setContentsMargins(32, 28, 32, 28);
    m_previewNoticeLabel = new QLabel(m_previewNoticePage);
    m_previewNoticeLabel->setObjectName(
        QStringLiteral("MarkdownPreviewNoticeLabel"));
    m_previewNoticeLabel->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_previewNoticeLabel->setWordWrap(true);
    m_previewNoticeLabel->setTextFormat(Qt::RichText);
    noticeLayout->addWidget(m_previewNoticeLabel);
    noticeLayout->addStretch(1);
    m_previewStack->addWidget(m_previewNoticePage);
    m_previewStack->setCurrentWidget(m_preview);

    m_previewSplitter = new QSplitter(Qt::Vertical, m_previewPane);
    m_previewSplitter->setObjectName(
        QStringLiteral("PreviewDevToolsSplitter"));
    m_previewSplitter->setChildrenCollapsible(false);
    m_previewSplitter->setHandleWidth(1);
    m_previewSplitter->addWidget(m_previewStack);

    m_webDevTools = new QWebEngineView(m_previewSplitter);
    m_webDevTools->setObjectName(QStringLiteral("WebEngineDevTools"));
    m_webDevTools->setWindowTitle(
        tr("WebEngine 开发者工具"));
    m_previewSplitter->addWidget(m_webDevTools);
    m_previewSplitter->setStretchFactor(0, 3);
    m_previewSplitter->setStretchFactor(1, 1);
    m_webDevTools->hide();
    m_webPreview->page()->setDevToolsPage(m_webDevTools->page());

    m_editorPane->layout()->addWidget(m_editor);
    m_previewPane->layout()->addWidget(m_previewSplitter);

    m_splitter->addWidget(m_editorPane);
    m_splitter->addWidget(m_previewPane);
    m_splitter->setStretchFactor(0, 1);
    m_splitter->setStretchFactor(1, 1);
    m_splitter->setSizes({640, 640});

    QWidget* workspace = new QWidget(this);
    workspace->setObjectName(QStringLiteral("appRoot"));
    QGridLayout* workspaceLayout = new QGridLayout(workspace);
    m_workspaceLayout = workspaceLayout;
    workspaceLayout->setContentsMargins(0, 0, 0, 0);
    workspaceLayout->setSpacing(0);

    QWidget* tabStrip = new QWidget(workspace);
    tabStrip->setObjectName(QStringLiteral("DocumentTabStrip"));
    QHBoxLayout* tabStripLayout = new QHBoxLayout(tabStrip);
    tabStripLayout->setContentsMargins(0, 0, 4, 0);
    tabStripLayout->setSpacing(0);

    m_documentTabs = new QTabBar(tabStrip);
    m_documentTabs->setObjectName(QStringLiteral("DocumentTabs"));
    m_documentTabs->setDrawBase(false);
    m_documentTabs->setDocumentMode(true);
    m_documentTabs->setExpanding(false);
    m_documentTabs->setMovable(true);
    m_documentTabs->setTabsClosable(false);
    m_documentTabs->setUsesScrollButtons(true);
    m_documentTabs->setElideMode(Qt::ElideRight);
    m_documentTabs->setIconSize(QSize(14, 14));
    m_documentTabs->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_documentTabs, &QTabBar::customContextMenuRequested,
            this, &MarkdownEditorWindow::showDocumentTabContextMenu);
    tabStripLayout->addWidget(m_documentTabs, 1);

    m_aiComposerPanel = new QFrame(workspace);
    m_aiComposerPanel->setObjectName(QStringLiteral("AiComposerArea"));
    auto* aiComposerOuter = new QVBoxLayout(m_aiComposerPanel);
    aiComposerOuter->setContentsMargins(18, 8, 18, 14);
    aiComposerOuter->setSpacing(0);

    auto* aiComposer = new QFrame(m_aiComposerPanel);
    aiComposer->setObjectName(QStringLiteral("composerPanel"));
    auto* aiComposerLayout = new QVBoxLayout(aiComposer);
    aiComposerLayout->setContentsMargins(12, 8, 8, 6);
    aiComposerLayout->setSpacing(4);
    m_aiInput = new QPlainTextEdit(aiComposer);
    m_aiInput->setObjectName(QStringLiteral("composerInput"));
    m_aiInput->setPlaceholderText(
        tr("向 Nebula 提问，Enter 发送，Shift+Enter 换行…"));
    m_aiInput->setFrameShape(QFrame::NoFrame);
    m_aiInput->setFixedHeight(58);
    m_aiInput->installEventFilter(this);
    aiComposerLayout->addWidget(m_aiInput);

    auto* aiComposerBottom = new QHBoxLayout;
    aiComposerBottom->setSpacing(8);
    auto* aiHint = new QLabel(
        tr("Enter 发送  ·  Shift+Enter 换行"), aiComposer);
    aiHint->setObjectName(QStringLiteral("composerHint"));
    aiComposerBottom->addWidget(aiHint);
    aiComposerBottom->addStretch();
    m_aiSendButton = new QToolButton(aiComposer);
    m_aiSendButton->setObjectName(QStringLiteral("sendButton"));
    m_aiSendButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_aiSendButton->setFixedSize(34, 34);
    m_aiSendButton->setIconSize(QSize(16, 16));
    m_aiSendButton->setIcon(Nebula::Icons::icon(
        QStringLiteral("ic_fluent_send_20_regular"), 16,
        themeColor(QStringLiteral("appBackground"), "#0F1217")));
    m_aiSendButton->setToolTip(tr("发送"));
    connect(m_aiSendButton, &QToolButton::clicked, this, [this] {
        if (m_aiBusy) {
            if (m_aiClient) {
                m_aiClient->cancel();
            }
        } else {
            sendAiMessage();
        }
    });
    aiComposerBottom->addWidget(m_aiSendButton);
    aiComposerLayout->addLayout(aiComposerBottom);
    aiComposerOuter->addWidget(aiComposer);
    m_aiComposerPanel->hide();

    m_background = new ThemeBackgroundWidget(workspace);
    workspaceLayout->addWidget(tabStrip, 0, 0);
    workspaceLayout->addWidget(m_background, 1, 0);
    workspaceLayout->addWidget(m_splitter, 1, 0);
    workspaceLayout->addWidget(m_aiComposerPanel, 2, 0);
    workspaceLayout->setRowStretch(1, 1);
    setCentralWidget(workspace);
}

void MarkdownEditorWindow::createStatusBar()
{
    statusBar()->setSizeGripEnabled(false);
    statusBar()->showMessage(tr("就绪"));

    m_rendererLabel = new QLabel(this);
    m_rendererLabel->setObjectName(QStringLiteral("StatusLabel"));
    m_documentLabel = new QLabel(this);
    m_documentLabel->setObjectName(QStringLiteral("StatusLabel"));
    m_cursorLabel = new QLabel(this);
    m_cursorLabel->setObjectName(QStringLiteral("StatusLabel"));

    statusBar()->addPermanentWidget(m_rendererLabel);
    statusBar()->addPermanentWidget(m_documentLabel);
    statusBar()->addPermanentWidget(m_cursorLabel);
}

void MarkdownEditorWindow::setupDocumentTabs()
{
    auto* tab = new DocumentTab;
    tab->document = new QTextDocument;
    tab->document->setDocumentLayout(
        new QPlainTextDocumentLayout(tab->document));
    tab->document->setDefaultFont(m_editor->font());
    tab->highlighter = new MarkdownHighlighter(tab->document);
    tab->title = nextUntitledTitle();
    m_documents.append(tab);
    connectDocumentDirtyTracking(tab->document);
    m_editor->setDocument(tab->document);
    m_highlighter = tab->highlighter;
    m_documentTabs->addTab(tab->title);
    m_currentDocumentIndex = 0;
    m_documentTabs->setCurrentIndex(0);
    configureDocumentTab(0);
    updateDocumentTabPresentation(0);

    connect(m_documentTabs, &QTabBar::currentChanged,
            this, &MarkdownEditorWindow::activateDocumentTab);
    connect(m_documentTabs, &QTabBar::tabMoved,
            this, [this](int from, int to) {
                if (from < 0 || from >= m_documents.size()
                    || to < 0 || to >= m_documents.size()) {
                    return;
                }
                m_documents.move(from, to);
                m_currentDocumentIndex =
                    m_documentTabs->currentIndex();
                refreshOpenDocumentsDock();
            });
}

void MarkdownEditorWindow::showDocumentTabContextMenu(
    const QPoint& position)
{
    if (!m_documentTabs || m_documents.isEmpty()) {
        return;
    }
    int targetIndex = m_documentTabs->tabAt(position);
    if (targetIndex < 0 || targetIndex >= m_documents.size()) {
        targetIndex = m_currentDocumentIndex;
    }
    if (targetIndex < 0 || targetIndex >= m_documents.size()) {
        return;
    }
    m_documentTabs->setCurrentIndex(targetIndex);
    DocumentTab* targetTab = m_documents.at(targetIndex);
    const QString targetPath = targetTab->filePath;

    QMenu menu(this);
    menu.setObjectName(QStringLiteral("DocumentTabContextMenu"));
    QAction* closeAction = menu.addAction(tr("关闭标签页"));
    QAction* closeAllAction = menu.addAction(tr("关闭所有标签页"));
    QAction* closeOthersAction = menu.addAction(tr("关闭其他标签页"));
    QAction* closeLeftAction = menu.addAction(tr("关闭左侧标签页"));
    QAction* closeRightAction = menu.addAction(tr("关闭右侧标签页"));
    closeLeftAction->setEnabled(targetIndex > 0);
    closeRightAction->setEnabled(targetIndex + 1 < m_documents.size());
    closeOthersAction->setEnabled(m_documents.size() > 1);
    menu.addSeparator();
    QAction* copyPathAction = menu.addAction(tr("复制路径"));
    QAction* openPathAction = menu.addAction(tr("打开所在路径"));
    copyPathAction->setEnabled(!targetPath.isEmpty());
    openPathAction->setEnabled(
        !targetPath.isEmpty() && QFileInfo::exists(targetPath));

    connect(closeAction, &QAction::triggered, this, [this, targetIndex] {
        if (targetIndex >= 0 && targetIndex < m_documents.size()) {
            closeDocumentTab(targetIndex);
        }
    });
    connect(closeAllAction, &QAction::triggered, this, [this] {
        while (m_documents.size() > 1) {
            const int before = m_documents.size();
            closeDocumentTab(0);
            if (m_documents.size() == before) {
                return;
            }
        }
        if (m_documents.size() == 1) {
            closeDocumentTab(0);
        }
    });
    connect(closeOthersAction, &QAction::triggered,
            this, [this, targetTab] {
                while (m_documents.size() > 1) {
                    int keepIndex = m_documents.indexOf(targetTab);
                    if (keepIndex < 0) {
                        return;
                    }
                    const int closingIndex = keepIndex == 0 ? 1 : 0;
                    const int before = m_documents.size();
                    closeDocumentTab(closingIndex);
                    if (m_documents.size() == before) {
                        return;
                    }
                }
            });
    connect(closeLeftAction, &QAction::triggered,
            this, [this, targetTab] {
                while (true) {
                    const int keepIndex = m_documents.indexOf(targetTab);
                    if (keepIndex <= 0) {
                        return;
                    }
                    const int before = m_documents.size();
                    closeDocumentTab(0);
                    if (m_documents.size() == before) {
                        return;
                    }
                }
            });
    connect(closeRightAction, &QAction::triggered,
            this, [this, targetTab] {
                while (true) {
                    const int keepIndex = m_documents.indexOf(targetTab);
                    if (keepIndex < 0
                        || keepIndex + 1 >= m_documents.size()) {
                        return;
                    }
                    const int before = m_documents.size();
                    closeDocumentTab(m_documents.size() - 1);
                    if (m_documents.size() == before) {
                        return;
                    }
                }
            });
    connect(copyPathAction, &QAction::triggered, this,
            [this, targetPath] {
                QApplication::clipboard()->setText(
                    QDir::toNativeSeparators(targetPath));
                statusBar()->showMessage(tr("路径已复制"), 2000);
            });
    connect(openPathAction, &QAction::triggered, this,
            [this, targetPath] {
                openPathLocation(targetPath);
            });
    menu.exec(m_documentTabs->mapToGlobal(position));
}

void MarkdownEditorWindow::showOpenDocumentContextMenu(
    int row, const QPoint& position)
{
    if (row < 0 || row >= m_documents.size()) {
        return;
    }
    DocumentTab* targetTab = m_documents.at(row);
    const QString targetPath = targetTab->filePath;
    QMenu menu(this);
    menu.setObjectName(QStringLiteral("OpenDocumentsContextMenu"));
    QAction* closeAction = menu.addAction(tr("关闭标签页"));
    QAction* closeAllAction = menu.addAction(tr("关闭所有标签页"));
    QAction* closeBelowAction = menu.addAction(tr("关闭下方标签页"));
    QAction* closeAboveAction = menu.addAction(tr("关闭上方标签页"));
    closeBelowAction->setEnabled(row + 1 < m_documents.size());
    closeAboveAction->setEnabled(row > 0);
    menu.addSeparator();
    QAction* openPathAction = menu.addAction(tr("打开所在路径"));
    openPathAction->setEnabled(
        !targetPath.isEmpty() && QFileInfo::exists(targetPath));

    connect(closeAction, &QAction::triggered, this, [this, targetTab] {
        const int index = m_documents.indexOf(targetTab);
        if (index >= 0) {
            closeDocumentTab(index);
        }
    });
    connect(closeAllAction, &QAction::triggered, this, [this] {
        while (m_documents.size() > 1) {
            const int before = m_documents.size();
            closeDocumentTab(0);
            if (m_documents.size() == before) {
                return;
            }
        }
        if (m_documents.size() == 1) {
            closeDocumentTab(0);
        }
    });
    connect(closeBelowAction, &QAction::triggered,
            this, [this, targetTab] {
                while (true) {
                    const int index = m_documents.indexOf(targetTab);
                    if (index < 0 || index + 1 >= m_documents.size()) {
                        return;
                    }
                    const int before = m_documents.size();
                    closeDocumentTab(index + 1);
                    if (m_documents.size() == before) {
                        return;
                    }
                }
            });
    connect(closeAboveAction, &QAction::triggered,
            this, [this, targetTab] {
                while (true) {
                    const int index = m_documents.indexOf(targetTab);
                    if (index <= 0) {
                        return;
                    }
                    const int before = m_documents.size();
                    closeDocumentTab(0);
                    if (m_documents.size() == before) {
                        return;
                    }
                }
            });
    connect(openPathAction, &QAction::triggered, this,
            [this, targetPath] {
                openPathLocation(targetPath);
            });
    menu.exec(position);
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

QString MarkdownEditorWindow::nextUntitledTitle()
{
    return tr("未命名 %1.md").arg(m_untitledSequence++);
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
    auto* tab = new DocumentTab;
    tab->document = new QTextDocument;
    tab->document->setDocumentLayout(
        new QPlainTextDocumentLayout(tab->document));
    tab->document->setDefaultFont(m_editor->font());
    tab->type = type;
    tab->conversationId = conversationId;
    tab->filePath = filePath;
    tab->savedContent = content;
    tab->loading = loading;
    if (type == DocumentTabType::AiConversation) {
        tab->title = tr("NEBULA");
    } else if (type == DocumentTabType::Settings) {
        tab->title = tr("设置");
    } else {
        tab->title = title.isEmpty()
            ? (filePath.isEmpty()
                   ? nextUntitledTitle()
                   : QFileInfo(filePath).fileName())
            : title;
    }
    tab->document->setPlainText(content);

    m_documents.append(tab);
    connectDocumentDirtyTracking(tab->document);
    const int index = m_documents.size() - 1;
    m_documentTabs->addTab(tab->title);
    configureDocumentTab(index);
    if (activate) {
        m_documentTabs->setCurrentIndex(index);
    }
    updateDocumentTabPresentation(index);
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
                for (int index = 0; index < m_documents.size(); ++index) {
                    if (m_documents.at(index)->document == document) {
                        tabIndex = index;
                        break;
                    }
                }
                if (tabIndex < 0 || tabIndex != m_currentDocumentIndex) {
                    return;
                }
                DocumentTab* tab = m_documents.at(tabIndex);
                if (tab->loading
                    || tab->type != DocumentTabType::Markdown) {
                    return;
                }
                m_dirty = true;
                tab->filePath = m_currentFile;
                tab->dirty = true;
                updateDocumentTabPresentation(tabIndex);
                updateWindowTitle();
            });
}

void MarkdownEditorWindow::configureDocumentTab(int index)
{
    if (!m_documentTabs || index < 0 || index >= m_documents.size()) {
        return;
    }
    DocumentTab* tab = m_documents.at(index);
    const QString iconName =
        tab->type == DocumentTabType::AiConversation
        ? QStringLiteral("ic_fluent_sparkle_20_regular")
        : (tab->type == DocumentTabType::Settings
               ? QStringLiteral("ic_fluent_settings_20_regular")
               : QStringLiteral("ic_fluent_document_markdown_20_regular"));
    m_documentTabs->setTabIcon(
        index, themedIcon(iconName, 14));

    auto* closeButton = new QToolButton(m_documentTabs);
    closeButton->setObjectName(QStringLiteral("TabCloseButton"));
    closeButton->setAutoRaise(true);
    closeButton->setIconSize(QSize(12, 12));
    closeButton->setToolTip(tr("关闭标签页"));
    closeButton->setIcon(themedIcon(
        QStringLiteral("ic_fluent_dismiss_12_regular"), 12));
    m_documentTabs->setTabButton(
        index, QTabBar::RightSide, closeButton);
    tab->closeButton = closeButton;
    connect(closeButton, &QToolButton::clicked, this, [this, tab] {
        const int currentIndex = m_documents.indexOf(tab);
        if (currentIndex >= 0) {
            closeDocumentTab(currentIndex);
        }
    });
}

void MarkdownEditorWindow::refreshDocumentTabIcons()
{
    if (!m_documentTabs) {
        return;
    }
    const QIcon documentIcon = themedIcon(
        QStringLiteral("ic_fluent_document_markdown_20_regular"), 14);
    const QIcon aiIcon = themedIcon(
        QStringLiteral("ic_fluent_sparkle_20_regular"), 14);
    const QIcon settingsIcon = themedIcon(
        QStringLiteral("ic_fluent_settings_20_regular"), 14);
    const QIcon closeIcon = themedIcon(
        QStringLiteral("ic_fluent_dismiss_12_regular"), 12);
    if (auto* historyList =
            dynamic_cast<ClosableListWidget*>(m_aiHistoryList)) {
        historyList->setCloseIcon(closeIcon);
    }
    if (auto* documentsList =
            dynamic_cast<ClosableListWidget*>(m_openDocumentsList)) {
        documentsList->setCloseIcon(closeIcon);
    }
    for (int index = 0; index < m_documents.size(); ++index) {
        DocumentTab* tab = m_documents.at(index);
        m_documentTabs->setTabIcon(
            index,
            tab->type == DocumentTabType::AiConversation
                ? aiIcon
                : (tab->type == DocumentTabType::Settings
                       ? settingsIcon : documentIcon));
        if (tab->closeButton) {
            tab->closeButton->setIcon(closeIcon);
        }
    }
}

void MarkdownEditorWindow::storeActiveDocumentState()
{
    if (m_currentDocumentIndex < 0
        || m_currentDocumentIndex >= m_documents.size()) {
        return;
    }
    DocumentTab* tab = m_documents.at(m_currentDocumentIndex);
    tab->filePath = m_currentFile;
    tab->savedContent = m_savedContent;
    tab->dirty = m_dirty;
    tab->cursorPosition = m_editor->textCursor().position();
    tab->scrollValue = m_editor->verticalScrollBar()->value();
    updateDocumentTabPresentation(m_currentDocumentIndex);
}

void MarkdownEditorWindow::activateDocumentTab(int index)
{
    if (index < 0 || index >= m_documents.size()) {
        return;
    }
    if (index == m_currentDocumentIndex) {
        return;
    }

    storeActiveDocumentState();
    DocumentTab* tab = m_documents.at(index);
    m_switchingDocument = true;
    m_editor->setDocument(tab->document);
    if (!tab->loading && !tab->highlighter
        && tab->document->characterCount()
            <= kSyntaxHighlightCharacterLimit) {
        tab->highlighter = new MarkdownHighlighter(tab->document);
    }
    m_highlighter = tab->highlighter;
    m_currentDocumentIndex = index;
    m_currentFile = tab->filePath;
    m_savedContent = tab->savedContent;
    m_dirty = tab->dirty;
    const bool aiConversation =
        tab->type == DocumentTabType::AiConversation;
    const bool settingsTab =
        tab->type == DocumentTabType::Settings;
    const bool markdownDocument =
        tab->type == DocumentTabType::Markdown;
    m_editor->setReadOnly(!markdownDocument || tab->loading);
    if (m_aiComposerPanel) {
        m_aiComposerPanel->setVisible(aiConversation);
    }
    if (m_splitter) {
        m_splitter->setVisible(!settingsTab);
    }
    if (m_settingsPage) {
        m_settingsPage->setVisible(settingsTab);
    }
    if (m_editorHeaderLayout && m_editorHeaderLayout->parentWidget()) {
        m_editorHeaderLayout->parentWidget()->setVisible(markdownDocument);
    }
    if (m_saveAction) {
        m_saveAction->setEnabled(markdownDocument);
    }
    if (m_saveAsAction) {
        m_saveAsAction->setEnabled(markdownDocument);
    }
    if (aiConversation) {
        int conversationIndex = -1;
        for (int candidate = 0;
             candidate < m_aiConversations.size(); ++candidate) {
            if (m_aiConversations.at(candidate).id
                == tab->conversationId) {
                conversationIndex = candidate;
                break;
            }
        }
        if (conversationIndex >= 0) {
            m_aiConversationIndex = conversationIndex;
        }
        refreshAiHistoryList();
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
    m_pendingWebHeading = -1;
    m_largePreviewPlaceholderShown = false;
    m_largeOutlinePlaceholderShown = false;
    m_qmlPreviewHtml.clear();
    updateWindowTitle();
    updateDocumentStatus();
    updateCursorStatus();
    refreshOpenDocumentsDock();
    if (aiConversation) {
        refreshAiTranscript(false);
        m_aiInput->setFocus();
    } else if (settingsTab) {
        if (m_settingsPage) {
            m_settingsPage->setFocus();
        }
    } else {
        m_previewStale = true;
        if (tab->loading) {
            if (m_backend == MarkdownRenderer::Backend::WebEngine
                && !tab->loadContent.isEmpty()) {
                startFastPreviewFromSource(
                    tab->loadContent,
                    tab->loadContent.size()
                        <= kAutomaticPreviewCharacterLimit);
            }
            showLoadingDocumentPreviewHint(
                tab->loadOffset * 100 / qMax(1, tab->loadContent.size()));
        } else if (isPreviewVisible()) {
            if (m_editor->document()->characterCount()
                > kAutomaticPreviewCharacterLimit) {
                if (m_backend == MarkdownRenderer::Backend::WebEngine) {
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
    if (index < 0 || index >= m_documents.size()) {
        return;
    }
    const DocumentTabType closingType = m_documents.at(index)->type;
    const bool markdownTab = closingType == DocumentTabType::Markdown;
    if (index != m_currentDocumentIndex) {
        activateDocumentTab(index);
    }
    if (markdownTab && !maybeSave()) {
        return;
    }

    if (m_documents.size() == 1) {
        DocumentTab* tab = m_documents.first();
        m_switchingDocument = true;
        m_editor->clear();
        m_switchingDocument = false;
        tab->filePath.clear();
        tab->savedContent.clear();
        tab->title = nextUntitledTitle();
        tab->type = DocumentTabType::Markdown;
        tab->conversationId.clear();
        tab->dirty = false;
        tab->cursorPosition = 0;
        tab->scrollValue = 0;
        m_currentFile.clear();
        m_savedContent.clear();
        m_dirty = false;
        m_editor->setReadOnly(false);
        if (m_aiComposerPanel) {
            m_aiComposerPanel->hide();
        }
        if (m_splitter) {
            m_splitter->show();
        }
        if (m_editorHeaderLayout && m_editorHeaderLayout->parentWidget()) {
            m_editorHeaderLayout->parentWidget()->show();
        }
        if (m_settingsPage) {
            m_settingsPage->hide();
            m_settingsPage->deleteLater();
            m_settingsPage = nullptr;
        }
        if (m_saveAction) {
            m_saveAction->setEnabled(true);
        }
        if (m_saveAsAction) {
            m_saveAsAction->setEnabled(true);
        }
        configureDocumentTab(0);
        updateDocumentTabPresentation(0);
        updateWindowTitle();
        updateDocumentStatus();
        renderPreview();
        return;
    }

    const int nextIndex =
        index + 1 < m_documents.size() ? index + 1 : index - 1;
    activateDocumentTab(nextIndex);

    DocumentTab* closing = m_documents.takeAt(index);
    {
        const QSignalBlocker blocker(m_documentTabs);
        m_documentTabs->removeTab(index);
        m_currentDocumentIndex = m_documentTabs->currentIndex();
    }
    delete closing->document;
    delete closing;
    if (closingType == DocumentTabType::Settings && m_settingsPage) {
        m_settingsPage->hide();
        m_settingsPage->deleteLater();
        m_settingsPage = nullptr;
    }
    updateWindowTitle();
    updateDocumentStatus();
    updateCursorStatus();
    refreshOpenDocumentsDock();
    m_previewStale = true;
    m_largePreviewPlaceholderShown = false;
    if (isPreviewVisible()) {
        if (m_editor->document()->characterCount()
            > kAutomaticPreviewCharacterLimit) {
            if (m_backend == MarkdownRenderer::Backend::WebEngine) {
                renderPreview();
            } else {
                showLargeDocumentPreviewHint();
            }
        } else {
            renderPreview();
        }
    }
}

void MarkdownEditorWindow::updateDocumentTabPresentation(int index)
{
    if (!m_documentTabs || index < 0 || index >= m_documents.size()) {
        return;
    }
    const DocumentTab* tab = m_documents.at(index);
    const QString title = tab->title.isEmpty()
        ? tr("未命名.md") : tab->title;
    m_documentTabs->setTabText(
        index, tab->dirty ? title + QStringLiteral(" *") : title);
    if (tab->type == DocumentTabType::AiConversation) {
        const Conversation* conversation = nullptr;
        for (const Conversation& candidate : m_aiConversations) {
            if (candidate.id == tab->conversationId) {
                conversation = &candidate;
                break;
            }
        }
        m_documentTabs->setTabToolTip(
            index, conversation && !conversation->title.isEmpty()
                ? tr("NEBULA AI 对话\n%1").arg(conversation->title)
                : tr("NEBULA AI 对话"));
    } else if (tab->type == DocumentTabType::Settings) {
        m_documentTabs->setTabToolTip(index, tr("程序设置"));
    } else {
        m_documentTabs->setTabToolTip(
            index, tab->filePath.isEmpty()
                ? tr("%1\n尚未保存").arg(title)
                : QDir::toNativeSeparators(tab->filePath));
    }
    refreshOpenDocumentsDock();
}

void MarkdownEditorWindow::refreshOpenDocumentsDock()
{
    if (!m_openDocumentsList || m_refreshingOpenDocuments) {
        return;
    }
    m_refreshingOpenDocuments = true;
    const QSignalBlocker blocker(m_openDocumentsList);
    m_openDocumentsList->clear();
    const QIcon markdownIcon = themedIcon(
        QStringLiteral("ic_fluent_document_markdown_20_regular"), 14);
    const QIcon aiIcon = themedIcon(
        QStringLiteral("ic_fluent_sparkle_20_regular"), 14);
    const QIcon settingsIcon = themedIcon(
        QStringLiteral("ic_fluent_settings_20_regular"), 14);
    for (int index = 0; index < m_documents.size(); ++index) {
        const DocumentTab* tab = m_documents.at(index);
        const bool aiConversation =
            tab->type == DocumentTabType::AiConversation;
        const bool settingsTab =
            tab->type == DocumentTabType::Settings;
        auto* item = new QListWidgetItem(
            settingsTab ? settingsIcon
                        : (aiConversation ? aiIcon : markdownIcon),
            tab->dirty ? tab->title + QStringLiteral(" *") : tab->title,
            m_openDocumentsList);
        item->setToolTip(
            settingsTab
                ? tr("程序设置")
            : (aiConversation
                ? tr("NEBULA AI 对话")
            : (tab->filePath.isEmpty()
                ? tr("%1\n尚未保存").arg(tab->title)
                : QDir::toNativeSeparators(tab->filePath))));
    }
    m_openDocumentsList->setCurrentRow(m_currentDocumentIndex);
    m_refreshingOpenDocuments = false;
}

void MarkdownEditorWindow::applyHighlighterTheme()
{
    if (!m_highlighter) {
        return;
    }
    m_highlighter->setThemePalette(
        themeColor(QStringLiteral("appText"), "#E8EDF5"),
        themeColor(QStringLiteral("appAccent"), "#84B4FF"),
        themeColor(QStringLiteral("appTextMuted"), "#9AA7B8"),
        themeColor(QStringLiteral("appCodeText"), "#F9A8D4"),
        themeColor(QStringLiteral("appSuccess"), "#76D7B3"),
        themeColor(QStringLiteral("appCodeSurface"), "#111827"));
}

bool MarkdownEditorWindow::maybeSaveAll()
{
    for (int index = 0; index < m_documents.size(); ++index) {
        if (!m_documents.at(index)->dirty) {
            continue;
        }
        activateDocumentTab(index);
        if (!maybeSave()) {
            return false;
        }
    }
    return true;
}

QString MarkdownEditorWindow::sessionFilePath() const
{
    const QString overridePath =
        qEnvironmentVariable("NEBULA_MARKDOWN_SESSION_FILE").trimmed();
    if (!overridePath.isEmpty()) {
        return overridePath;
    }
    const QString directory =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return QDir(directory).filePath(QStringLiteral("open-tabs.json"));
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

    QJsonArray tabs;
    int activeSavedTab = 0;
    for (int index = 0; index < m_documents.size(); ++index) {
        const DocumentTab* tab = m_documents.at(index);
        if (tab->type == DocumentTabType::Settings) {
            continue;
        }
        if (index == m_currentDocumentIndex) {
            activeSavedTab = tabs.size();
        }
        QJsonObject object;
        object.insert(
            QStringLiteral("type"),
            tab->type == DocumentTabType::AiConversation
                ? QStringLiteral("ai") : QStringLiteral("markdown"));
        object.insert(QStringLiteral("conversationId"), tab->conversationId);
        object.insert(QStringLiteral("title"), tab->title);
        object.insert(QStringLiteral("filePath"), tab->filePath);
        const bool needsStoredContent =
            tab->type == DocumentTabType::Markdown
            && (tab->dirty || tab->filePath.isEmpty());
        if (needsStoredContent) {
            object.insert(QStringLiteral("content"),
                          tab->document->toPlainText());
            object.insert(QStringLiteral("savedContent"),
                          tab->savedContent);
        }
        object.insert(QStringLiteral("cursor"), tab->cursorPosition);
        object.insert(QStringLiteral("scroll"), tab->scrollValue);
        object.insert(QStringLiteral("dirty"), tab->dirty);
        tabs.append(object);
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), 2);
    root.insert(QStringLiteral("activeTab"), activeSavedTab);
    root.insert(QStringLiteral("layoutMode"),
                static_cast<int>(m_layoutMode));
    root.insert(
        QStringLiteral("themeId"),
        DesignThemeManager::instance()->currentThemeId());
    root.insert(
        QStringLiteral("windowState"),
        QString::fromLatin1(saveState(4).toBase64()));
    root.insert(
        QStringLiteral("windowGeometry"),
        QString::fromLatin1(saveGeometry().toBase64()));
    root.insert(QStringLiteral("tabs"), tabs);

    const QString path = sessionFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.commit();
}

bool MarkdownEditorWindow::restoreSession()
{
    if (!sessionPersistenceEnabled()) {
        return false;
    }
    QFile file(sessionFilePath());
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        return false;
    }
    const QJsonObject root = document.object();
    const QJsonArray tabs = root.value(QStringLiteral("tabs")).toArray();
    if (tabs.isEmpty()) {
        return false;
    }

    clearDocumentTabs();
    int maximumUntitled = 0;
    {
        const QSignalBlocker blocker(m_documentTabs);
        for (const QJsonValue& value : tabs) {
            const QJsonObject object = value.toObject();
            const bool aiConversation =
                object.value(QStringLiteral("type")).toString()
                == QStringLiteral("ai");
            const QString conversationId =
                object.value(QStringLiteral("conversationId")).toString();
            const QString title = object.value(QStringLiteral("title")).toString();
            const QString filePath =
                object.value(QStringLiteral("filePath")).toString();
            QString content =
                object.value(QStringLiteral("content")).toString();
            QString savedContent =
                object.value(QStringLiteral("savedContent")).toString();
            bool dirty = object.value(QStringLiteral("dirty")).toBool();

            if (aiConversation) {
                const Conversation* conversation = nullptr;
                for (const Conversation& candidate : m_aiConversations) {
                    if (candidate.id == conversationId) {
                        conversation = &candidate;
                        break;
                    }
                }
                content = conversation
                    ? buildAiTranscript(*conversation)
                    : QStringLiteral("# NEBULA\n\n");
                savedContent = content;
                dirty = false;
            } else if (!filePath.isEmpty() && QFile::exists(filePath)) {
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
                aiConversation
                    ? DocumentTabType::AiConversation
                    : DocumentTabType::Markdown,
                aiConversation ? conversationId : QString(),
                chunkedLoad);
            DocumentTab* tab = m_documents.at(index);
            tab->savedContent = savedContent;
            tab->dirty = dirty;
            if (chunkedLoad) {
                tab->loadContent = content;
                tab->loadOffset =
                    qMin(content.size(), kInitialLoadChunkCharacters);
                tab->loadSerial = m_nextLoadSerial++;
                const quint64 loadSerial = tab->loadSerial;
                QTimer::singleShot(0, this, [this, loadSerial] {
                    continueLargeDocumentLoad(loadSerial);
                });
            }
            tab->cursorPosition =
                object.value(QStringLiteral("cursor")).toInt();
            tab->scrollValue =
                object.value(QStringLiteral("scroll")).toInt();
            updateDocumentTabPresentation(index);

            if (!aiConversation) {
                const QRegularExpressionMatch untitled =
                    QRegularExpression(
                        QStringLiteral("^未命名\\s+(\\d+)\\.md$"))
                        .match(title);
                if (untitled.hasMatch()) {
                    maximumUntitled =
                        qMax(maximumUntitled, untitled.captured(1).toInt());
                }
            }
        }
    }
    m_untitledSequence = qMax(m_untitledSequence, maximumUntitled + 1);

    const QString sessionTheme =
        root.value(QStringLiteral("themeId")).toString();
    if (!sessionTheme.isEmpty()
        && !qApp->property(
               "nebula.markdownEditor.themeOverride").toBool()
        && sessionTheme
            != DesignThemeManager::instance()->currentThemeId()) {
        DesignThemeManager::instance()->selectTheme(sessionTheme);
    }
    const QByteArray windowGeometry = QByteArray::fromBase64(
        root.value(QStringLiteral("windowGeometry")).toString().toLatin1());
    if (!windowGeometry.isEmpty()) {
        restoreGeometry(windowGeometry);
    }
    const QByteArray windowState = QByteArray::fromBase64(
        root.value(QStringLiteral("windowState")).toString().toLatin1());
    if (!windowState.isEmpty()) {
        restoreState(windowState, 4);
    }

    const int activeTab = qBound(
        0,
        root.value(QStringLiteral("activeTab")).toInt(),
        m_documents.size() - 1);
    m_currentDocumentIndex = -1;
    {
        // QTabBar 通常已经自动指向恢复后的第一个标签；如果再次设置相同索引，
        // currentChanged 不会发出，当前文档和语法高亮器就会保持未初始化状态。
        const QSignalBlocker blocker(m_documentTabs);
        m_documentTabs->setCurrentIndex(activeTab);
    }
    activateDocumentTab(activeTab);
    const int layoutMode = qBound(
        0, root.value(QStringLiteral("layoutMode")).toInt(),
        static_cast<int>(LayoutMode::Split));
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

    {
        const QSignalBlocker blocker(m_documentTabs);
        while (m_documentTabs->count() > 0) {
            m_documentTabs->removeTab(m_documentTabs->count() - 1);
        }
        for (DocumentTab* tab : m_documents) {
            delete tab->document;
            delete tab;
        }
        m_documents.clear();
        m_currentDocumentIndex = -1;
    }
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

void MarkdownEditorWindow::applyLayoutMode(LayoutMode mode)
{
    m_layoutMode = mode;
    const bool showEditor =
        mode == LayoutMode::Edit || mode == LayoutMode::Split;
    const bool showPreview =
        mode == LayoutMode::Preview || mode == LayoutMode::Split;

    const QSignalBlocker editBlocker(m_editModeAction);
    const QSignalBlocker previewBlocker(m_previewModeAction);
    const QSignalBlocker splitBlocker(m_splitModeAction);
    m_editModeAction->setChecked(mode == LayoutMode::Edit);
    m_previewModeAction->setChecked(mode == LayoutMode::Preview);
    m_splitModeAction->setChecked(mode == LayoutMode::Split);

    if (m_currentDocumentIndex >= 0
        && m_currentDocumentIndex < m_documents.size()
        && m_documents.at(m_currentDocumentIndex)->type
            == DocumentTabType::Settings) {
        if (m_splitter) {
            m_splitter->hide();
        }
        if (m_settingsPage) {
            m_settingsPage->show();
        }
        statusBar()->showMessage(tr("设置页不套用编辑布局"), 1800);
        return;
    }
    if (m_settingsPage) {
        m_settingsPage->hide();
    }
    if (m_splitter) {
        m_splitter->show();
    }
    if (m_editorPane) {
        m_editorPane->setVisible(showEditor);
    }
    if (m_previewPane) {
        m_previewPane->setVisible(showPreview);
    }
    if (showEditor && showPreview) {
        m_splitter->setSizes({640, 640});
    } else if (showEditor) {
        m_splitter->setSizes({1, 0});
    } else if (showPreview) {
        m_splitter->setSizes({0, 1});
    }
    if (showPreview) {
        if (m_previewStale
            && m_editor->document()->characterCount()
                > kAutomaticPreviewCharacterLimit) {
            if (m_backend == MarkdownRenderer::Backend::WebEngine) {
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
        mode == LayoutMode::Edit
            ? tr("编辑模式")
            : (mode == LayoutMode::Preview
                   ? tr("预览模式") : tr("分屏模式"));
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
        ? qBound(190, qRound(theme->panelOpacity() * 2.55), 245)
        : 255;
    const QString paneSurface = rgbaColor(surface, panelAlpha);
    const QString editorSurface = rgbaColor(input, panelAlpha);
    const QString toolbarSurface = rgbaColor(raised, qMax(panelAlpha, 235));
    const QString chromeSurface = rgbaColor(chromeBackground, panelAlpha);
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
    stylesheet += QStringLiteral(R"QSS(
QMainWindow#MarkdownEditorWindow { background: @ROOT_BG@; color: @TEXT@; }
QWidget#appRoot { background: transparent; }
QMenuBar { background: @TOOLBAR_BG@; color: @TEXT@; border-bottom: 1px solid @BORDER@; padding: 1px 4px; }
QMenuBar::item { padding: 3px 8px; background: transparent; border-radius: 4px; }
QMenuBar::item:selected { background: @HOVER@; }
QMenu { background: @RAISED@; color: @TEXT@; border: 1px solid @BORDER@; padding: 4px; }
QMenu::item { padding: 4px 24px 4px 20px; border-radius: 4px; min-height: 18px; }
QMenu::item:selected { background: @SELECTION@; color: @TEXT@; }
QMenu::separator { height: 1px; background: @BORDER@; margin: 4px 7px; }
QToolBar { background: @TOOLBAR_BG@; border: 0; border-bottom: 1px solid @BORDER@; spacing: 1px; padding: 2px 5px; }
QToolBar#FileToolBar { background: @CHROME_BG@; border-bottom: 1px solid @BORDER@; spacing: 0; padding: 0 2px; }
QToolBar#FileToolBar QToolButton::menu-indicator { image: none; width: 0; height: 0; }
QToolButton#NavigationPaneToggleButton { background: transparent; border: 1px solid transparent; border-radius: 4px; padding: 0; }
QToolButton#NavigationPaneToggleButton:hover { background: @HOVER@; border-color: @BORDER@; }
QToolBar#SourceFormatToolBar { background: transparent; border: 0; spacing: 0; padding: 0; }
QToolBar#SourceFormatToolBar QToolButton { padding: 0 1px; min-height: 16px; min-width: 16px; font-family: @SANS@; font-size: @SMALL_SIZE@; }
QToolBar#SourceFormatToolBar::separator { width: 1px; background: @BORDER@; margin: 4px 2px; }
QToolBar#SourceFormatToolBar QToolBarExtension { padding: 0; }
QWidget#DocumentTabStrip { background: @TOOLBAR_BG@; border-bottom: 1px solid @BORDER@; }
QTabBar#DocumentTabs { background: transparent; }
QTabBar#DocumentTabs::tab { background: @RAISED@; color: @MUTED@; border: 1px solid @BORDER@; border-radius: 0; padding: 3px 7px; margin: 0; min-width: 100px; max-width: 220px; }
QTabBar#DocumentTabs::tab:hover { background: @HOVER@; color: @TEXT@; }
QTabBar#DocumentTabs::tab:selected { background: @PANE_BG@; color: @TEXT@; border-color: @ACCENT@ @BORDER@ @PANE_BG@ @BORDER@; }
QTabBar#qt_dockwidget_tabbar, QMainWindow > QTabBar { background: @TOOLBAR_BG@; color: @MUTED@; }
QTabBar#qt_dockwidget_tabbar::tab, QMainWindow > QTabBar::tab { background: @RAISED@; color: @MUTED@; border: 1px solid @BORDER@; border-bottom-color: @BORDER_STRONG@; border-radius: 0; padding: 6px 14px; margin: 0 1px 0 0; min-width: 64px; }
QTabBar#qt_dockwidget_tabbar::tab:hover, QMainWindow > QTabBar::tab:hover { background: @HOVER@; color: @TEXT@; }
QTabBar#qt_dockwidget_tabbar::tab:selected, QMainWindow > QTabBar::tab:selected { background: @PANE_BG@; color: @TEXT@; border-top-color: @ACCENT@; border-bottom-color: @PANE_BG@; }
QToolButton#TabCloseButton { background: transparent; border: 0; border-radius: 2px; padding: 0; margin: 0 1px; min-width: 14px; min-height: 14px; }
QToolButton#TabCloseButton:hover { background: @SELECTION@; }
QToolButton#EditModeButton, QToolButton#PreviewModeButton, QToolButton#SplitModeButton { background: transparent; color: @MUTED@; border: 1px solid transparent; border-radius: 3px; padding: 2px 7px; min-height: 20px; }
QToolButton#EditModeButton:hover, QToolButton#PreviewModeButton:hover, QToolButton#SplitModeButton:hover { background: @HOVER@; color: @TEXT@; border-color: @BORDER@; }
QToolButton#EditModeButton:checked, QToolButton#PreviewModeButton:checked, QToolButton#SplitModeButton:checked { background: @SELECTION@; color: @TEXT@; border-color: transparent; }
QMainWindow::separator { background: @BORDER_STRONG@; width: 2px; height: 2px; }
QDockWidget#NotebookDock, QDockWidget#OutlineDock, QDockWidget#AIConversationDock, QDockWidget#OpenDocumentsDock { color: @TEXT@; background: @PANE_BG@; border: 1px solid @BORDER_STRONG@; }
QDockWidget#NotebookDock::title, QDockWidget#OutlineDock::title, QDockWidget#AIConversationDock::title, QDockWidget#OpenDocumentsDock::title { background: @TOOLBAR_BG@; color: @MUTED@; border-bottom: 1px solid @BORDER_STRONG@; padding: 4px 8px; text-align: left; }
QToolBar#NavigationActivityBar { background: @TOOLBAR_BG@; border: 0; border-right: 1px solid @BORDER@; padding: 6px 2px; spacing: 4px; }
QToolBar#NavigationActivityBar QToolButton { background: transparent; border: 0; border-left: 2px solid transparent; border-radius: 0; padding: 4px; min-width: 30px; min-height: 30px; }
QToolBar#NavigationActivityBar QToolButton:hover { background: @HOVER@; }
QToolBar#NavigationActivityBar QToolButton:checked { background: @SELECTION@; border-left-color: @ACCENT@; }
QFrame#AiComposerArea { background: @TOOLBAR_BG@; border-top: 1px solid @BORDER@; }
QToolButton#sendButton { min-width: 34px; max-width: 34px; min-height: 34px; max-height: 34px; }
QTreeWidget#HeadingOutline { background: @PANE_BG@; color: @TEXT@; border: 0; padding: 6px; outline: 0; }
QTreeWidget#HeadingOutline::item { min-height: 22px; padding: 2px 4px; border-radius: 4px; }
QTreeWidget#HeadingOutline::item:hover { background: @HOVER@; }
QTreeWidget#HeadingOutline::item:selected { background: @SELECTION@; color: @TEXT@; }
QTreeWidget#NotebookTree { background: @PANE_BG@; color: @TEXT@; border: 0; padding: 6px; outline: 0; }
QTreeWidget#NotebookTree::item { min-height: 22px; padding: 2px 4px; border-radius: 4px; }
QTreeWidget#NotebookTree::item:hover { background: @HOVER@; }
QTreeWidget#NotebookTree::item:selected { background: @SELECTION@; color: @TEXT@; }
QListWidget#OpenDocumentsList { background: @PANE_BG@; color: @TEXT@; border: 0; padding: 5px; outline: 0; }
QListWidget#OpenDocumentsList::item { min-height: 23px; padding: 2px 5px; border-radius: 4px; }
QListWidget#OpenDocumentsList::item:hover { background: @HOVER@; }
QListWidget#OpenDocumentsList::item:selected { background: @SELECTION@; color: @TEXT@; }
QToolButton { background: transparent; color: @MUTED@; border: 1px solid transparent; border-radius: 4px; padding: 2px 6px; min-height: 18px; }
QToolButton:hover { background: @HOVER@; color: @TEXT@; border-color: @BORDER@; }
QToolButton:pressed, QToolButton:checked { background: @SELECTION@; color: @TEXT@; }
QFrame#EditorPane { background: @PANE_BG@; border: 0; }
QWidget#PaneHeader { background: @HEADER_BG@; border-bottom: 1px solid @BORDER@; min-height: 34px; max-height: 34px; }
QPlainTextEdit#MarkdownEditor { background: @EDITOR_BG@; color: @TEXT@; font-family: @MONO@; font-size: @CODE_SIZE@; border: 0; padding: 12px 10px; selection-background-color: @SELECTION@; selection-color: @TEXT@; }
QTextBrowser#MarkdownPreview { background: @PANE_BG@; color: @TEXT@; border: 0; padding: 8px 16px 22px 16px; selection-background-color: @SELECTION@; selection-color: @TEXT@; }
QWebEngineView#WebMarkdownPreview, QQuickWidget#QmlMarkdownPreview, QStackedWidget#MarkdownPreviewStack { background: @PANE_BG@; border: 0; }
QSplitter::handle { background: @BORDER@; }
QStatusBar { background: @CHROME_BG@; color: @MUTED@; border-top: 1px solid @BORDER@; }
QLabel#StatusLabel { color: @MUTED@; padding: 0 7px; border-left: 1px solid @BORDER@; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px 1px; }
QScrollBar::handle:vertical { background: @SCROLLBAR@; min-height: 30px; border-radius: 4px; margin: 0 1px; }
QScrollBar::handle:vertical:hover { background: @SCROLLBAR_HOVER@; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 1px 2px; }
QScrollBar::handle:horizontal { background: @SCROLLBAR@; min-width: 30px; border-radius: 4px; margin: 1px 0; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }
)QSS");
    stylesheet.replace(QStringLiteral("@ROOT_BG@"), rootBackground);
    stylesheet.replace(QStringLiteral("@TOOLBAR_BG@"), toolbarSurface);
    stylesheet.replace(QStringLiteral("@CHROME_BG@"), chromeSurface);
    stylesheet.replace(QStringLiteral("@PANE_BG@"), paneSurface);
    stylesheet.replace(QStringLiteral("@HEADER_BG@"),
                       rgbaColor(raised, qMax(panelAlpha, 238)));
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
    m_editor->setThemeColors(
        hover.alpha() == 0 ? raised : hover,
        muted,
        accent);
    if (m_previewNoticeLabel) {
        m_previewNoticeLabel->setStyleSheet(
            QStringLiteral(
                "QLabel#MarkdownPreviewNoticeLabel{"
                "color:%1;background:transparent;"
                "font-family:'%2';font-size:%3;line-height:1.7;}")
                .arg(text.name(), sansFamily, bodySize));
    }

    if (m_background) {
        m_background->refreshFromTheme();
    }
    if (m_windowBorderOverlay) {
        m_windowBorderOverlay->update();
        m_windowBorderOverlay->raise();
    }
    if (m_webPreview && m_webPreview->page()) {
        m_webPreview->page()->setBackgroundColor(surface);
        m_webPreviewShellDirty = true;
    }
    refreshActionIcons();
    m_previewStale = true;
    m_largePreviewPlaceholderShown = false;
    if (isPreviewVisible()
        && m_editor->document()->characterCount()
            <= kAutomaticPreviewCharacterLimit) {
        renderPreview();
    } else if (isPreviewVisible()) {
        if (m_backend == MarkdownRenderer::Backend::WebEngine) {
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
    if (m_aiNewConversationButton) {
        m_aiNewConversationButton->setIcon(
            themedIcon(QStringLiteral("ic_fluent_add_20_regular"), 16));
    }
    if (m_aiSendButton) {
        refreshAiSendButtonIcon();
    }
    updateWindowChromeIcons();
    if (m_notebookTree) {
        refreshNotebookTree();
    }
    refreshDocumentTabIcons();
    refreshOpenDocumentsDock();
}

void MarkdownEditorWindow::updateWindowTitle()
{
    const QString title =
        m_currentDocumentIndex >= 0
            && m_currentDocumentIndex < m_documents.size()
        ? m_documents.at(m_currentDocumentIndex)->title
        : fileDisplayName(m_currentFile);
    setWindowTitle(
        tr("%1[*] - Nebula Markdown Editor")
            .arg(title));
    setWindowModified(m_dirty);
}

void MarkdownEditorWindow::updateWindowChromeIcons()
{
    if (!m_minimizeButton || !m_maximizeButton || !m_closeButton) {
        return;
    }
    m_minimizeButton->setIcon(themedIcon(
        QStringLiteral("ic_fluent_subtract_20_regular"), 7));
    m_maximizeButton->setIcon(themedIcon(
        isMaximized()
            ? QStringLiteral("ic_fluent_square_multiple_20_regular")
            : QStringLiteral("ic_fluent_square_20_regular"),
        7));
    m_closeButton->setIcon(themedIcon(
        QStringLiteral("ic_fluent_dismiss_20_regular"), 7));
    m_maximizeButton->setToolTip(
        isMaximized() ? tr("还原") : tr("最大化"));
}

void MarkdownEditorWindow::toggleMaximized()
{
    if (isMaximized()) {
        showNormal();
    } else {
        showMaximized();
    }
    updateWindowChromeIcons();
}

void MarkdownEditorWindow::updateDocumentStatus()
{
    const int characterCount =
        qMax(0, m_editor->document()->characterCount() - 1);
    m_documentLabel->setText(
        tr("%1 字符 · %2 行")
            .arg(characterCount)
            .arg(m_editor->blockCount()));
}

void MarkdownEditorWindow::updateCursorStatus()
{
    m_cursorLabel->setText(
        tr("第 %1 行，第 %2 列")
            .arg(m_editor->currentLineNumber())
            .arg(m_editor->currentColumnNumber()));
}

void MarkdownEditorWindow::schedulePreview()
{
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
    return m_layoutMode != LayoutMode::Edit
        && m_previewPane
        && !m_previewPane->isHidden();
}

void MarkdownEditorWindow::showLargeDocumentPreviewHint()
{
    m_renderTimer->stop();
    m_previewStale = true;
    if (m_rendererLabel) {
        m_rendererLabel->setText(
            tr("Markdown: 大文件模式 · F5 刷新"));
        m_rendererLabel->setToolTip(
            tr("文档较大，已暂停自动预览；按 F5 可立即刷新。"));
    }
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
    if (m_largePreviewPlaceholderShown || !m_previewStack
        || !m_previewNoticePage || !m_previewNoticeLabel) {
        return;
    }
    m_largePreviewPlaceholderShown = true;
    const QString accent = themeColor(
        QStringLiteral("appAccent"), "#84B4FF").name();
    m_previewNoticeLabel->setText(tr(
        "<h3 style=\"color:%1;margin:0 0 10px 0;\">"
        "大文件实时预览已暂停</h3>"
        "<p style=\"margin:0 0 8px 0;\">"
        "为避免编辑卡顿，当前文档不会自动重新渲染。</p>"
        "<p style=\"margin:0;\">按 F5 可立即刷新预览。</p>")
        .arg(accent));
    m_previewStack->setCurrentWidget(m_previewNoticePage);
}

void MarkdownEditorWindow::showLoadingDocumentPreviewHint(int percentage)
{
    m_renderTimer->stop();
    m_previewStale = true;
    if (m_rendererLabel) {
        if (m_fastPreviewRenderedCount > 0
            && m_webPreviewFastMode) {
            m_rendererLabel->setText(
                tr("Markdown: 首屏预览 · 源码加载 %1%")
                    .arg(percentage));
            m_rendererLabel->setToolTip(
                tr("预览首段已显示，编辑器正在后台加载完整源码。"));
        } else {
            m_rendererLabel->setText(
                tr("Markdown: 正在加载 %1%").arg(percentage));
            m_rendererLabel->setToolTip(
                tr("大文件正在分帧载入编辑器，完成后会显示预览。"));
        }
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
    if (m_fastPreviewRenderedCount > 0 && m_webPreviewFastMode) {
        return;
    }
    if (!m_previewStack || !m_previewNoticePage
        || !m_previewNoticeLabel) {
        return;
    }
    const QString accent = themeColor(
        QStringLiteral("appAccent"), "#84B4FF").name();
    m_previewNoticeLabel->setText(tr(
        "<h3 style=\"color:%1;margin:0 0 10px 0;\">"
        "正在加载大文件 · %2%</h3>"
        "<p style=\"margin:0 0 8px 0;\">"
        "文本会在后台分帧载入，窗口仍可继续响应。</p>"
        "<p style=\"margin:0;\">"
        "加载完成后会自动切换到大文件预览模式。</p>")
        .arg(accent)
        .arg(percentage));
    m_previewStack->setCurrentWidget(m_previewNoticePage);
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
    QString directory = m_currentFile.isEmpty()
        ? QStandardPaths::writableLocation(
              QStandardPaths::DocumentsLocation)
        : QFileInfo(m_currentFile).absolutePath();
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
        this,
        tr("导出 Mermaid 图表"),
        QDir(directory).filePath(fileName),
        tr("SVG 图片 (*.svg)"));
    if (path.isEmpty()) {
        return;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(svg.toUtf8()) < 0
        || !file.commit()) {
        QMessageBox::warning(
            this, tr("导出失败"), tr("无法写入 SVG 文件：%1").arg(path));
        return;
    }
    statusBar()->showMessage(tr("Mermaid 图表已导出：%1").arg(path), 3000);
}

QString MarkdownEditorWindow::exportFilePath(const QString& suffix) const
{
    const QFileInfo source(m_currentFile);
    QString directory = source.absolutePath();
    if (directory.isEmpty()) {
        directory = QStandardPaths::writableLocation(
            QStandardPaths::DocumentsLocation);
    }
    if (directory.isEmpty()) {
        directory = QDir::homePath();
    }
    QString baseName = source.completeBaseName();
    if (baseName.isEmpty()) {
        baseName = QStringLiteral("markdown-export");
    }
    return QDir(directory).filePath(
        baseName + QLatin1Char('.') + suffix);
}

void MarkdownEditorWindow::renderExportPage(
    const QString& document,
    const QUrl& baseUrl,
    std::function<void(QWebEnginePage*)> onReady)
{
    auto* view = new QWebEngineView(this);
    view->setAttribute(Qt::WA_DontShowOnScreen, true);
    view->resize(1240, 1800);
    view->setPage(new SafeMarkdownWebPage(view));
    view->page()->setBackgroundColor(themeColor(
        QStringLiteral("appSurface"), "#181D24"));
    view->setContextMenuPolicy(Qt::NoContextMenu);
    auto* poll = new QTimer(view);
    poll->setInterval(120);
    QPointer<QWebEngineView> guard(view);
    auto attempts = std::make_shared<int>(0);
    auto started = std::make_shared<bool>(false);

    connect(view, &QWebEngineView::loadFinished, this,
            [this, guard, poll, attempts, started, onReady](bool ok) {
                if (!guard) {
                    return;
                }
                if (!ok) {
                    poll->stop();
                    guard->deleteLater();
                    statusBar()->showMessage(
                        tr("导出页面加载失败"), 3000);
                    return;
                }
                if (*started) {
                    return;
                }
                *started = true;
                poll->start();
                connect(poll, &QTimer::timeout, this,
                        [this, guard, poll, attempts, onReady] {
                            if (!guard || !guard->page()) {
                                poll->stop();
                                return;
                            }
                            guard->page()->runJavaScript(
                                QStringLiteral(
                                    "Boolean(window.nebulaRenderComplete)"),
                                [this, guard, poll, attempts, onReady](
                                    const QVariant& ready) {
                                    if (!guard || !guard->page()) {
                                        poll->stop();
                                        return;
                                    }
                                    ++(*attempts);
                                    if (ready.toBool() || *attempts >= 60) {
                                        poll->stop();
                                        onReady(guard->page());
                                    }
                                });
                        });
                });
    view->show();
    view->setHtml(document, baseUrl);
}

void MarkdownEditorWindow::exportHtml()
{
    QString path = QFileDialog::getSaveFileName(
        this,
        tr("导出 HTML"),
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

bool MarkdownEditorWindow::exportCurrentDocumentToHtml(const QString& path)
{
    if (path.isEmpty()) {
        return false;
    }
    const MarkdownRenderer::RenderOptions options = renderOptions();
    const QString html = m_runtime->renderHtml(
        m_editor->toPlainText(), options);
    renderExportPage(
        buildWebPreviewDocument(injectHeadingAnchors(html)),
        options.baseUrl,
        [this, path](QWebEnginePage* page) {
            if (!page) {
                return;
            }
            const QString script = QStringLiteral(R"JS(
(function () {
    var root = document.documentElement.cloneNode(true);
    root.querySelectorAll("script").forEach(function (node) {
        node.remove();
    });
    root.querySelectorAll(".markdown-image-overlay,.mermaid-toolbar")
        .forEach(function (node) {
            node.remove();
        });
    root.querySelectorAll(".code-toolbar button").forEach(function (node) {
        node.remove();
    });
    root.querySelectorAll("button.task-checkbox").forEach(function (button) {
        var status = document.createElement("span");
        status.className = button.className;
        status.textContent = button.classList.contains("is-checked")
            ? "☑" : "☐";
        button.replaceWith(status);
    });
    return "<!DOCTYPE html>\n" + root.outerHTML;
})()
)JS");
            page->runJavaScript(
                script,
                [this, page, path](const QVariant& result) {
                    QString html = inlineLocalImages(
                        inlineKaTeXStylesheet(result.toString()));
                    QSaveFile file(path);
                    if (!file.open(QIODevice::WriteOnly)
                        || file.write(html.toUtf8()) < 0
                        || !file.commit()) {
                        QMessageBox::warning(
                            this,
                            tr("导出失败"),
                            tr("无法写入 HTML 文件：%1").arg(path));
                    } else {
                        statusBar()->showMessage(
                            tr("HTML 已导出：%1").arg(path), 3500);
                    }
                    if (QObject* parent = page->parent()) {
                        parent->deleteLater();
                    }
                });
        });
    return true;
}

bool MarkdownEditorWindow::exportCurrentDocumentToPdf(const QString& path)
{
    if (path.isEmpty()) {
        return false;
    }
    const MarkdownRenderer::RenderOptions options = renderOptions();
    const QString html = m_runtime->renderHtml(
        m_editor->toPlainText(), options);
    renderExportPage(
        buildWebPreviewDocument(injectHeadingAnchors(html)),
        options.baseUrl,
        [this, path](QWebEnginePage* page) {
            if (!page) {
                return;
            }
            auto finished = std::make_shared<bool>(false);
            connect(page, &QWebEnginePage::pdfPrintingFinished,
                    this, [this, page, path, finished](
                        const QString&, bool success) {
                        if (*finished) {
                            return;
                        }
                        *finished = true;
                        if (success) {
                            statusBar()->showMessage(
                                tr("PDF 已导出：%1").arg(path), 3500);
                        } else {
                            QMessageBox::warning(
                                this,
                                tr("导出失败"),
                                tr("无法写入 PDF 文件：%1").arg(path));
                        }
                        if (QObject* parent = page->parent()) {
                            parent->deleteLater();
                        }
                    });
            const QPageLayout layout(
                QPageSize(QPageSize::A4),
                QPageLayout::Portrait,
                QMarginsF(12, 12, 12, 12),
                QPageLayout::Millimeter);
            page->printToPdf(path, layout);
        });
    return true;
}

void MarkdownEditorWindow::exportPdf()
{
    QString path = QFileDialog::getSaveFileName(
        this,
        tr("导出 PDF"),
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
    const QStringList lines = m_editor->toPlainText().split(QLatin1Char('\n'));
    const QRegularExpression headingPattern(
        QStringLiteral("^\\s{0,3}(#{1,6})\\s+(.+?)\\s*#*\\s*$"));
    const QRegularExpression setextPattern(
        QStringLiteral("^\\s{0,3}(=+|-+)\\s*$"));

    QVector<OutlineEntry> entries;
    bool insideFence = false;
    QChar fenceCharacter;
    for (int lineIndex = 0; lineIndex < lines.size(); ++lineIndex) {
        const QString line = lines.at(lineIndex);
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QStringLiteral("```"))
            || trimmed.startsWith(QStringLiteral("~~~"))) {
            const QChar marker = trimmed.at(0);
            if (!insideFence) {
                insideFence = true;
                fenceCharacter = marker;
            } else if (marker == fenceCharacter) {
                insideFence = false;
            }
            continue;
        }
        if (insideFence) {
            continue;
        }

        OutlineEntry entry;
        entry.line = lineIndex;
        entry.index = entries.size();
        const QRegularExpressionMatch match = headingPattern.match(line);
        if (match.hasMatch()) {
            entry.level = match.captured(1).size();
            entry.text = plainHeadingText(match.captured(2));
        } else if (lineIndex + 1 < lines.size()
                   && !trimmed.isEmpty()) {
            const QRegularExpressionMatch setext =
                setextPattern.match(lines.at(lineIndex + 1));
            if (setext.hasMatch()) {
                entry.level =
                    setext.captured(1).startsWith(QLatin1Char('=')) ? 1 : 2;
                entry.text = plainHeadingText(trimmed);
            }
        }
        if (entry.text.isEmpty()) {
            if (match.hasMatch()) {
                entry.text = tr("未命名标题");
            } else {
                continue;
            }
        }
        entries.append(entry);
    }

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
    for (const OutlineEntry& entry : m_outlineEntries) {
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
        empty->setText(0, tr("当前文档没有标题"));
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
    auto alignTextPreview = [this, headingIndex](QTextDocument* document) {
        if (!document) {
            return false;
        }
        int seen = 0;
        for (QTextBlock block = document->begin();
             block.isValid(); block = block.next()) {
            if (block.blockFormat().headingLevel() <= 0) {
                continue;
            }
            if (seen++ == headingIndex) {
                QTextCursor cursor(block);
                m_preview->setTextCursor(cursor);
                m_preview->ensureCursorVisible();
                const int viewportY =
                    m_preview->cursorRect(cursor).top();
                QScrollBar* scrollBar =
                    m_preview->verticalScrollBar();
                scrollBar->setValue(
                    scrollBar->value() + viewportY - 8);
                return true;
            }
        }
        return false;
    };

    if (m_backend == MarkdownRenderer::Backend::QtMarkdown) {
        if (!alignTextPreview(m_preview->document())) {
            QTextCursor fallback =
                m_preview->document()->find(title, 0);
            if (!fallback.isNull()) {
                m_preview->setTextCursor(fallback);
                m_preview->ensureCursorVisible();
            }
        }
        return;
    }

    if (m_backend == MarkdownRenderer::Backend::Md4c) {
        if (alignTextPreview(m_preview->document())) {
            return;
        }
    }

    const QString anchor =
        QStringLiteral("md-heading-%1").arg(headingIndex);
    if (m_backend == MarkdownRenderer::Backend::WebEngine) {
        m_pendingWebHeading = headingIndex;
        scrollWebPreviewToHeading(headingIndex);
        return;
    }

    if (m_backend == MarkdownRenderer::Backend::QmlNative) {
        QQuickItem* root = m_qmlPreview->rootObject();
        QObject* content = root
            ? root->findChild<QObject*>(
                QStringLiteral("markdownContent"))
            : nullptr;
        auto* textDocument = content
            ? qvariant_cast<QQuickTextDocument*>(
                content->property("textDocument"))
            : nullptr;
        if (textDocument) {
            int position = -1;
            int outlineIndex = 0;
            for (QTextBlock block = textDocument->textDocument()->begin();
                 block.isValid(); block = block.next()) {
                const bool headingBlock =
                    block.blockFormat().headingLevel() > 0;
                const bool titleBlock =
                    outlineIndex < m_outlineEntries.size()
                    && block.text().trimmed()
                        == m_outlineEntries.at(outlineIndex).text;
                if (!headingBlock && !titleBlock) {
                    continue;
                }
                if (outlineIndex == headingIndex) {
                    position = block.position();
                    break;
                }
                ++outlineIndex;
            }
            if (position >= 0) {
                QRectF target;
                const bool measured = content
                    && QMetaObject::invokeMethod(
                        content,
                        "positionToRectangle",
                        Q_RETURN_ARG(QRectF, target),
                        Q_ARG(int, position));
                if (measured && root) {
                    if (QQuickItem* viewport =
                            root->findChild<QQuickItem*>(
                                QStringLiteral("markdownViewport"))) {
                        const qreal maximum = qMax<qreal>(
                            0,
                            viewport->property("contentHeight").toReal()
                                - viewport->height());
                        viewport->setProperty(
                            "contentY",
                            qBound<qreal>(0, target.top() - 8, maximum));
                        return;
                    }
                }
            }
        }

        QString plain = QTextDocumentFragment::fromHtml(
            m_qmlPreviewHtml).toPlainText();
        int searchFrom = 0;
        int position = -1;
        for (int index = 0; index <= headingIndex
             && index < m_outlineEntries.size(); ++index) {
            const QString text = m_outlineEntries.at(index).text;
            int found = plain.indexOf(text, searchFrom);
            if (found < 0 && !text.isEmpty()) {
                found = plain.indexOf(text);
            }
            if (index == headingIndex) {
                position = found;
            } else if (found >= 0) {
                searchFrom = found + text.size();
            }
        }
        if (position >= 0) {
            if (root) {
                root->setProperty("jumpPosition", position);
                root->setProperty("jumpSerial", ++m_qmlJumpSerial);
            }
        }
        return;
    }

    m_preview->scrollToAnchor(anchor);
}

void MarkdownEditorWindow::scrollWebPreviewToHeading(int headingIndex)
{
    if (!m_webPreview || !m_webPreview->page()) {
        return;
    }
    const QString anchor =
        QStringLiteral("md-heading-%1").arg(headingIndex);
    m_webPreview->page()->runJavaScript(
        QStringLiteral(
            "var h=document.getElementById('%1');"
            "if(h){h.scrollIntoView({block:'start',behavior:'auto'});"
            "true}else{false}")
            .arg(anchor),
        [this, headingIndex](const QVariant& found) {
            if (found.toBool() && m_pendingWebHeading == headingIndex) {
                m_pendingWebHeading = -1;
            } else if (!found.toBool()
                       && !m_pendingFastPreviewChunks.isEmpty()) {
                m_fastPreviewAppendBatchRemaining =
                    qMax(m_fastPreviewAppendBatchRemaining,
                         m_pendingFastPreviewChunks.size());
                scheduleFastPreviewAppend();
            }
        });
}

void MarkdownEditorWindow::syncPreviewScrollFromEditor()
{
    if (!m_editor) {
        return;
    }
    QScrollBar* editorScrollBar = m_editor->verticalScrollBar();
    const int editorMaximum = editorScrollBar->maximum();
    const qreal ratio = editorMaximum > 0
        ? qBound(0.0,
                 static_cast<qreal>(editorScrollBar->value())
                     / static_cast<qreal>(editorMaximum),
                 1.0)
        : 0.0;

    if (m_backend == MarkdownRenderer::Backend::WebEngine) {
        if (!m_webPreview || !m_webPreview->page()) {
            return;
        }
        const QString script = QStringLiteral(
            "(function(){"
            "var html=document.documentElement;"
            "var body=document.body;"
            "var height=Math.max(html?html.scrollHeight:0,"
            "body?body.scrollHeight:0);"
            "var maximum=Math.max(0,height-window.innerHeight);"
            "window.scrollTo(0,Math.round(maximum*%1));"
            "})();")
            .arg(QString::number(ratio, 'f', 6));
        m_webPreview->page()->runJavaScript(script);
        return;
    }

    if (m_backend == MarkdownRenderer::Backend::QmlNative) {
        if (QQuickItem* root = m_qmlPreview->rootObject()) {
            root->setProperty("scrollRatio", ratio);
            root->setProperty("scrollSerial", ++m_qmlScrollSerial);
        }
        return;
    }

    if (m_preview) {
        QScrollBar* previewScrollBar = m_preview->verticalScrollBar();
        previewScrollBar->setValue(qRound(
            ratio * previewScrollBar->maximum()));
    }
}

QString MarkdownEditorWindow::injectHeadingAnchors(
    const QString& html, int* nextHeadingIndex) const
{
    static const QRegularExpression headingTag(
        QStringLiteral("<h([1-6])([^>]*)>"),
        QRegularExpression::CaseInsensitiveOption);
    QString anchored;
    int cursor = 0;
    int headingIndex = nextHeadingIndex ? *nextHeadingIndex : 0;
    auto matches = headingTag.globalMatch(html);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        anchored += html.mid(cursor, match.capturedStart() - cursor);
        const QString anchor =
            QStringLiteral("md-heading-%1").arg(headingIndex++);
        QString tag = match.captured();
        tag.chop(1);
        tag += QStringLiteral(" id=\"%1\">").arg(anchor);
        anchored += QStringLiteral("<a name=\"%1\"></a>%2")
            .arg(anchor, tag);
        cursor = match.capturedEnd();
    }
    anchored += html.mid(cursor);
    if (nextHeadingIndex) {
        *nextHeadingIndex = headingIndex;
    }
    return anchored;
}

void MarkdownEditorWindow::renderWebPreviewHtml(
    const QString& html,
    const QUrl& baseUrl,
    bool forceFastMode,
    int* nextHeadingIndex)
{
    const bool fastMode =
        forceFastMode || html.size() > kFastPreviewCharacterLimit;
    const QString anchored = fastMode
        ? html
        : injectHeadingAnchors(html, nextHeadingIndex);
    if (!m_webPreviewReady || m_webPreviewShellDirty
        || fastMode != m_webPreviewFastMode) {
        m_webPreviewReady = false;
        m_webPreviewShellDirty = false;
        m_webPreviewFastMode = fastMode;
        if (m_previewStack && m_previewNoticePage
            && m_previewNoticeLabel) {
            const QString accent = themeColor(
                QStringLiteral("appAccent"), "#84B4FF").name();
            m_previewNoticeLabel->setText(tr(
                "<h3 style=\"color:%1;margin:0 0 10px 0;\">"
                "正在准备 WebEngine 预览</h3>"
                "<p style=\"margin:0;\">"
                "正文加载完成后会立即显示。</p>")
                .arg(accent));
            m_previewStack->setCurrentWidget(m_previewNoticePage);
        }
        if (fastMode) {
            m_pendingWebPreviewHtml = anchored;
        } else {
            m_pendingWebPreviewHtml.clear();
        }
        m_webPreview->setHtml(
            fastMode
                ? buildFastWebPreviewDocument(QString())
                : buildWebPreviewDocument(anchored),
            baseUrl);
        return;
    }

    QScrollBar* editorScrollBar = m_editor->verticalScrollBar();
    const int editorMaximum = editorScrollBar->maximum();
    const qreal ratio = editorMaximum > 0
        ? qBound(0.0,
                 static_cast<qreal>(editorScrollBar->value())
                     / static_cast<qreal>(editorMaximum),
                 1.0)
        : 0.0;
    QJsonArray payload;
    payload.append(anchored);
    const QString htmlJson = QString::fromUtf8(
        QJsonDocument(payload).toJson(QJsonDocument::Compact));
    const QString script = QStringLiteral(
        "(function(){"
        "try{"
        "var html=%1[0];"
        "if(!window.nebulaReplaceMarkdownContent)return false;"
        "window.nebulaReplaceMarkdownContent(html,%2);"
        "return true;"
        "}catch(error){"
        "console.error('Nebula preview update:',error);"
        "return false;"
        "}"
        "})();")
        .arg(htmlJson, QString::number(ratio, 'f', 6));

    QPointer<MarkdownEditorWindow> window(this);
    m_webPreview->page()->runJavaScript(
        script,
        [window](const QVariant& accepted) {
            if (window && !accepted.toBool()) {
                window->m_webPreviewReady = false;
                window->m_webPreviewShellDirty = true;
                window->m_previewStale = true;
            } else if (window && window->m_previewStack
                       && window->m_backend
                           == MarkdownRenderer::Backend::WebEngine) {
                window->m_previewStack->setCurrentWidget(
                    window->m_webPreview);
                if (window->m_fastPreviewAutoAppend
                    && !window->m_pendingFastPreviewChunks.isEmpty()) {
                    window->scheduleFastPreviewAppend();
                }
            }
        });
}

void MarkdownEditorWindow::scheduleFastPreviewAppend()
{
    if (m_pendingFastPreviewChunks.isEmpty()
        || m_fastPreviewAppendScheduled) {
        return;
    }
    m_fastPreviewAppendScheduled = true;
    const quint64 serial = m_fastPreviewSerial;
    QTimer::singleShot(16, this, [this, serial] {
        if (serial != m_fastPreviewSerial) {
            return;
        }
        m_fastPreviewAppendScheduled = false;
        appendNextFastPreviewChunk();
    });
}

void MarkdownEditorWindow::startFastPreviewFromSource(
    const QString& markdown, bool autoAppend)
{
    if (!isPreviewVisible()
        || m_backend != MarkdownRenderer::Backend::WebEngine
        || markdown.size() <= kFastPreviewCharacterLimit) {
        return;
    }
    QStringList chunks =
        splitMarkdownForFastPreview(markdown, kFastPreviewChunkCharacters);
    if (chunks.isEmpty()) {
        return;
    }
    ++m_fastPreviewSerial;
    m_fastPreviewAppendScheduled = false;
    const QString firstChunk = chunks.takeFirst();
    m_pendingFastPreviewChunks = chunks;
    m_fastPreviewSources = QStringList{firstChunk} + chunks;
    m_fastPreviewRenderedCount = 1;
    m_fastPreviewComplete = chunks.isEmpty();
    m_fastPreviewAutoAppend = autoAppend;
    m_fastPreviewAppendBatchRemaining = 0;
    m_largePreviewPlaceholderShown = true;
    const MarkdownRenderer::RenderOptions options = renderOptions();
    const QString html = fastPreviewSectionHtml(
        m_runtime->renderHtml(firstChunk, options), 0);
    renderWebPreviewHtml(
        html,
        options.baseUrl,
        true,
        &m_nextFastHeadingIndex);
    m_previewStale = false;
}

void MarkdownEditorWindow::appendNextFastPreviewChunk()
{
    if (m_pendingFastPreviewChunks.isEmpty()
        || !m_webPreviewReady || !m_webPreviewFastMode
        || !m_webPreview->page()) {
        return;
    }
    const quint64 serial = m_fastPreviewSerial;
    const QString chunk = m_pendingFastPreviewChunks.takeFirst();
    const QString chunkHtml = fastPreviewSectionHtml(
        m_runtime->renderHtml(chunk, renderOptions()),
        m_fastPreviewRenderedCount++);
    const bool finalChunk = m_pendingFastPreviewChunks.isEmpty();
    QJsonArray payload;
    payload.append(chunkHtml);
    const QString htmlJson = QString::fromUtf8(
        QJsonDocument(payload).toJson(QJsonDocument::Compact));
    const QString script = QStringLiteral(
        "(function(){"
        "try{"
        "if(!window.nebulaAppendMarkdownContent)return false;"
        "window.nebulaAppendMarkdownContent(%1[0],%2);"
        "return true;"
        "}catch(error){"
        "console.error('Nebula preview append:',error);"
        "return false;"
        "}"
        "})();")
        .arg(htmlJson,
             finalChunk ? QStringLiteral("true")
                        : QStringLiteral("false"));

    QPointer<MarkdownEditorWindow> window(this);
    m_webPreview->page()->runJavaScript(
        script,
        [window, serial](const QVariant& accepted) {
            if (!window || serial != window->m_fastPreviewSerial) {
                return;
            }
            if (!accepted.toBool()) {
                window->m_pendingFastPreviewChunks.clear();
                return;
            }
            if (window->m_pendingFastPreviewChunks.isEmpty()) {
                window->m_fastPreviewComplete = true;
            }
            if (window->m_pendingWebHeading >= 0) {
                window->scrollWebPreviewToHeading(
                    window->m_pendingWebHeading);
            }
            if (window->m_fastPreviewAutoAppend
                || window->m_fastPreviewAppendBatchRemaining > 0) {
                if (!window->m_fastPreviewAutoAppend) {
                    --window->m_fastPreviewAppendBatchRemaining;
                }
                window->scheduleFastPreviewAppend();
            }
        });
}

bool MarkdownEditorWindow::updateFastPreviewSections(
    const QStringList& sections, const QUrl& baseUrl)
{
    Q_UNUSED(baseUrl)
    if (!m_fastPreviewComplete || !m_webPreviewReady
        || !m_webPreviewFastMode || !m_webPreview->page()
        || m_fastPreviewSources.isEmpty()) {
        return false;
    }
    bool unchanged =
        sections.size() == m_fastPreviewSources.size();
    for (int index = 0; unchanged && index < sections.size(); ++index) {
        unchanged =
            sections.at(index) == m_fastPreviewSources.at(index);
    }
    if (unchanged) {
        return true;
    }

    int firstChanged = 0;
    while (firstChanged < sections.size()
           && firstChanged < m_fastPreviewSources.size()
           && sections.at(firstChanged)
               == m_fastPreviewSources.at(firstChanged)) {
        ++firstChanged;
    }
    int oldEnd = m_fastPreviewSources.size() - 1;
    int newEnd = sections.size() - 1;
    while (oldEnd >= firstChanged && newEnd >= firstChanged
           && sections.at(newEnd)
               == m_fastPreviewSources.at(oldEnd)) {
        --oldEnd;
        --newEnd;
    }
    const int deleteCount = qMax(0, oldEnd - firstChanged + 1);
    const int replacementCount = qMax(0, newEnd - firstChanged + 1);
    if (deleteCount == 0 && replacementCount == 0) {
        return true;
    }

    const MarkdownRenderer::RenderOptions options = renderOptions();
    QJsonArray replacementHtml;
    for (int index = 0; index < replacementCount; ++index) {
        replacementHtml.append(fastPreviewSectionHtml(
            m_runtime->renderHtml(
                sections.at(firstChanged + index), options),
            firstChanged + index));
    }
    const QString htmlJson = QString::fromUtf8(
        QJsonDocument(replacementHtml).toJson(QJsonDocument::Compact));
    const QString script = QStringLiteral(
        "(function(){"
        "try{"
        "if(!window.nebulaUpdateFastSections)return false;"
        "window.nebulaUpdateFastSections(%1,%2,%3);"
        "return true;"
        "}catch(error){"
        "console.error('Nebula preview section update:',error);"
        "return false;"
        "}"
        "})();")
        .arg(htmlJson)
        .arg(firstChanged)
        .arg(deleteCount);

    m_fastPreviewSources = sections;
    m_fastPreviewRenderedCount = sections.size();
    m_fastPreviewComplete = true;
    m_pendingFastPreviewChunks.clear();
    QPointer<MarkdownEditorWindow> window(this);
    m_webPreview->page()->runJavaScript(
        script,
        [window](const QVariant& accepted) {
            if (window && !accepted.toBool()) {
                window->m_fastPreviewComplete = false;
                window->m_previewStale = true;
            }
        });
    return true;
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
    const QString markdown = m_editor->toPlainText();
    const MarkdownRenderer::RenderOptions options = renderOptions();
    const QColor surface = themeColor(
        QStringLiteral("appSurface"), "#181D24");
    const QColor text = themeColor(
        QStringLiteral("appText"), "#E8EDF5");
    const QColor muted = themeColor(
        QStringLiteral("appTextMuted"), "#9AA7B8");
    const QColor accent = themeColor(
        QStringLiteral("appAccent"), "#84B4FF");
    const QColor selection = themeColor(
        QStringLiteral("appSelection"), "#29445F");
    const QString sansFamily = DesignThemeManager::instance()->stringValue(
        QStringLiteral("typography.familySans"),
        QStringLiteral("Microsoft YaHei UI"));
    const QString bodySize = DesignThemeManager::instance()->stringValue(
        QStringLiteral("typography.sizeBody"), QStringLiteral("10pt"));
    QString backendName;
    bool previewScrollHandled = false;
    if (m_backend != MarkdownRenderer::Backend::WebEngine) {
        ++m_fastPreviewSerial;
        m_pendingFastPreviewChunks.clear();
    }

    if (m_backend == MarkdownRenderer::Backend::QtMarkdown) {
        const int scrollValue = m_preview->verticalScrollBar()->value();
        m_previewStack->setCurrentWidget(m_preview);
        m_preview->document()->setDocumentMargin(16);
        m_preview->document()->setDefaultStyleSheet(
            QStringLiteral(
                "body{color:%1;font-family:'%2';font-size:%3;line-height:1.65}"
                "h1,h2,h3{color:%4}"
                "pre{background:%5;color:%6}")
                .arg(text.name(),
                     sansFamily,
                     bodySize,
                     accent.name(),
                     themeColor(QStringLiteral("appCodeSurface"),
                                "#111827").name(),
                     themeColor(QStringLiteral("appCodeText"),
                                "#F9A8D4").name()));
        MarkdownRenderer::renderQtMarkdown(
            m_preview->document(), markdown, options);
        m_preview->verticalScrollBar()->setValue(scrollValue);
        backendName = tr("Qt 原生");
    } else if (m_backend == MarkdownRenderer::Backend::WebEngine) {
        m_previewStack->setCurrentWidget(m_webPreview);
        const bool fastPreview =
            markdown.size() > kFastPreviewCharacterLimit;
        QString html;
        if (fastPreview) {
            m_fastPreviewAutoAppend =
                markdown.size() <= kAutomaticPreviewCharacterLimit;
            m_fastPreviewAppendBatchRemaining = 0;
            if (!m_fastPreviewAutoAppend) {
                m_largePreviewPlaceholderShown = true;
            }
            QStringList chunks = splitMarkdownForFastPreview(
                markdown, kFastPreviewChunkCharacters);
            if (updateFastPreviewSections(chunks, options.baseUrl)) {
                html = QStringLiteral("fast-preview-updated");
            } else {
                ++m_fastPreviewSerial;
                m_fastPreviewAppendScheduled = false;
                m_pendingFastPreviewChunks.clear();
                const QString firstChunk = chunks.takeFirst();
                m_fastPreviewSources = QStringList{firstChunk} + chunks;
                m_pendingFastPreviewChunks = chunks;
                m_nextFastHeadingIndex = 0;
                m_fastPreviewRenderedCount = 1;
                m_fastPreviewComplete = false;
                html = fastPreviewSectionHtml(
                    m_runtime->renderHtml(firstChunk, options), 0);
                renderWebPreviewHtml(
                    html,
                    options.baseUrl,
                    true,
                    &m_nextFastHeadingIndex);
            }
        } else {
            ++m_fastPreviewSerial;
            m_fastPreviewAppendScheduled = false;
            m_pendingFastPreviewChunks.clear();
            m_fastPreviewSources.clear();
            m_fastPreviewRenderedCount = 0;
            m_fastPreviewComplete = false;
            html = m_runtime->renderHtml(markdown, options);
            renderWebPreviewHtml(html, options.baseUrl);
        }
        previewScrollHandled = true;
        backendName = fastPreview
            ? tr("md4c + WebEngine（快速）")
            : tr("md4c + WebEngine");
    } else if (m_backend == MarkdownRenderer::Backend::QmlNative) {
        m_previewStack->setCurrentWidget(m_qmlPreview);
        const QString html =
            m_runtime->renderHtml(markdown, options);
        if (QQuickItem* root = m_qmlPreview->rootObject()) {
            m_qmlPreviewHtml =
                buildQmlPreviewFragment(injectHeadingAnchors(html));
            root->setProperty("html", m_qmlPreviewHtml);
            root->setProperty("darkTheme", m_darkTheme);
            root->setProperty("backgroundColor", surface);
            root->setProperty("foregroundColor", text);
            root->setProperty("mutedColor", muted);
            root->setProperty("accentColor", accent);
            root->setProperty("selectionColor", selection);
            root->setProperty("sansFamily", sansFamily);
        }
        backendName = tr("QML 原生");
    } else {
        const int scrollValue = m_preview->verticalScrollBar()->value();
        const int scrollMaximum = m_preview->verticalScrollBar()->maximum();
        m_previewStack->setCurrentWidget(m_preview);
        const QString html =
            m_runtime->renderHtml(markdown, options);
        m_preview->document()->setBaseUrl(options.baseUrl);
        m_preview->setHtml(
            buildPreviewDocument(injectHeadingAnchors(html)));
        backendName = tr("md4c + Qt");

        QScrollBar* scrollBar = m_preview->verticalScrollBar();
        if (scrollMaximum > 0 && scrollValue >= scrollMaximum - 2) {
            scrollBar->setValue(scrollBar->maximum());
        } else {
            scrollBar->setValue(scrollValue);
        }
    }

    if (!previewScrollHandled) {
        syncPreviewScrollFromEditor();
    }
    m_previewStale = false;
    m_rendererLabel->setText(
        tr("Markdown: %1").arg(backendName));
    m_rendererLabel->setToolTip(
        tr("当前后端：%1").arg(backendName));
}

void MarkdownEditorWindow::applyRenderBackend(
    MarkdownRenderer::Backend backend)
{
    m_backend = backend;
    MarkdownRenderer::setActiveBackend(backend);
    if (backend != MarkdownRenderer::Backend::WebEngine && m_webDevTools) {
        m_webDevTools->hide();
        if (m_devToolsAction) {
            const QSignalBlocker blocker(m_devToolsAction);
            m_devToolsAction->setChecked(false);
        }
    }

    if (m_renderModeGroup) {
        const QSignalBlocker blocker(m_renderModeGroup);
        for (QAction* action : m_renderModeGroup->actions()) {
            action->setChecked(
                action->data().toInt() == static_cast<int>(backend));
        }
    }
    m_previewStale = true;
    if (isPreviewVisible()) {
        renderPreview();
    }
}

void MarkdownEditorWindow::toggleWebEngineDevTools()
{
    if (m_backend != MarkdownRenderer::Backend::WebEngine) {
        if (m_devToolsAction) {
            const QSignalBlocker blocker(m_devToolsAction);
            m_devToolsAction->setChecked(false);
        }
        statusBar()->showMessage(
            tr("请先切换到“md4c + WebEngine”渲染模式，再按 F12 打开开发者工具。"),
            3000);
        return;
    }
    if (!m_webDevTools || !m_previewSplitter) {
        return;
    }

    const bool show =
        m_devToolsAction && m_devToolsAction->isChecked();
    m_webDevTools->setVisible(show);
    if (show) {
        const int availableHeight = qMax(480, m_previewSplitter->height());
        const int devToolsHeight = qMax(220, availableHeight / 3);
        m_previewSplitter->setSizes(
            {availableHeight - devToolsHeight, devToolsHeight});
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
    const QFileInfo sourceFile(m_currentFile);
    const QString baseDirectory = sourceFile.absolutePath().isEmpty()
        ? QCoreApplication::applicationDirPath()
        : sourceFile.absolutePath();
    options.baseUrl = QUrl::fromLocalFile(
        QDir(baseDirectory).absolutePath() + QLatin1Char('/'));
    return options;
}

QString MarkdownEditorWindow::buildWebPreviewDocument(
    const QString& html) const
{
    QString document = buildPreviewDocument(html);
    document.replace(
        QStringLiteral("<head>"),
        QStringLiteral(
            "<head><meta http-equiv=\"Content-Security-Policy\" "
            "content=\"default-src 'none'; img-src file: data:; "
            "style-src 'unsafe-inline' qrc:; "
            "script-src 'unsafe-inline' qrc:; "
            "font-src qrc: data:;\">"
            "<link rel=\"stylesheet\" "
            "href=\"qrc:///webvendor/katex/katex.min.css\">"));
    const QString enhancementScript = QStringLiteral(R"JS(
<script src="qrc:///qtwebchannel/qwebchannel.js"></script>
<script src="qrc:///webvendor/highlight.min.js"></script>
<script>
if (typeof window.structuredClone !== "function") {
    window.structuredClone = function (value) {
        if (value === undefined) {
            return undefined;
        }
        if (value === null || typeof value !== "object") {
            return value;
        }
        try {
            return JSON.parse(JSON.stringify(value));
        } catch (error) {
            console.warn("structuredClone fallback:", error);
            return value;
        }
    };
}
if (typeof Object.hasOwn !== "function") {
    Object.hasOwn = function (object, property) {
        return Object.prototype.hasOwnProperty.call(object, property);
    };
}
</script>
<script src="qrc:///webvendor/mermaid/mermaid.min.js"></script>
<script src="qrc:///webvendor/katex/katex.min.js"></script>
<script src="qrc:///webvendor/katex/auto-render.min.js"></script>
<script>
(function () {
    function copyWithFallback(text, button) {
        function showCopied() {
            button.textContent = "已复制";
            window.clearTimeout(button._nebulaCopyTimer);
            button._nebulaCopyTimer = window.setTimeout(function () {
                button.textContent = "复制";
            }, 1200);
        }

        if (window.nebulaPreview
            && typeof window.nebulaPreview.copyCode === "function") {
            window.nebulaPreview.copyCode(text);
            showCopied();
            return;
        }

        function legacyCopy() {
            var textarea = document.createElement("textarea");
            textarea.value = text;
            textarea.setAttribute("readonly", "");
            textarea.style.position = "fixed";
            textarea.style.left = "-9999px";
            textarea.style.top = "0";
            document.body.appendChild(textarea);
            textarea.select();
            try {
                if (document.execCommand("copy")) {
                    showCopied();
                }
            } catch (error) {
                console.warn("copy:", error);
            } finally {
                textarea.remove();
            }
        }

        if (navigator.clipboard && window.isSecureContext) {
            navigator.clipboard.writeText(text).then(showCopied, legacyCopy);
        } else {
            legacyCopy();
        }
    }

    function textPointAt(root, targetOffset) {
        var walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT);
        var node = walker.nextNode();
        var consumed = 0;
        var lastNode = null;
        while (node) {
            var length = node.nodeValue.length;
            if (targetOffset <= consumed + length) {
                return {node: node, offset: targetOffset - consumed};
            }
            consumed += length;
            lastNode = node;
            node = walker.nextNode();
        }
        return {
            node: lastNode || root,
            offset: lastNode ? lastNode.nodeValue.length : 0
        };
    }

    function parseHighlightedLineSet(code) {
        var match = (code.dataset.info || code.className || "")
            .match(/\{([0-9,\s-]+)\}/);
        var result = {};
        if (!match) {
            return result;
        }
        match[1].split(",").forEach(function (part) {
            var values = part.trim().split("-");
            var start = Number(values[0]);
            var end = Number(values[values.length - 1]);
            if (!Number.isFinite(start) || !Number.isFinite(end)) {
                return;
            }
            if (end < start) {
                var temporary = start;
                start = end;
                end = temporary;
            }
            for (var line = Math.max(1, start);
                 line <= Math.min(100000, end); ++line) {
                result[line] = true;
            }
        });
        return result;
    }

    function splitCodeIntoLines(code, highlightedLines) {
        if (code.dataset.nebulaLines === "1") {
            return;
        }
        var text = code.textContent.replace(/\r\n/g, "\n").replace(/\r/g, "\n");
        if (text.endsWith("\n")) {
            text = text.slice(0, -1);
        }
        var lines = text.split("\n");
        var fragments = [];
        var offset = 0;
        lines.forEach(function (lineText, index) {
            var start = textPointAt(code, offset);
            var end = textPointAt(code, offset + lineText.length);
            var range = document.createRange();
            range.setStart(start.node, start.offset);
            range.setEnd(end.node, end.offset);
            var line = document.createElement("span");
            line.className = "code-line";
            if (highlightedLines[index + 1]) {
                line.classList.add("is-highlighted");
            }
            var fragment = range.cloneContents();
            if (!fragment.childNodes.length) {
                fragment.appendChild(document.createTextNode("\u200b"));
            }
            line.appendChild(fragment);
            fragments.push(line);
            offset += lineText.length + 1;
        });
        while (code.firstChild) {
            code.removeChild(code.firstChild);
        }
        fragments.forEach(function (line) {
            code.appendChild(line);
        });
        code.classList.add("code-with-lines");
        code.dataset.nebulaLines = "1";
    }

    function enhanceCodeBlock(pre) {
        if (!pre || !pre.parentElement
            || pre.parentElement.classList.contains("code-shell")) {
            return;
        }
        var code = pre.querySelector("code");
        if (!code) {
            return;
        }

        var highlightedLines = parseHighlightedLineSet(code);
        if (window.hljs && code.dataset.nebulaHighlighted !== "1") {
            try {
                window.hljs.highlightElement(code);
                code.dataset.nebulaHighlighted = "1";
            } catch (error) {
                console.warn("highlight.js:", error);
            }
        }
        code._nebulaSource = code.innerText;
        splitCodeIntoLines(code, highlightedLines);

        var shell = document.createElement("div");
        shell.className = "code-shell";
        var toolbar = document.createElement("div");
        toolbar.className = "code-toolbar";
        var language = document.createElement("span");
        language.className = "code-language";
        var match = (code.className || "").match(/language-([\w+#.-]+)/);
        language.textContent = match ? match[1] : "code";
        var copy = document.createElement("button");
        copy.type = "button";
        copy.textContent = "复制";
        copy.setAttribute("aria-label", "复制代码");
        copy.addEventListener("click", function () {
            copyWithFallback(code._nebulaSource || code.innerText, copy);
        });
        toolbar.appendChild(language);
        toolbar.appendChild(copy);
        pre.parentNode.insertBefore(shell, pre);
        shell.appendChild(toolbar);
        shell.appendChild(pre);
    }

    function enhanceCodeBlocks() {
        document.querySelectorAll("pre").forEach(enhanceCodeBlock);
    }

    function prepareAlerts() {
        document.querySelectorAll("blockquote").forEach(function (quote) {
            var firstParagraph = quote.querySelector("p");
            if (!firstParagraph) {
                return;
            }
            var match = firstParagraph.textContent.match(
                /^\s*\[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION)\]\s*/i);
            if (!match) {
                return;
            }

            var remaining = match[0].length;
            var walker = document.createTreeWalker(
                firstParagraph, NodeFilter.SHOW_TEXT);
            var textNode = walker.nextNode();
            while (textNode && remaining > 0) {
                var length = textNode.nodeValue.length;
                if (remaining >= length) {
                    remaining -= length;
                    textNode.nodeValue = "";
                } else {
                    textNode.nodeValue = textNode.nodeValue.slice(remaining);
                    remaining = 0;
                }
                textNode = walker.nextNode();
            }
            while (firstParagraph.firstChild
                   && firstParagraph.firstChild.nodeName === "BR") {
                firstParagraph.removeChild(firstParagraph.firstChild);
            }
            if (!firstParagraph.textContent.trim()
                && !firstParagraph.querySelector("img")) {
                firstParagraph.remove();
            }

            var type = match[1].toLowerCase();
            var alert = document.createElement("div");
            alert.className = "markdown-alert markdown-alert-" + type;
            var title = document.createElement("div");
            title.className = "markdown-alert-title";
            var icon = document.createElement("span");
            icon.className = "markdown-alert-icon";
            icon.setAttribute("aria-hidden", "true");
            icon.textContent = type === "tip" ? "✓" : (type === "note" ? "i" : "!");
            var label = document.createElement("span");
            label.textContent = match[1].charAt(0).toUpperCase()
                + match[1].slice(1).toLowerCase();
            var content = document.createElement("div");
            content.className = "markdown-alert-content";
            while (quote.firstChild) {
                content.appendChild(quote.firstChild);
            }
            title.appendChild(icon);
            title.appendChild(label);
            alert.appendChild(title);
            alert.appendChild(content);
            quote.replaceWith(alert);
        });
    }

    function wrapTables() {
        document.querySelectorAll("table").forEach(function (table) {
            if (table.parentElement
                && table.parentElement.classList.contains("table-scroll")) {
                return;
            }
            var shell = document.createElement("div");
            shell.className = "table-scroll";
            shell.tabIndex = 0;
            shell.setAttribute("role", "region");
            shell.setAttribute("aria-label", "Markdown 表格");
            table.parentNode.insertBefore(shell, table);
            shell.appendChild(table);
        });
    }

)JS") + QStringLiteral(R"JS(
    function enhanceTasks() {
        document.querySelectorAll(
            ".task-checkbox[data-task-checked]").forEach(function (source, index) {
            var checked = source.dataset.taskChecked === "true";
            var button = document.createElement("button");
            button.type = "button";
            button.className = "task-checkbox" + (checked ? " is-checked" : "");
            button.dataset.taskChecked = checked ? "true" : "false";
            button.dataset.taskIndex = String(index);
            button.textContent = checked ? "✓" : "";
            button.setAttribute(
                "aria-label", checked ? "标记为未完成" : "标记为已完成");
            button.addEventListener("click", function () {
                if (window.nebulaPreview
                    && typeof window.nebulaPreview.toggleTask === "function") {
                    window.nebulaPreview.toggleTask(index);
                }
            });
            source.replaceWith(button);
        });
    }

    function parseImageDimensions(text) {
        if (!text) {
            return {};
        }
        var match = text.match(
            /(?:^|[;,\s])(?:width|w)\s*=\s*(\d{1,5})(?:px)?(?:\s*[;,\s]\s*(?:height|h)\s*=\s*(\d{1,5})(?:px)?)?/i);
        if (!match) {
            match = text.match(
                /(?:^|[;|\s])(\d{1,5})\s*[x×]\s*(\d{1,5})(?:$|[;|,\s])/i);
        }
        if (!match) {
            return {};
        }
        return {
            width: Number(match[1]),
            height: Number(match[2] || 0),
            matched: match[0]
        };
    }

    function prepareImageFigures() {
        document.querySelectorAll(".markdown-content img").forEach(function (image) {
            var metadata = (image.getAttribute("title") || "").trim();
            var caption = "";
            var dimensions = {};
            var pipeParts = metadata.split("|");
            if (pipeParts.length > 1) {
                dimensions = parseImageDimensions(pipeParts[pipeParts.length - 1]);
                if (dimensions.width) {
                    caption = pipeParts.slice(0, -1).join("|").trim();
                }
            }
            if (!dimensions.width) {
                dimensions = parseImageDimensions(metadata);
            }
            if (!caption && metadata && dimensions.width) {
                caption = metadata.replace(dimensions.matched, "")
                    .replace(/^[;|,\s]+|[;|,\s]+$/g, "").trim();
            }
            if (!caption && metadata && !dimensions.width) {
                caption = metadata;
            }
            if (!caption) {
                caption = image.alt || "";
            }
            image.removeAttribute("title");
            if (dimensions.width) {
                image.style.width = Math.min(1600, dimensions.width) + "px";
                image.style.maxWidth = "100%";
            }
            if (dimensions.height) {
                image.style.height = Math.min(1600, dimensions.height) + "px";
            } else if (dimensions.width) {
                image.style.height = "auto";
            }

            var paragraph = image.closest("p");
            var target = paragraph && !paragraph.textContent.trim()
                ? paragraph : (image.closest("a") || image);
            if (!target || !target.parentElement) {
                return;
            }
            var figure = document.createElement("figure");
            figure.className = "markdown-image-figure";
            target.parentElement.insertBefore(figure, target);
            figure.appendChild(target);
            if (caption) {
                var captionElement = document.createElement("figcaption");
                captionElement.textContent = caption;
                figure.appendChild(captionElement);
            }
        });
    }

    function enhanceInternalLinks() {
        if (window.nebulaInternalLinksBound) {
            return;
        }
        window.nebulaInternalLinksBound = true;
        document.addEventListener("click", function (event) {
            var link = event.target.closest
                ? event.target.closest("a[href]") : null;
            if (!link) {
                return;
            }
            var href = link.getAttribute("href") || "";
            if (href.charAt(0) !== "#") {
                return;
            }
            event.preventDefault();
            event.stopPropagation();
            var targetId = href.slice(1);
            try {
                targetId = decodeURIComponent(targetId);
            } catch (error) {
                return;
            }
            var target = document.getElementById(targetId);
            if (!target) {
                return;
            }
            target.scrollIntoView({block: "start", behavior: "smooth"});
            target.classList.remove("anchor-target");
            void target.offsetWidth;
            target.classList.add("anchor-target");
            window.setTimeout(function () {
                target.classList.remove("anchor-target");
            }, 1500);
            scheduleCurrentHeadingReport();
        });
    }

    function enhanceImages() {
        prepareImageFigures();
        var overlay = document.querySelector(".markdown-image-overlay");
        var close = overlay
            ? overlay.querySelector(".markdown-image-close") : null;
        var largeImage = overlay ? overlay.querySelector("img") : null;

        function closeOverlay() {
            overlay.classList.remove("is-open");
            overlay.setAttribute("aria-hidden", "true");
            document.body.style.overflow = "";
        }

        if (!overlay) {
            overlay = document.createElement("div");
            overlay.className = "markdown-image-overlay";
            overlay.setAttribute("aria-hidden", "true");
            close = document.createElement("button");
            close.type = "button";
            close.className = "markdown-image-close";
            close.setAttribute("aria-label", "关闭图片预览");
            close.textContent = "×";
            largeImage = document.createElement("img");
            largeImage.alt = "";
            overlay.appendChild(close);
            overlay.appendChild(largeImage);
            document.body.appendChild(overlay);

            close.addEventListener("click", closeOverlay);
            overlay.addEventListener("click", function (event) {
                if (event.target === overlay) {
                    closeOverlay();
                }
            });
            document.addEventListener("keydown", function (event) {
                if (event.key === "Escape"
                    && overlay.classList.contains("is-open")) {
                    closeOverlay();
                }
            });
        }

        document.querySelectorAll(".markdown-content img").forEach(
            function (image) {
                if (overlay.contains(image)) {
                    return;
                }
                image.loading = "lazy";
                image.decoding = "async";
                if (image.dataset.nebulaImageBound === "1") {
                    return;
                }
                image.dataset.nebulaImageBound = "1";
                image.addEventListener("click", function (event) {
                    event.preventDefault();
                    event.stopPropagation();
                    largeImage.src = image.currentSrc || image.src;
                    largeImage.alt = image.alt || "";
                    overlay.classList.add("is-open");
                    overlay.setAttribute("aria-hidden", "false");
                    document.body.style.overflow = "hidden";
                    close.focus();
                });
            });
    }

)JS") + QStringLiteral(R"JS(
    function convertMermaidBlocks() {
        var diagrams = [];
        if (!window.mermaid) {
            return diagrams;
        }
        document.querySelectorAll("pre code.language-mermaid")
            .forEach(function (code) {
                var diagram = document.createElement("div");
                diagram.className = "mermaid-diagram";
                diagram.textContent = code.textContent;
                code.parentElement.replaceWith(diagram);
                diagrams.push(diagram);
            });
        return diagrams;
    }

    function showMermaidError(diagram, source, error) {
        diagram.classList.add("mermaid-error");
        var message = document.createElement("p");
        message.className = "mermaid-error-message";
        message.textContent = "Mermaid 渲染失败";
        var pre = document.createElement("pre");
        var code = document.createElement("code");
        code.className = "language-text";
        code.textContent = source;
        pre.appendChild(code);
        while (diagram.firstChild) {
            diagram.removeChild(diagram.firstChild);
        }
        diagram.appendChild(message);
        diagram.appendChild(pre);
        enhanceCodeBlock(pre);
        console.warn("Mermaid:", error);
    }

    function exportMermaidSvg(svg, index) {
        if (!svg) {
            return;
        }
        var clone = svg.cloneNode(true);
        if (!clone.getAttribute("xmlns")) {
            clone.setAttribute("xmlns", "http://www.w3.org/2000/svg");
        }
        var source = '<?xml version="1.0" encoding="UTF-8"?>\n'
            + clone.outerHTML;
        var name = "mermaid-diagram-" + (index + 1) + ".svg";
        if (window.nebulaPreview
            && typeof window.nebulaPreview.exportMermaidSvg === "function") {
            window.nebulaPreview.exportMermaidSvg(source, name);
            return;
        }
        var blob = new Blob([source], {type: "image/svg+xml;charset=utf-8"});
        var url = URL.createObjectURL(blob);
        var link = document.createElement("a");
        link.href = url;
        link.download = name;
        link.click();
        window.setTimeout(function () {
            URL.revokeObjectURL(url);
        }, 1000);
    }

    function installMermaidControls(diagram, index) {
        var svg = diagram.querySelector("svg");
        if (!svg || diagram.querySelector(".mermaid-toolbar")) {
            return;
        }
        var toolbar = document.createElement("div");
        toolbar.className = "mermaid-toolbar";
        var zoomOut = document.createElement("button");
        zoomOut.type = "button";
        zoomOut.textContent = "−";
        zoomOut.title = "缩小图表";
        zoomOut.setAttribute("aria-label", "缩小图表");
        var reset = document.createElement("button");
        reset.type = "button";
        reset.textContent = "100%";
        reset.title = "恢复图表大小";
        reset.setAttribute("aria-label", "恢复图表大小");
        var zoomIn = document.createElement("button");
        zoomIn.type = "button";
        zoomIn.textContent = "+";
        zoomIn.title = "放大图表";
        zoomIn.setAttribute("aria-label", "放大图表");
        var download = document.createElement("button");
        download.type = "button";
        download.textContent = "SVG";
        download.title = "导出 SVG";
        download.setAttribute("aria-label", "导出 SVG");
        toolbar.appendChild(zoomOut);
        toolbar.appendChild(reset);
        toolbar.appendChild(zoomIn);
        toolbar.appendChild(download);
        diagram.insertBefore(toolbar, diagram.firstChild);

        var scale = 1;
        var baseWidth = Math.max(160, svg.getBoundingClientRect().width);
        function applyScale(nextScale) {
            scale = Math.max(0.5, Math.min(3, nextScale));
            if (scale === 1) {
                svg.style.width = "";
                svg.style.maxWidth = "100%";
            } else {
                svg.style.width = Math.round(baseWidth * scale) + "px";
                svg.style.maxWidth = "none";
            }
            reset.textContent = Math.round(scale * 100) + "%";
        }
        zoomOut.addEventListener("click", function () {
            applyScale(scale - 0.25);
        });
        reset.addEventListener("click", function () {
            applyScale(1);
        });
        zoomIn.addEventListener("click", function () {
            applyScale(scale + 0.25);
        });
        download.addEventListener("click", function () {
            exportMermaidSvg(svg, index);
        });
    }

    async function renderMermaidDiagrams(diagrams) {
        if (!diagrams.length || !window.mermaid) {
            return;
        }
        var styles = window.getComputedStyle(document.documentElement);
        function cssValue(name) {
            return styles.getPropertyValue(name).trim();
        }
        try {
            window.mermaid.initialize({
                startOnLoad: false,
                securityLevel: "strict",
                theme: "base",
                themeVariables: {
                    darkMode: cssValue("--md-dark-mode") === "1",
                    background: cssValue("--md-background"),
                    primaryColor: cssValue("--md-surface"),
                    primaryTextColor: cssValue("--md-text"),
                    primaryBorderColor: cssValue("--md-border"),
                    secondaryColor: cssValue("--md-code-background"),
                    tertiaryColor: cssValue("--md-surface"),
                    mainBkg: cssValue("--md-surface"),
                    nodeBorder: cssValue("--md-border"),
                    clusterBkg: cssValue("--md-surface"),
                    clusterBorder: cssValue("--md-border"),
                    lineColor: cssValue("--md-muted"),
                    textColor: cssValue("--md-text"),
                    edgeLabelBackground: cssValue("--md-background"),
                    fontFamily: "'Microsoft YaHei UI', sans-serif"
                },
                flowchart: {htmlLabels: false, useMaxWidth: true},
                sequence: {useMaxWidth: true}
            });
        } catch (error) {
            diagrams.forEach(function (diagram) {
                showMermaidError(diagram, diagram.textContent, error);
            });
            return;
        }

        for (var index = 0; index < diagrams.length; ++index) {
            var diagram = diagrams[index];
            var source = diagram.textContent;
            try {
                var result = await window.mermaid.render(
                    "nebula-mermaid-" + index, source);
                if (typeof result === "string") {
                    diagram.innerHTML = result;
                } else {
                    diagram.innerHTML = result.svg;
                    if (typeof result.bindFunctions === "function") {
                        result.bindFunctions(diagram);
                    }
                }
                installMermaidControls(diagram, index);
            } catch (error) {
                showMermaidError(diagram, source, error);
            }
        }
    }

)JS") + QStringLiteral(R"JS(
    function enhanceMath() {
        if (window.katex) {
            document.querySelectorAll("x-equation").forEach(function (equation) {
                var display = equation.getAttribute("type") === "display";
                var target = document.createElement(display ? "div" : "span");
                target.className = display ? "math-display" : "math-inline";
                try {
                    window.katex.render(equation.textContent, target, {
                        displayMode: display,
                        throwOnError: false
                    });
                    equation.replaceWith(target);
                } catch (error) {
                    equation.classList.add("math-error");
                }
            });
        }

        if (window.renderMathInElement) {
            window.renderMathInElement(document.body, {
                delimiters: [
                    {left: "$$", right: "$$", display: true},
                    {left: "\\[", right: "\\]", display: true},
                    {left: "\\(", right: "\\)", display: false},
                    {left: "$", right: "$", display: false}
                ],
                ignoredTags: ["script", "noscript", "style", "textarea",
                              "pre", "code", "option"],
                throwOnError: false
            });
        }
    }

    var currentHeadingIndex = -1;
    var headingReportPending = false;

    function reportCurrentHeading() {
        headingReportPending = false;
        if (!window.nebulaPreview
            || typeof window.nebulaPreview.reportCurrentHeading
                !== "function") {
            return;
        }
        var headings = document.querySelectorAll(
            "h1[id^='md-heading-'],h2[id^='md-heading-'],"
            + "h3[id^='md-heading-'],h4[id^='md-heading-'],"
            + "h5[id^='md-heading-'],h6[id^='md-heading-']");
        if (!headings.length) {
            currentHeadingIndex = -1;
            return;
        }
        var threshold = Math.min(
            180, Math.max(32, window.innerHeight * 0.2));
        var activeHeading = null;
        var pageHeight = Math.max(
            document.documentElement.scrollHeight, document.body.scrollHeight);
        if (window.innerHeight + window.scrollY >= pageHeight - 2) {
            activeHeading = headings[headings.length - 1];
        } else {
            headings.forEach(function (heading) {
                if (heading.getBoundingClientRect().top <= threshold) {
                    activeHeading = heading;
                }
            });
        }
        if (!activeHeading) {
            activeHeading = headings[0];
        }
        var match = activeHeading.id.match(/^md-heading-(\d+)$/);
        if (!match) {
            return;
        }
        var headingIndex = Number(match[1]);
        if (headingIndex !== currentHeadingIndex) {
            currentHeadingIndex = headingIndex;
            window.nebulaPreview.reportCurrentHeading(headingIndex);
        }
    }

    function scheduleCurrentHeadingReport() {
        if (headingReportPending) {
            return;
        }
        headingReportPending = true;
        window.requestAnimationFrame(reportCurrentHeading);
    }

    function connectPreviewBridge() {
        if (typeof QWebChannel === "undefined" || !window.qt
            || !window.qt.webChannelTransport) {
            return;
        }
        new QWebChannel(window.qt.webChannelTransport, function (channel) {
            window.nebulaPreview = channel.objects.nebulaPreview;
            scheduleCurrentHeadingReport();
        });
    }

    async function enhanceMarkdownContent() {
        prepareAlerts();
        wrapTables();
        var mermaidDiagrams = convertMermaidBlocks();
        enhanceTasks();
        enhanceCodeBlocks();
        enhanceMath();
        enhanceImages();
        enhanceInternalLinks();
        await renderMermaidDiagrams(mermaidDiagrams);
    }

    async function enhanceMarkdownPreview() {
        window.nebulaRenderComplete = false;
        connectPreviewBridge();
        await enhanceMarkdownContent();
        if (document.fonts && document.fonts.ready) {
            try {
                await document.fonts.ready;
            } catch (error) {
                console.warn("fonts:", error);
            }
        }
        window.addEventListener(
            "scroll", scheduleCurrentHeadingReport, {passive: true});
        scheduleCurrentHeadingReport();
        window.nebulaRenderComplete = true;
    }

    var contentRevision = 0;
    var contentQueue = Promise.resolve();
    window.nebulaReplaceMarkdownContent = function (html, scrollRatio) {
        var revision = ++contentRevision;
        contentQueue = contentQueue.catch(function (error) {
            console.warn("Nebula content queue:", error);
        }).then(async function () {
            if (revision !== contentRevision) {
                return false;
            }
            var content = document.querySelector(".markdown-content");
            if (!content) {
                return false;
            }
            window.nebulaRenderComplete = false;
            content.innerHTML = html;
            await enhanceMarkdownContent();
            if (revision !== contentRevision) {
                return false;
            }
            var maximum = Math.max(
                0, document.documentElement.scrollHeight - window.innerHeight);
            window.scrollTo(
                0, Math.round(maximum
                    * Math.max(0, Math.min(1, Number(scrollRatio) || 0))));
            scheduleCurrentHeadingReport();
            window.nebulaRenderComplete = true;
            return true;
        });
        return true;
    };

    if (document.readyState === "loading") {
        document.addEventListener("DOMContentLoaded", enhanceMarkdownPreview);
    } else {
        enhanceMarkdownPreview();
    }
})();
</script>
)JS");
    document.replace(
        QStringLiteral("</body>"),
        enhancementScript + QStringLiteral("</body>"));
    return document;
}

QString MarkdownEditorWindow::buildFastWebPreviewDocument(
    const QString& html) const
{
    QString document = buildPreviewDocument(html);
    document.replace(
        QStringLiteral("<head>"),
        QStringLiteral(
            "<head><meta http-equiv=\"Content-Security-Policy\" "
            "content=\"default-src 'none'; img-src file: data:; "
            "style-src 'unsafe-inline' qrc:; "
            "script-src 'unsafe-inline' qrc:; "
            "font-src qrc: data:;\">"));
    document.replace(
        QStringLiteral("</style>"),
        QStringLiteral(
            "x-equation{font-family:'Consolas','Microsoft YaHei UI',monospace;"
            "white-space:normal;}"
            "x-equation[type=\"display\"]{display:block;white-space:pre-wrap;"
            "margin:12px 0;}"
            ".markdown-content table{display:block;overflow-x:auto;"
            "max-width:100%;}"
            "</style>"));
    const QString fastScript = QStringLiteral(R"JS(
<script src="qrc:///qtwebchannel/qwebchannel.js"></script>
<script>
(function () {
    var internalLinksBound = false;
    var fastEnhanceTimer = 0;
    var highlightCallbacks = [];
    var mathCallbacks = [];
    var moreContentPending = false;

    function bindInternalLinks() {
        if (internalLinksBound) {
            return;
        }
        internalLinksBound = true;
        document.addEventListener("click", function (event) {
            var link = event.target.closest
                ? event.target.closest("a[href]") : null;
            if (!link || (link.getAttribute("href") || "").charAt(0) !== "#") {
                return;
            }
            event.preventDefault();
            var targetId = link.getAttribute("href").slice(1);
            try {
                targetId = decodeURIComponent(targetId);
            } catch (error) {
                return;
            }
            var target = document.getElementById(targetId);
            if (target) {
                target.scrollIntoView({block: "start"});
            }
        });
    }

    function requestMoreContent() {
        if (moreContentPending || !window.nebulaPreview
            || typeof window.nebulaPreview.requestMorePreviewContent
                !== "function") {
            return;
        }
        moreContentPending = true;
        window.nebulaPreview.requestMorePreviewContent();
        window.setTimeout(function () {
            moreContentPending = false;
        }, 250);
    }

    function connectFastBridge() {
        if (typeof QWebChannel === "undefined" || !window.qt
            || !window.qt.webChannelTransport) {
            return;
        }
        new QWebChannel(window.qt.webChannelTransport, function (channel) {
            window.nebulaPreview = channel.objects.nebulaPreview;
        });
        window.addEventListener("scroll", function () {
            var maximum = Math.max(
                0, document.documentElement.scrollHeight - window.innerHeight);
            if (maximum - window.scrollY < 900) {
                requestMoreContent();
            }
        }, {passive: true});
    }

    function reindexFastPreview() {
        var content = document.querySelector(".markdown-content");
        if (!content) {
            return;
        }
        var sections = content.querySelectorAll(
            ".nebula-preview-section");
        sections.forEach(function (section, index) {
            section.dataset.nebulaSectionIndex = String(index);
        });
        var headings = content.querySelectorAll(
            "h1,h2,h3,h4,h5,h6");
        headings.forEach(function (heading, index) {
            heading.id = "md-heading-" + index;
        });
    }

    function loadHighlightLibrary(callback) {
        if (window.hljs) {
            callback();
            return;
        }
        highlightCallbacks.push(callback);
        if (window.nebulaHighlightLoading) {
            return;
        }
        window.nebulaHighlightLoading = true;
        var script = document.createElement("script");
        script.src = "qrc:///webvendor/highlight.min.js";
        script.onload = function () {
            var callbacks = highlightCallbacks.slice();
            highlightCallbacks.length = 0;
            callbacks.forEach(function (queued) {
                queued();
            });
        };
        script.onerror = function () {
            window.nebulaHighlightLoading = false;
        };
        document.head.appendChild(script);
    }

    function loadKaTeX(callback) {
        if (window.katex) {
            callback();
            return;
        }
        mathCallbacks.push(callback);
        if (window.nebulaKatexLoading) {
            return;
        }
        window.nebulaKatexLoading = true;
        var stylesheet = document.createElement("link");
        stylesheet.rel = "stylesheet";
        stylesheet.href = "qrc:///webvendor/katex/katex.min.css";
        document.head.appendChild(stylesheet);
        var script = document.createElement("script");
        script.src = "qrc:///webvendor/katex/katex.min.js";
        script.onload = function () {
            var callbacks = mathCallbacks.slice();
            mathCallbacks.length = 0;
            callbacks.forEach(function (queued) {
                queued();
            });
        };
        script.onerror = function () {
            window.nebulaKatexLoading = false;
        };
        document.head.appendChild(script);
    }

    function scheduleVisibleHighlighting() {
        var codes = Array.from(document.querySelectorAll(
            ".markdown-content pre code:not([data-nebula-fast-code])"));
        if (!codes.length || typeof IntersectionObserver !== "function") {
            return;
        }
        codes.forEach(function (code) {
            code.dataset.nebulaFastCode = "1";
        });
        var observer = new IntersectionObserver(function (entries) {
            var visibleCodes = entries
                .filter(function (entry) { return entry.isIntersecting; })
                .map(function (entry) { return entry.target; });
            visibleCodes.forEach(function (code) {
                observer.unobserve(code);
            });
            if (!visibleCodes.length) {
                return;
            }
            loadHighlightLibrary(function () {
                visibleCodes.forEach(function (code) {
                    try {
                        window.hljs.highlightElement(code);
                    } catch (error) {
                        console.warn("highlight.js:", error);
                    }
                });
            });
        }, {rootMargin: "350px 0px"});
        codes.forEach(function (code) {
            observer.observe(code);
        });
    }

    function scheduleVisibleMath() {
        var equations = Array.from(document.querySelectorAll(
            "x-equation:not([data-nebula-fast-math])"));
        if (!equations.length || typeof IntersectionObserver !== "function") {
            return;
        }
        equations.forEach(function (equation) {
            equation.dataset.nebulaFastMath = "1";
        });
        var observer = new IntersectionObserver(function (entries) {
            var visibleEquations = entries
                .filter(function (entry) { return entry.isIntersecting; })
                .map(function (entry) { return entry.target; });
            visibleEquations.forEach(function (equation) {
                observer.unobserve(equation);
            });
            if (!visibleEquations.length) {
                return;
            }
            loadKaTeX(function () {
                visibleEquations.forEach(function (equation) {
                    var display =
                        equation.getAttribute("type") === "display";
                    var target = document.createElement(
                        display ? "div" : "span");
                    target.className =
                        display ? "math-display" : "math-inline";
                    try {
                        window.katex.render(
                            equation.textContent, target, {
                                displayMode: display,
                                throwOnError: false
                            });
                        equation.replaceWith(target);
                    } catch (error) {
                        equation.classList.add("math-error");
                    }
                });
            });
        }, {rootMargin: "350px 0px"});
        equations.forEach(function (equation) {
            observer.observe(equation);
        });
    }

    function scheduleFastEnhancement() {
        bindInternalLinks();
        window.clearTimeout(fastEnhanceTimer);
        fastEnhanceTimer = window.setTimeout(function () {
            scheduleVisibleHighlighting();
            scheduleVisibleMath();
        }, 180);
    }

    window.nebulaReplaceMarkdownContent = function (html, scrollRatio) {
        var content = document.querySelector(".markdown-content");
        if (!content) {
            return false;
        }
        content.innerHTML = html;
        reindexFastPreview();
        window.nebulaRenderComplete = true;
        window.requestAnimationFrame(function () {
            var maximum = Math.max(
                0, document.documentElement.scrollHeight - window.innerHeight);
            window.scrollTo(
                0, Math.round(maximum
                    * Math.max(0, Math.min(1, Number(scrollRatio) || 0))));
            scheduleFastEnhancement();
        });
        return true;
    };

    window.nebulaAppendMarkdownContent = function (html, finalChunk) {
        var content = document.querySelector(".markdown-content");
        if (!content) {
            return false;
        }
        content.insertAdjacentHTML("beforeend", html);
        reindexFastPreview();
        if (finalChunk) {
            window.nebulaRenderComplete = true;
        }
        scheduleFastEnhancement();
        return true;
    };

    window.nebulaUpdateFastSections = function (
        htmlSections, startIndex, deleteCount) {
        var content = document.querySelector(".markdown-content");
        if (!content) {
            return false;
        }
        var previousScrollY = window.scrollY;
        var sections = Array.from(content.querySelectorAll(
            ".nebula-preview-section"));
        var reference = sections[startIndex + deleteCount] || null;
        for (var index = 0; index < deleteCount; ++index) {
            var oldSection = sections[startIndex + index];
            if (oldSection) {
                oldSection.remove();
            }
        }
        htmlSections.forEach(function (html) {
            var template = document.createElement("template");
            template.innerHTML = html;
            var section = template.content.firstElementChild;
            if (section) {
                content.insertBefore(section, reference);
            }
        });
        reindexFastPreview();
        window.requestAnimationFrame(function () {
            window.scrollTo(0, previousScrollY);
        });
        scheduleFastEnhancement();
        window.nebulaRenderComplete = true;
        return true;
    };

    function ready() {
        bindInternalLinks();
        connectFastBridge();
        window.nebulaRenderComplete = true;
        scheduleFastEnhancement();
    }

    if (document.readyState === "loading") {
        document.addEventListener("DOMContentLoaded", ready);
    } else {
        ready();
    }
})();
</script>
)JS");
    document.replace(
        QStringLiteral("</body>"),
        fastScript + QStringLiteral("</body>"));
    return document;
}

QString MarkdownEditorWindow::buildQmlPreviewFragment(
    const QString& html) const
{
    static const QRegularExpression imageTag(
        QStringLiteral("<img\\b[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression sourceAttribute(
        QStringLiteral("\\bsrc\\s*=\\s*(['\"])(.*?)\\1"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression widthAttribute(
        QStringLiteral("\\s+width\\s*=\\s*(['\"]).*?\\1"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression heightAttribute(
        QStringLiteral("\\s+height\\s*=\\s*(['\"]).*?\\1"),
        QRegularExpression::CaseInsensitiveOption);

    const int availableWidth = qMax(180, m_qmlPreview->width() - 64);
    QString result;
    int cursor = 0;
    auto matches = imageTag.globalMatch(html);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        result += html.mid(cursor, match.capturedStart() - cursor);
        cursor = match.capturedEnd();

        const QRegularExpressionMatch sourceMatch =
            sourceAttribute.match(match.captured());
        const QUrl imageUrl(sourceMatch.hasMatch()
                                ? sourceMatch.captured(2) : QString());
        QImage image(imageUrl.isLocalFile() ? imageUrl.toLocalFile() : QString());
        if (image.isNull()) {
            result += match.captured();
            continue;
        }

        const QSize scaled = image.size().scaled(
            QSize(availableWidth, 2000), Qt::KeepAspectRatio);
        QString tag = match.captured();
        tag.remove(widthAttribute);
        tag.remove(heightAttribute);
        tag.chop(1);
        tag += QStringLiteral(" width=\"%1\" height=\"%2\">")
            .arg(scaled.width())
            .arg(scaled.height());
        result += tag;
    }
    result += html.mid(cursor);
    return result;
}

QString MarkdownEditorWindow::buildPreviewDocument(const QString& html) const
{
    DesignThemeManager* theme = DesignThemeManager::instance();
    const QString background = themeColor(
        QStringLiteral("appSurface"), "#181D24").name();
    const QString text = themeColor(
        QStringLiteral("appText"), "#E8EDF5").name();
    const QString muted = themeColor(
        QStringLiteral("appTextMuted"), "#9AA7B8").name();
    const QString accent = themeColor(
        QStringLiteral("appAccent"), "#84B4FF").name();
    const QString border = themeColor(
        QStringLiteral("appBorder"), "#344052").name();
    const QString codeBackground = themeColor(
        QStringLiteral("appCodeSurface"), "#111827").name();
    const QString codeText = themeColor(
        QStringLiteral("appCodeText"), "#F9A8D4").name();
    const QString quoteBackground = themeColor(
        QStringLiteral("appSurfaceRaised"), "#202833").name();
    const QString tableHeader = themeColor(
        QStringLiteral("appSurfaceRaised"), "#202833").name();
    const QString scrollbar = themeColor(
        QStringLiteral("appScrollbar"), border).name();
    const QString scrollbarHover = themeColor(
        QStringLiteral("appScrollbarHover"), accent).name();
    const QString family = theme->stringValue(
        QStringLiteral("typography.familySans"),
        QStringLiteral("Microsoft YaHei UI"));
    const QString monoFamily = theme->stringValue(
        QStringLiteral("typography.familyMono"),
        QStringLiteral("Consolas"));
    const QString bodySize = theme->stringValue(
        QStringLiteral("typography.sizeBody"), QStringLiteral("10pt"));

    // QTextDocument supports a practical subset of CSS. These rules keep the
    // preview readable without introducing a WebEngine dependency here.
    QString document = QStringLiteral(
        "<!DOCTYPE html><html><head><meta charset=\"utf-8\"/>"
        "<style>"
        "*,*::before,*::after{box-sizing:border-box;}"
        ":root{--md-background:@BACKGROUND@;--md-surface:@QUOTE_BG@;"
        "--md-text:@TEXT@;--md-muted:@MUTED@;--md-accent:@ACCENT@;"
        "--md-border:@BORDER@;--md-code-background:@CODE_BG@;"
        "--md-dark-mode:@DARK_MODE@;}"
        "body{background:@BACKGROUND@;color:@TEXT@;"
        "font-family:'@FAMILY@';font-size:@BODY_SIZE@;"
        "margin:0;padding:0;line-height:1.65;overflow-x:hidden;}"
        ".markdown-content{width:100%;max-width:1080px;"
        "margin:0 auto;padding:8px 32px 28px 32px;}"
        ".markdown-content>*{content-visibility:auto;"
        "contain-intrinsic-size:auto 48px;}"
        "@media (max-width:720px){.markdown-content{"
        "padding:8px 18px 24px 18px;}}"
        "html{scrollbar-width:thin;scrollbar-color:@SCROLLBAR@ transparent;}"
        "::-webkit-scrollbar{width:10px;height:10px;}"
        "::-webkit-scrollbar-track{background:transparent;}"
        "::-webkit-scrollbar-thumb{background:@SCROLLBAR@;"
        "border:2px solid transparent;background-clip:padding-box;"
        "border-radius:8px;min-height:28px;}"
        "::-webkit-scrollbar-thumb:hover{background:@SCROLLBAR_HOVER@;"
        "border:2px solid transparent;background-clip:padding-box;}"
        "::-webkit-scrollbar-button{display:none;width:0;height:0;}"
        "::-webkit-scrollbar-corner{background:transparent;}"
        "p{margin:0 0 12px 0;}"
        "h1,h2,h3,h4,h5,h6{color:@ACCENT@;margin:24px 0 10px 0;"
        "font-weight:600;}"
        "h1{font-size:27px;border-bottom:1px solid @BORDER@;"
        "padding-bottom:7px;}"
        "h2{font-size:22px;}h3{font-size:18px;}h4{font-size:16px;}"
        "a{color:@ACCENT@;text-decoration:none;}"
        "img{max-width:100%;height:auto;margin:8px 0;"
        "border-radius:4px;cursor:zoom-in;}"
        "strong{font-weight:700;}em{font-style:italic;}"
        "blockquote{margin:14px 0;padding:9px 14px;"
        "border-left:4px solid @ACCENT@;background:@QUOTE_BG@;"
        "color:@MUTED@;}"
        "code{font-family:'@MONO@';"
        "background:@CODE_BG@;color:@CODE_TEXT@;padding:1px 4px;}"
        "pre{white-space:pre-wrap;font-family:'@MONO@';"
        "background:@CODE_BG@;color:@CODE_TEXT@;"
        "border:1px solid @BORDER@;padding:12px 14px;"
        "margin:12px 0;}"
        "pre code,pre code.hljs{background:transparent;padding:0;}"
        ".code-shell{margin:12px 0;"
        "border:1px solid @BORDER@;border-radius:6px;"
        "overflow:hidden;background:@CODE_BG@;}"
        ".code-shell pre{margin:0;border:0;padding:12px 14px;"
        "background:transparent;overflow-x:auto;white-space:pre;"
        "tab-size:4;}"
        ".code-with-lines{counter-reset:nebula-code-line;"
        "display:block;min-width:max-content;}"
        ".code-line{display:block;min-height:1.65em;"
        "padding:0 6px;margin:0 -6px;"
        "counter-increment:nebula-code-line;}"
        ".code-line::before{content:counter(nebula-code-line);"
        "display:inline-block;width:2.8em;margin-right:12px;"
        "color:@MUTED@;text-align:right;user-select:none;"
        "pointer-events:none;}"
        ".code-line.is-highlighted{background:rgba(127,180,255,.15);"
        "box-shadow:inset 3px 0 @ACCENT@;}"
        ".code-toolbar{display:flex;align-items:center;"
        "justify-content:space-between;gap:12px;padding:5px 10px;"
        "background:rgba(127,127,127,.09);color:@MUTED@;"
        "border-bottom:1px solid @BORDER@;font-family:'@FAMILY@';"
        "font-size:12px;}"
        ".code-language{text-transform:lowercase;letter-spacing:.02em;}"
        ".code-toolbar button{border:0;background:transparent;"
        "color:@MUTED@;font:inherit;padding:2px 7px;border-radius:4px;"
        "cursor:pointer;}"
        ".code-toolbar button:hover{color:@TEXT@;"
        "background:rgba(127,127,127,.14);}"
        ".code-toolbar button:focus-visible{outline:1px solid @ACCENT@;"
        "outline-offset:1px;}"
        ".hljs-comment,.hljs-quote{color:@MUTED@;font-style:italic;}"
        ".hljs-keyword,.hljs-selector-tag,.hljs-built_in{color:@ACCENT@;}"
        ".hljs-string,.hljs-attr,.hljs-template-variable{color:#86efac;}"
        ".hljs-number,.hljs-literal,.hljs-symbol{color:#f9a8d4;}"
        ".hljs-title,.hljs-function,.hljs-section{font-weight:600;}"
        ".katex-display{margin:14px 0;overflow-x:auto;overflow-y:hidden;}"
        ".math-error{color:#ff8a80;}"
        ".table-scroll{width:100%;max-width:100%;overflow-x:auto;"
        "margin:14px 0;border-radius:4px;}"
        ".table-scroll:focus{outline:1px solid @ACCENT@;"
        "outline-offset:2px;}"
        "table{border-collapse:collapse;margin:14px 0;width:100%;}"
        ".table-scroll table{margin:0;width:max-content;min-width:100%;}"
        "th,td{border:1px solid @BORDER@;padding:7px 10px;text-align:left;}"
        "th{background:@TABLE_HEADER@;font-weight:600;}"
        ".task-list-item{list-style:none;margin-left:-20px;}"
        "span.task-checkbox{display:inline-block;width:18px;"
        "margin-right:6px;color:@ACCENT@;text-align:center;"
        "font-weight:600;}"
        "button.task-checkbox{display:inline-flex;align-items:center;"
        "justify-content:center;width:18px;height:18px;padding:0;"
        "margin:0 6px 0 0;border:1px solid @BORDER@;border-radius:4px;"
        "background:@CODE_BG@;color:@TEXT@;font:700 12px/1 sans-serif;"
        "vertical-align:-3px;cursor:pointer;}"
        "button.task-checkbox:hover{border-color:@ACCENT@;}"
        "button.task-checkbox.is-checked{background:@ACCENT@;"
        "border-color:@ACCENT@;color:@BACKGROUND@;}"
        ".task-checkbox:focus-visible{outline:2px solid @ACCENT@;"
        "outline-offset:2px;}"
        "sup a{display:inline-block;padding:0 2px;color:@ACCENT@;"
        "font-weight:600;text-decoration:none;}"
        ".footnotes{margin-top:32px;padding-top:14px;"
        "border-top:1px solid @BORDER@;color:@MUTED@;font-size:.92em;}"
        ".footnotes>h2,.footnotes>h3{font-size:16px;color:@TEXT@;"
        "margin:0 0 8px 0;border:0;padding:0;}"
        ".footnotes ol{margin:0 0 0 22px;padding:0;}"
        ".footnotes li{margin:6px 0;}"
        ".footnote-backref{margin-left:5px;text-decoration:none;}"
        ".anchor-target{animation:nebula-anchor-flash 1.4s ease;}"
        "@keyframes nebula-anchor-flash{0%,35%{"
        "background:rgba(127,180,255,.22);}100%{background:transparent;}}"
        ) + QStringLiteral(
        ".markdown-alert{margin:14px 0;padding:10px 14px;"
        "border:1px solid @BORDER@;border-left-width:4px;"
        "border-radius:6px;background:@QUOTE_BG@;color:@TEXT@;}"
        ".markdown-alert-title{display:flex;align-items:center;gap:7px;"
        "margin:0 0 5px 0;font-weight:600;line-height:1.4;}"
        ".markdown-alert-icon{display:inline-flex;align-items:center;"
        "justify-content:center;width:16px;height:16px;flex:0 0 16px;"
        "border:1px solid currentColor;border-radius:50%;"
        "font-size:10px;font-weight:700;line-height:1;}"
        ".markdown-alert-content> :first-child{margin-top:0;}"
        ".markdown-alert-content> :last-child{margin-bottom:0;}"
        ".markdown-alert-note{border-color:rgba(68,147,248,.34);"
        "border-left-color:#4493f8;background:rgba(56,139,253,.10);}"
        ".markdown-alert-note .markdown-alert-title{color:#4493f8;}"
        ".markdown-alert-tip{border-color:rgba(63,185,80,.34);"
        "border-left-color:#3fb950;background:rgba(63,185,80,.10);}"
        ".markdown-alert-tip .markdown-alert-title{color:#3fb950;}"
        ".markdown-alert-important{border-color:rgba(163,113,247,.36);"
        "border-left-color:#a371f7;background:rgba(163,113,247,.10);}"
        ".markdown-alert-important .markdown-alert-title{color:#a371f7;}"
        ".markdown-alert-warning{border-color:rgba(210,153,34,.38);"
        "border-left-color:#d29922;background:rgba(210,153,34,.11);}"
        ".markdown-alert-warning .markdown-alert-title{color:#d29922;}"
        ".markdown-alert-caution{border-color:rgba(248,81,73,.38);"
        "border-left-color:#f85149;background:rgba(248,81,73,.10);}"
        ".markdown-alert-caution .markdown-alert-title{color:#f85149;}"
        ".admonition-note,.admonition-tip,.admonition-important,"
        ".admonition-warning,.admonition-caution{margin:14px 0;"
        "padding:10px 14px;border:1px solid @BORDER@;"
        "border-left-width:4px;border-radius:6px;"
        "background:@QUOTE_BG@;color:@TEXT@;}"
        ".admonition-title{display:flex;align-items:center;"
        "margin:0 0 5px 0;color:inherit;font-weight:600;"
        "line-height:1.4;text-transform:capitalize;}"
        ".admonition-title::before{display:inline-flex;"
        "align-items:center;justify-content:center;width:16px;"
        "height:16px;flex:0 0 16px;margin-right:7px;border:1px solid;"
        "border-radius:50%;font-size:10px;font-weight:700;"
        "line-height:1;content:\"!\";}"
        ".admonition-note{border-color:rgba(68,147,248,.34);"
        "border-left-color:#4493f8;background:rgba(56,139,253,.10);}"
        ".admonition-note .admonition-title{color:#4493f8;}"
        ".admonition-note .admonition-title::before{content:\"i\";}"
        ".admonition-tip{border-color:rgba(63,185,80,.34);"
        "border-left-color:#3fb950;background:rgba(63,185,80,.10);}"
        ".admonition-tip .admonition-title{color:#3fb950;}"
        ".admonition-tip .admonition-title::before{content:\"✓\";"
        "border-color:#3fb950;}"
        ".admonition-important{border-color:rgba(163,113,247,.36);"
        "border-left-color:#a371f7;background:rgba(163,113,247,.10);}"
        ".admonition-important .admonition-title{color:#a371f7;}"
        ".admonition-warning{border-color:rgba(210,153,34,.38);"
        "border-left-color:#d29922;background:rgba(210,153,34,.11);}"
        ".admonition-warning .admonition-title{color:#d29922;}"
        ".admonition-caution{border-color:rgba(248,81,73,.38);"
        "border-left-color:#f85149;background:rgba(248,81,73,.10);}"
        ".admonition-caution .admonition-title{color:#f85149;}"
        ".admonition-caution .admonition-title::before{content:\"×\";"
        "border-color:#f85149;}"
        ".markdown-image-figure{display:table;max-width:100%;"
        "margin:14px 0;text-align:left;}"
        ".markdown-image-figure>a,.markdown-image-figure>p{"
        "display:block;margin:0;}"
        ".markdown-image-figure img{margin:0;}"
        ".markdown-image-figure figcaption{margin-top:6px;"
        "color:@MUTED@;font-size:.9em;line-height:1.45;"
        "text-align:left;}"
        ".mermaid-diagram{margin:16px 0;padding:16px;"
        "border:1px solid @BORDER@;border-radius:6px;"
        "background:@QUOTE_BG@;overflow:auto;text-align:center;"
        "position:relative;padding-top:48px;}"
        ".mermaid-diagram svg{display:block;max-width:100%;height:auto;"
        "margin:0 auto;}"
        ".mermaid-toolbar{position:absolute;top:8px;right:10px;"
        "display:flex;align-items:center;gap:3px;z-index:2;}"
        ".mermaid-toolbar button{min-width:26px;height:24px;padding:0 6px;"
        "border:1px solid @BORDER@;border-radius:4px;"
        "background:@BACKGROUND@;color:@MUTED@;"
        "font:12px/1 '@FAMILY@';cursor:pointer;}"
        ".mermaid-toolbar button:hover{color:@TEXT@;"
        "border-color:@ACCENT@;}"
        ".mermaid-diagram.mermaid-error{text-align:left;"
        "border-color:rgba(248,81,73,.5);}"
        ".mermaid-error-message{margin:0 0 10px 0;color:#f85149;"
        "font-weight:600;}"
        ".markdown-image-overlay{position:fixed;top:0;right:0;"
        "bottom:0;left:0;width:100%;height:100%;"
        "z-index:2147483647;display:flex;align-items:center;"
        "justify-content:center;background:rgba(0,0,0,.82);"
        "opacity:0;visibility:hidden;pointer-events:none;"
        "transition:opacity .16s ease,visibility .16s ease;}"
        ".markdown-image-overlay.is-open{opacity:1;visibility:visible;"
        "pointer-events:auto;}"
        ".markdown-image-overlay>img{max-width:92vw;max-height:88vh;"
        "margin:0;border-radius:6px;cursor:default;"
        "box-shadow:0 18px 60px rgba(0,0,0,.5);}"
        ".markdown-image-close{position:absolute;top:16px;right:20px;"
        "width:34px;height:34px;border:1px solid rgba(255,255,255,.28);"
        "border-radius:50%;background:rgba(20,20,20,.72);color:#fff;"
        "font:22px/1 sans-serif;cursor:pointer;}"
        ".markdown-image-close:hover{background:rgba(60,60,60,.9);}"
        "hr{border:0;border-top:1px solid @BORDER@;margin:22px 0;}"
        "ul,ol{margin:8px 0 12px 24px;padding:0;}"
        "li{margin:3px 0;}"
        "del{text-decoration:line-through;}"
        "@media print{.code-toolbar button,.mermaid-toolbar,"
        ".markdown-image-overlay{display:none!important;}"
        ".mermaid-diagram{padding-top:16px;}"
        ".code-shell,.mermaid-diagram,table,.markdown-alert,"
        ".markdown-image-figure{break-inside:avoid;}"
        "h1,h2,h3,h4,h5,h6{break-after:avoid;}"
        "a{text-decoration:underline;}"
        "*{-webkit-print-color-adjust:exact;print-color-adjust:exact;}}"
        "</style></head><body><div class=\"markdown-content\">"
        "@HTML@</div></body></html>");

    document.replace(QStringLiteral("@BACKGROUND@"), background);
    document.replace(QStringLiteral("@TEXT@"), text);
    document.replace(QStringLiteral("@MUTED@"), muted);
    document.replace(QStringLiteral("@ACCENT@"), accent);
    document.replace(QStringLiteral("@BORDER@"), border);
    document.replace(QStringLiteral("@CODE_BG@"), codeBackground);
    document.replace(QStringLiteral("@CODE_TEXT@"), codeText);
    document.replace(QStringLiteral("@QUOTE_BG@"), quoteBackground);
    document.replace(QStringLiteral("@TABLE_HEADER@"), tableHeader);
    document.replace(QStringLiteral("@SCROLLBAR@"), scrollbar);
    document.replace(QStringLiteral("@SCROLLBAR_HOVER@"), scrollbarHover);
    document.replace(QStringLiteral("@FAMILY@"), family);
    document.replace(QStringLiteral("@MONO@"), monoFamily);
    document.replace(QStringLiteral("@BODY_SIZE@"), bodySize);
    document.replace(
        QStringLiteral("@DARK_MODE@"),
        isDarkTheme() ? QStringLiteral("1") : QStringLiteral("0"));
    document.replace(QStringLiteral("@HTML@"), html);
    return document;
}

void MarkdownEditorWindow::newDocument()
{
    addDocumentTab(QString(), QString());
    m_editor->setFocus();
    statusBar()->showMessage(tr("已新建标签页"), 2000);
}

bool MarkdownEditorWindow::saveDocument()
{
    if (m_currentFile.isEmpty()) {
        return saveDocumentAs();
    }
    return writeDocument(m_currentFile);
}

bool MarkdownEditorWindow::saveDocumentAs()
{
    QString suggested = m_currentFile;
    if (suggested.isEmpty()) {
        const QString documents = QFileInfo(
            QStandardPaths::writableLocation(
                QStandardPaths::DocumentsLocation)).absoluteFilePath();
        suggested = documents + QStringLiteral("/未命名.md");
    }

    QString filePath = QFileDialog::getSaveFileName(
        this,
        tr("保存 Markdown 文件"),
        suggested,
        tr("Markdown 文件 (*.md);;所有文件 (*)"));
    if (filePath.isEmpty()) {
        return false;
    }
    if (QFileInfo(filePath).suffix().isEmpty()) {
        filePath += QStringLiteral(".md");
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

    m_currentFile = QFileInfo(filePath).absoluteFilePath();
    m_savedContent = m_editor->toPlainText();
    m_dirty = false;
    if (m_currentDocumentIndex >= 0) {
        DocumentTab* tab = m_documents.at(m_currentDocumentIndex);
        tab->filePath = m_currentFile;
        tab->savedContent = m_savedContent;
        tab->title = QFileInfo(filePath).fileName();
        tab->dirty = false;
        updateDocumentTabPresentation(m_currentDocumentIndex);
    }
    updateWindowTitle();
    statusBar()->showMessage(
        tr("已保存 %1").arg(QFileInfo(filePath).fileName()), 3000);
    return true;
}

bool MarkdownEditorWindow::maybeSave()
{
    if (!m_dirty) {
        return true;
    }

    const QMessageBox::StandardButton choice = QMessageBox::warning(
        this,
        tr("文档尚未保存"),
        tr("要保存对“%1”的修改吗？")
            .arg(m_currentDocumentIndex >= 0
                     ? m_documents.at(m_currentDocumentIndex)->title
                     : fileDisplayName(m_currentFile)),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);
    if (choice == QMessageBox::Save) {
        return saveDocument();
    }
    return choice == QMessageBox::Discard;
}

void MarkdownEditorWindow::wrapSelection(const QString& before,
                                         const QString& after,
                                         const QString& placeholder)
{
    QTextCursor cursor = m_editor->textCursor();
    QString selected = cursor.selectedText();
    selected.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    if (selected.isEmpty()) {
        selected = placeholder;
    }

    const int selectionStart = cursor.selectionStart();
    cursor.beginEditBlock();
    cursor.insertText(before + selected + after);
    cursor.endEditBlock();

    QTextCursor restored = m_editor->textCursor();
    restored.setPosition(selectionStart + before.size());
    restored.setPosition(selectionStart + before.size() + selected.size(),
                         QTextCursor::KeepAnchor);
    m_editor->setTextCursor(restored);
    m_editor->setFocus();
}

void MarkdownEditorWindow::applyLinePrefix(const QString& prefix, bool toggle)
{
    QTextCursor cursor = m_editor->textCursor();
    QTextDocument* document = m_editor->document();
    const int firstBlock =
        document->findBlock(cursor.selectionStart()).blockNumber();
    int lastBlock = document->findBlock(cursor.selectionEnd()).blockNumber();
    if (selectionEndsAtBlockStart(cursor) && lastBlock > firstBlock) {
        --lastBlock;
    }

    QTextCursor edit(document);
    edit.beginEditBlock();
    for (int blockNumber = firstBlock;
         blockNumber <= lastBlock;
         ++blockNumber) {
        QTextBlock block = document->findBlockByNumber(blockNumber);
        if (!block.isValid()) {
            continue;
        }
        QTextCursor line(block);
        line.movePosition(QTextCursor::StartOfBlock);
        line.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        const QString original = line.selectedText();
        const bool alreadyApplied =
            toggle && original.startsWith(prefix);
        line.insertText(alreadyApplied
                            ? stripLineMarker(original)
                            : prefix + stripLineMarker(original));
    }
    edit.endEditBlock();

    QTextCursor restored(document);
    const QTextBlock first = document->findBlockByNumber(firstBlock);
    const QTextBlock last = document->findBlockByNumber(lastBlock);
    restored.setPosition(first.position());
    restored.setPosition(last.position() + qMax(0, last.length() - 1),
                         QTextCursor::KeepAnchor);
    m_editor->setTextCursor(restored);
    m_editor->setFocus();
}

void MarkdownEditorWindow::applyNumberedList()
{
    QTextCursor cursor = m_editor->textCursor();
    QTextDocument* document = m_editor->document();
    const int firstBlock =
        document->findBlock(cursor.selectionStart()).blockNumber();
    int lastBlock = document->findBlock(cursor.selectionEnd()).blockNumber();
    if (selectionEndsAtBlockStart(cursor) && lastBlock > firstBlock) {
        --lastBlock;
    }

    QTextCursor edit(document);
    edit.beginEditBlock();
    int itemNumber = 1;
    for (int blockNumber = firstBlock;
         blockNumber <= lastBlock;
         ++blockNumber) {
        QTextBlock block = document->findBlockByNumber(blockNumber);
        if (!block.isValid()) {
            continue;
        }
        QTextCursor line(block);
        line.movePosition(QTextCursor::StartOfBlock);
        line.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        line.insertText(
            QStringLiteral("%1. %2")
                .arg(itemNumber++)
                .arg(stripLineMarker(line.selectedText())));
    }
    edit.endEditBlock();
    focusEditorAtEnd();
}

void MarkdownEditorWindow::insertCodeBlock()
{
    QTextCursor cursor = m_editor->textCursor();
    QString selected = cursor.selectedText();
    selected.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));

    if (selected.isEmpty()) {
        cursor.beginEditBlock();
        cursor.insertText(QStringLiteral("```cpp\n\n```"));
        cursor.endEditBlock();
        cursor.movePosition(QTextCursor::Up);
        cursor.movePosition(QTextCursor::EndOfBlock);
        m_editor->setTextCursor(cursor);
    } else {
        const int selectionStart = cursor.selectionStart();
        cursor.beginEditBlock();
        cursor.insertText(QStringLiteral("```\n") + selected
                          + QStringLiteral("\n```"));
        cursor.endEditBlock();
        QTextCursor restored = m_editor->textCursor();
        restored.setPosition(selectionStart + 4);
        restored.setPosition(selectionStart + 4 + selected.size(),
                             QTextCursor::KeepAnchor);
        m_editor->setTextCursor(restored);
    }
    m_editor->setFocus();
}

void MarkdownEditorWindow::insertLink()
{
    bool accepted = false;
    const QString url = QInputDialog::getText(
        this,
        tr("插入链接"),
        tr("链接地址："),
        QLineEdit::Normal,
        QStringLiteral("https://"),
        &accepted);
    if (!accepted || url.trimmed().isEmpty()) {
        return;
    }

    QTextCursor cursor = m_editor->textCursor();
    QString selected = cursor.selectedText();
    selected.replace(QChar::ParagraphSeparator, QLatin1Char(' '));
    if (selected.isEmpty()) {
        selected = tr("链接文字");
    }
    wrapSelection(QStringLiteral("["),
                  QStringLiteral("](%1)").arg(url.trimmed()),
                  selected);
}

void MarkdownEditorWindow::insertImage()
{
    const QString startDirectory = m_currentFile.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)
        : QFileInfo(m_currentFile).absolutePath();
    const QString imagePath = QFileDialog::getOpenFileName(
        this,
        tr("插入本地图片"),
        startDirectory,
        tr("图片文件 (*.png *.jpg *.jpeg *.gif *.bmp *.webp *.svg);;所有文件 (*)"));
    if (imagePath.isEmpty()) {
        return;
    }

    QString alt = QFileInfo(imagePath).completeBaseName();
    alt.replace(QLatin1Char('['), QStringLiteral("\\["));
    alt.replace(QLatin1Char(']'), QStringLiteral("\\]"));

    QString source;
    if (m_currentFile.isEmpty()) {
        source = QUrl::fromLocalFile(QFileInfo(imagePath).absoluteFilePath())
                     .toString(QUrl::FullyEncoded);
    } else {
        source = QDir(QFileInfo(m_currentFile).absolutePath())
                     .relativeFilePath(QFileInfo(imagePath).absoluteFilePath());
        source = QDir::fromNativeSeparators(source);
    }
    if (source.contains(QLatin1Char(' '))
        || source.contains(QLatin1Char('('))
        || source.contains(QLatin1Char(')'))) {
        source = QLatin1Char('<') + source + QLatin1Char('>');
    }

    QTextCursor cursor = m_editor->textCursor();
    const QString prefix = cursor.block().text().trimmed().isEmpty()
        ? QString() : QStringLiteral("\n\n");
    cursor.insertText(
        prefix + QStringLiteral("![%1](%2)").arg(alt, source)
        + QStringLiteral("\n\n"));
    m_editor->setTextCursor(cursor);
    m_editor->setFocus();
    renderPreview();
    statusBar()->showMessage(tr("已插入图片：%1").arg(alt), 2500);
}

void MarkdownEditorWindow::insertTable()
{
    const QString table = QStringLiteral(
        "\n\n| 列 1 | 列 2 | 列 3 |\n"
        "| --- | --- | --- |\n"
        "| 内容 | 内容 | 内容 |\n"
        "| 内容 | 内容 | 内容 |\n\n");
    m_editor->textCursor().insertText(table);
    focusEditorAtEnd();
}

void MarkdownEditorWindow::insertHorizontalRule()
{
    m_editor->textCursor().insertText(QStringLiteral("\n\n---\n\n"));
    focusEditorAtEnd();
}

void MarkdownEditorWindow::focusEditorAtEnd()
{
    m_editor->setFocus();
    updateCursorStatus();
}
