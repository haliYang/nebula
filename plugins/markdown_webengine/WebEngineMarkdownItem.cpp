#include "WebEngineMarkdownItem.h"

#include "nebula/markdown/MarkdownRenderer.h"
#include "nebula/plugin/MarkdownWidgetPlugin.h"
#include "WebMarkdownBridge.h"

#include <QApplication>
#include <QDesktopServices>
#include <QGraphicsProxyWidget>
#include <QGraphicsView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPalette>
#include <QScrollBar>
#include <QSizePolicy>
#include <QTextDocument>
#include <QTimer>
#include <QUrl>
#include <QVariant>
#include <QWheelEvent>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineSettings>
#include <QWebEngineView>
#include <QtMath>

#include <functional>

namespace {
class SafeWebPage : public QWebEnginePage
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
        // QWebEnginePage::setHtml() 会使用 data: 或 about: 文档；这两个
        // 内部 scheme 允许加载。用户点击的链接已在上方单独处理并阻止导航。
        return url.scheme() == QStringLiteral("about")
            || url.scheme() == QStringLiteral("data")
            || url.scheme() == QStringLiteral("qrc");
    }
};

/**
 * @brief 将 WebEngine 内滚动转换为聊天场景滚动的嵌入视图。
 *
 * QGraphicsProxyWidget 中的 QWebEngineView 是独立原生控件，默认会把滚轮
 * 交给 Chromium。但消息网页高度固定且隐藏了自身滚动条，最终表现为鼠标
 * 停在回答正文上时外层对话区完全不动。这里在事件进入 Chromium 前拦截，
 * 再驱动所属 QGraphicsView 的垂直滚动条。
 */
class ChatWebEngineView final : public QWebEngineView
{
public:
    using WheelHandler = std::function<bool(QWheelEvent*)>;

    explicit ChatWebEngineView(QWidget* parent = nullptr)
        : QWebEngineView(parent)
    {
    }

    void setWheelHandler(WheelHandler handler)
    {
        m_wheelHandler = std::move(handler);
    }

protected:
    void wheelEvent(QWheelEvent* event) override
    {
        if (m_wheelHandler && m_wheelHandler(event)) {
            return;
        }
        QWebEngineView::wheelEvent(event);
    }

private:
    WheelHandler m_wheelHandler;
};

QString jsonStringLiteral(const QString& text)
{
    const QJsonArray array{text};
    QString encoded = QString::fromUtf8(
        QJsonDocument(array).toJson(QJsonDocument::Compact));
    encoded = encoded.mid(1, encoded.size() - 2);

    // JSON 序列化本身已经处理引号和反斜杠，但旧版嵌页脚本仍可能被
    // "</script>" 或 HTML 实体提前截断。把三个 HTML 敏感字符改成等价的
    // JavaScript Unicode 转义，既保持 JSON 字符串内容不变，也消除注入面。
    encoded.replace(QLatin1Char('<'), QStringLiteral("\\u003c"));
    encoded.replace(QLatin1Char('>'), QStringLiteral("\\u003e"));
    encoded.replace(QLatin1Char('&'), QStringLiteral("\\u0026"));
    return encoded;
}
}

WebEngineMarkdownItem::WebEngineMarkdownItem(
    QGraphicsItem* parent,
    Nebula::Plugin::IMarkdownGraphicsViewHost* host,
    const Nebula::Plugin::MarkdownWidgetTheme& theme)
    : QGraphicsObject(parent)
    , m_host(host)
    , m_theme(theme)
    , m_view(nullptr)
    , m_proxy(new QGraphicsProxyWidget(this))
    , m_channel(new QWebChannel(this))
    , m_bridge(new WebMarkdownBridge(this))
    , m_renderTimer(new QTimer(this))
{
    auto* webView = new ChatWebEngineView;
    webView->setWheelHandler([this](QWheelEvent* event) {
        return forwardWheelToChat(event);
    });
    m_view = webView;
    m_view->setContextMenuPolicy(Qt::NoContextMenu);
    m_view->setObjectName(QStringLiteral("webMarkdownView"));
    m_view->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    // 页面与 QWidget 两侧都使用父卡片表面色，避免首帧加载或 Chromium
    // 合成阶段短暂露出控件默认底色。
    m_surfaceColor = QColor(QStringLiteral("#181D24"));
    m_view->setPage(new SafeWebPage(m_view));
    m_view->page()->setBackgroundColor(m_surfaceColor);
    QPalette viewPalette = m_view->palette();
    viewPalette.setColor(QPalette::Window, m_surfaceColor);
    m_view->setPalette(viewPalette);
    m_view->setAutoFillBackground(true);
    m_channel->registerObject(QStringLiteral("nebula"), m_bridge);
    m_view->page()->setWebChannel(m_channel);

    QWebEngineSettings* settings = m_view->settings();
    settings->setAttribute(
        QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
    settings->setAttribute(
        QWebEngineSettings::LocalContentCanAccessFileUrls, false);
    settings->setAttribute(QWebEngineSettings::JavascriptCanOpenWindows, false);
    settings->setAttribute(QWebEngineSettings::JavascriptCanAccessClipboard, false);
    settings->setAttribute(QWebEngineSettings::PluginsEnabled, false);

    connect(m_view, &QWebEngineView::loadFinished, this,
        [this](bool ok) {
            m_pageReady = ok;
            updateDocumentHeight();
        });
    connect(m_bridge, &WebMarkdownBridge::contentChanged,
        this, &WebEngineMarkdownItem::updateDocumentHeight);


    m_proxy->setWidget(m_view);
    m_proxy->setPos(0, 0);
    m_view->setFixedSize(qCeil(m_width), qCeil(m_height));
    m_proxy->resize(qCeil(m_width), qCeil(m_height));
    // WebEngine 每帧都要执行 md4c、DOM 替换、源码高亮和公式增强。
    // 流式阶段没有必要按 token 重排 Chromium，合并到约 12 FPS 可以明显
    // 降低主线程与渲染进程之间的同步压力。
    m_renderTimer->setSingleShot(true);
    m_renderTimer->setInterval(80);
    connect(m_renderTimer, &QTimer::timeout,
        this, &WebEngineMarkdownItem::renderPage);
}

QRectF WebEngineMarkdownItem::boundingRect() const
{
    return QRectF(0, 0, m_width, m_height);
}

void WebEngineMarkdownItem::setMarkdown(
    const QString& markdown, qreal width, bool muted)
{
    const qreal nextWidth = qMax<qreal>(80, width);
    if (!qFuzzyCompare(m_width, nextWidth)) {
        prepareGeometryChange();
        m_width = nextWidth;
        // QWebEngineView 由 updateDocumentHeight() 设置了固定像素尺寸。
        // 若这里只调整 ProxyWidget，嵌入控件会继续保持旧宽度，直到异步
        // 高度回传后才缩窄；界面缩小时看起来就是代码块越过了回复卡片。
        // 因此宽度和高度必须在触发网页重排之前同步到实际像素尺寸。
        m_view->setFixedSize(qCeil(m_width), qCeil(m_height));
        m_proxy->resize(qCeil(m_width), qCeil(m_height));
    }
    m_markdown = markdown;
    m_muted = muted;
    scheduleRender();
}

void WebEngineMarkdownItem::setSurfaceColor(const QColor& color)
{
    if (!color.isValid() || color == m_surfaceColor) {
        return;
    }

    m_surfaceColor = color;
    if (m_view && m_view->page()) {
        m_view->page()->setBackgroundColor(m_surfaceColor);
    }
    if (m_view) {
        QPalette viewPalette = m_view->palette();
        viewPalette.setColor(QPalette::Window, m_surfaceColor);
        m_view->setPalette(viewPalette);
    }

    // 背景色写进了页面 CSS，因此需要重建一次页面；它只发生在角色或主题
    // 真正变化时，不会参与高频流式内容更新。
    m_fullReload = true;
    scheduleRender();
}

qreal WebEngineMarkdownItem::contentHeight() const
{
    return m_height;
}

QString WebEngineMarkdownItem::plainText() const
{
    return m_plainText;
}

void WebEngineMarkdownItem::setTheme(
    const Nebula::Plugin::MarkdownWidgetTheme& theme)
{
    m_theme = theme;
    m_fullReload = true;
    scheduleRender();
}

void WebEngineMarkdownItem::scheduleRender()
{
    if (!m_renderTimer->isActive()) {
        m_renderTimer->start();
    }
}

void WebEngineMarkdownItem::renderPage()
{
    const QString bodyHtml = MarkdownRenderer::toHtml(m_markdown);
    m_plainText = QTextDocument(bodyHtml).toPlainText();

    // 首次加载或主题变化时重载 CSS；流式增量只更新 content DOM，避免反复
    // 重建 WebEngine 页面和闪烁。
    if (!m_pageReady || m_fullReload) {
        m_fullReload = false;
        m_pageReady = false;
        m_view->setHtml(
            buildHtmlDocument(bodyHtml),
            QUrl(QStringLiteral("qrc:///webvendor/")));
        return;
    }

    const QString script = QStringLiteral(
        "document.getElementById('content').innerHTML = %1;"
        "enhanceNebulaContent();")
        .arg(jsonStringLiteral(bodyHtml));
    m_view->page()->runJavaScript(script, [this](const QVariant&) {
        updateDocumentHeight();
    });
}

void WebEngineMarkdownItem::updateDocumentHeight()
{
    if (!m_pageReady) {
        return;
    }
    m_view->page()->runJavaScript(
        QStringLiteral("Math.max(document.body.scrollHeight,"
                       "document.documentElement.scrollHeight)"),
        [this](const QVariant& value) {
            const qreal nextHeight = qMax<qreal>(
                24, qCeil(value.toDouble()));
            if (!qFuzzyCompare(m_height, nextHeight)) {
                prepareGeometryChange();
                m_height = nextHeight;
                m_view->setFixedSize(qCeil(m_width), qCeil(m_height));
                m_proxy->resize(qCeil(m_width), qCeil(m_height));
                if (m_host) {
                    m_host->markdownViewHeightChanged(m_height);
                }
            }
        });
}

bool WebEngineMarkdownItem::forwardWheelToChat(QWheelEvent* event)
{
    if (!event || !m_host) {
        return false;
    }
    if (!m_host->markdownViewScrollRequested(
            event->angleDelta().y(), event->pixelDelta().y())) {
        return false;
    }
    event->accept();
    return true;
}

QString WebEngineMarkdownItem::buildHtmlDocument(const QString& bodyHtml) const
{
    return QStringLiteral(
        "<!doctype html><html><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<link rel=\"stylesheet\" href=\"qrc:///webvendor/katex/katex.min.css\">"
        "<style>%1</style></head><body><div id=\"content\">%2</div>"
        "<script src=\"qrc:///qtwebchannel/qwebchannel.js\"></script>"
        "<script src=\"qrc:///webvendor/highlight.min.js\"></script>"
        "<script src=\"qrc:///webvendor/katex/katex.min.js\"></script>"
        "<script src=\"qrc:///webvendor/katex/auto-render.min.js\"></script>"
        "<script>%3</script></body></html>")
        .arg(buildThemeCss(m_muted), bodyHtml, enhancementScript());
}

QString WebEngineMarkdownItem::enhancementScript() const
{
    return QStringLiteral(R"JS(
function nebulaCopyWithFallback(text, button) {
    const done = () => {
        button.textContent = "已复制";
        setTimeout(() => { button.textContent = "复制"; }, 1200);
    };
    if (window.nebulaBridge) {
        window.nebulaBridge.copyCode(text);
        done();
    } else if (navigator.clipboard) {
        navigator.clipboard.writeText(text).then(done).catch(() => {});
    }
}

function enhanceNebulaContent() {
    const content = document.getElementById("content");
    if (!content) return;

    if (window.hljs) {
        content.querySelectorAll("pre code").forEach((code) => {
            // 同一次流式输出可能被节流合并多次执行。dataset 标记只活在当前
            // DOM 节点上；下一次 innerHTML 替换后节点重建，标记自然消失。
            if (code.dataset.nebulaHighlighted !== "1") {
                window.hljs.highlightElement(code);
                code.dataset.nebulaHighlighted = "1";
            }
        });
    }

    content.querySelectorAll("pre").forEach((pre) => {
        if (pre.parentElement && pre.parentElement.classList.contains("code-shell"))
            return;
        const code = pre.querySelector("code");
        if (!code) return;

        const shell = document.createElement("div");
        shell.className = "code-shell";
        const toolbar = document.createElement("div");
        toolbar.className = "code-toolbar";
        const language = document.createElement("span");
        const match = (code.className || "").match(/language-([\w+-]+)/);
        language.textContent = match ? match[1] : "code";
        const copy = document.createElement("button");
        copy.type = "button";
        copy.textContent = "复制";
        copy.addEventListener("click", () => {
            nebulaCopyWithFallback(code.innerText, copy);
        });
        toolbar.appendChild(language);
        toolbar.appendChild(copy);
        pre.parentNode.insertBefore(shell, pre);
        shell.appendChild(toolbar);
        shell.appendChild(pre);
    });

    if (window.katex) {
        // md4c 会把 $...$ / $$...$$ 输出成 x-equation 语义节点，而不是把
        // 原始美元符号留给前端扫描。直接对这些节点调用 KaTeX，既避免丢失
        // 公式，也不需要猜测一段正文里哪些美元符号是正文货币。
        content.querySelectorAll("x-equation").forEach((equation) => {
            const display = equation.getAttribute("type") === "display";
            const target = document.createElement(display ? "div" : "span");
            target.className = display ? "math-display" : "math-inline";
            try {
                window.katex.render(equation.textContent, target, {
                    displayMode: display,
                    throwOnError: false
                });
                equation.replaceWith(target);
            } catch (error) {
                // 无法解析时保留可读源码，不能让一条坏公式吞掉整段回答。
                equation.classList.add("math-error");
            }
        });
    }

    // md4c 的 LaTeX 扩展只识别美元符号；再补上常见的 \(...\) / \[...\]
    // 写法。已被 KaTeX 替换的节点不再含分隔符，因此不会重复渲染。
    if (window.renderMathInElement) {
        window.renderMathInElement(content, {
            delimiters: [
                {left: "\\[", right: "\\]", display: true},
                {left: "\\(", right: "\\)", display: false}
            ],
            // 代码、链接地址等内容不参与公式识别，避免把普通代码当 LaTeX。
            ignoredTags: ["script", "noscript", "style", "textarea",
                          "pre", "code", "option"],
            throwOnError: false
        });
    }
    if (window.nebulaBridge)
        window.nebulaBridge.notifyContentChanged();
}

if (typeof QWebChannel !== "undefined" && window.qt &&
    window.qt.webChannelTransport) {
    new QWebChannel(window.qt.webChannelTransport, (channel) => {
        window.nebulaBridge = channel.objects.nebula;
    });
}
enhanceNebulaContent();
)JS");
}

QString WebEngineMarkdownItem::buildThemeCss(bool muted) const
{
    const QString text = themeColor(
        muted ? QStringLiteral("appTextMuted") : QStringLiteral("appText"),
        QColor(QStringLiteral("#E8EDF5")));
    const QString title = themeColor(
        QStringLiteral("appText"), QColor(QStringLiteral("#F7F9FC")));
    const QString accent = themeColor(
        QStringLiteral("appAccent"), QColor(QStringLiteral("#8AB4FF")));
    const QString codeBackground = themeColor(
        QStringLiteral("appCodeSurface"), QColor(QStringLiteral("#0B0F14")));
    const QString codeText = themeColor(
        QStringLiteral("appCodeText"), QColor(QStringLiteral("#D8E1EF")));
    const QString mutedText = themeColor(
        QStringLiteral("appTextMuted"), QColor(QStringLiteral("#AEB8C8")));
    const QString border = themeColor(
        QStringLiteral("appBorderStrong"), QColor(QStringLiteral("#3C4655")));
    const QString success = themeColor(
        QStringLiteral("appSuccess"), QColor(QStringLiteral("#76D7B3")));
    const QString error = themeColor(
        QStringLiteral("appError"), QColor(QStringLiteral("#FFAAA8")));
    const QString family = themeText(
        QStringLiteral("typography.familySans"),
        QStringLiteral("Microsoft YaHei UI"));
    const QString monospace = themeText(
        QStringLiteral("typography.familyMono"),
        QStringLiteral("Consolas"));
    const QString bodySize = themeText(
        QStringLiteral("typography.sizeBody"), QStringLiteral("10pt"));
    const QString smallSize = themeText(
        QStringLiteral("typography.sizeSmall"), QStringLiteral("8.5pt"));
    const QString codeSize = themeText(
        QStringLiteral("typography.sizeCode"), QStringLiteral("10pt"));
    const QString titleSize = themeText(
        QStringLiteral("typography.sizeTitle"), QStringLiteral("14pt"));
    const QString smallRadius = themeText(
        QStringLiteral("dimension.radiusSmall"), QStringLiteral("8px"));
    const QString surface = m_surfaceColor.isValid()
        ? m_surfaceColor.name(QColor::HexRgb)
        : themeColor(
              QStringLiteral("appSurface"), QColor(QStringLiteral("#181D24")));

    QString css = QStringLiteral(
        "*, *::before, *::after { box-sizing: border-box; }"
        "html, body { margin: 0; padding: 0; width: 100%; max-width: 100%;"
        " overflow: hidden;"
        " background-color: @SURFACE@; color: @TEXT@; font-family: '@FAMILY@';"
        " font-size: @BODY_SIZE@; line-height: 1.55;"
        " overflow-wrap: anywhere; }"
        "#content { padding: 0; width: 100%; max-width: 100%; min-width: 0; }"
        "p { margin: 3px 0 9px 0; }"
        "h1, h2, h3 { color: @TITLE@; margin: 16px 0 8px; line-height: 1.3; }"
        "h1 { border-bottom: 1px solid @BORDER@; padding-bottom: 7px; }"
        "h1 { font-size: 20pt; } h2 { font-size: @TITLE_SIZE@; }"
        " h3 { font-size: 12pt; }"
        ".code-shell { width: 100%; max-width: 100%; min-width: 0;"
        " margin: 11px 0; border: 1px solid @BORDER@;"
        " border-radius: @SMALL_RADIUS@; overflow: hidden;"
        " background-color: @CODE_BG@; }"
        ".code-toolbar { display: flex; align-items: center; justify-content: space-between;"
        " padding: 6px 10px; color: @MUTED@; background-color: rgba(127,127,127,.08);"
        " border-bottom: 1px solid @BORDER@; font-size: @SMALL_SIZE@; }"
        ".code-toolbar button { color: @MUTED@; background: transparent; border: 0;"
        " padding: 2px 5px; border-radius: 4px; cursor: pointer; font: inherit; }"
        ".code-toolbar button:hover { color: @TEXT@;"
        " background-color: rgba(127,127,127,.12); }"
        "pre { width: 100%; max-width: 100%; min-width: 0;"
        " background-color: transparent; color: @CODE_TEXT@;"
        " padding: 12px; margin: 0; overflow-x: auto; overflow-y: hidden;"
        " white-space: pre-wrap; overflow-wrap: anywhere;"
        " font-family: '@MONO@'; font-size: @CODESIZE@; line-height: 1.55; }"
        "code { background-color: @CODE_BG@; color: @CODE_TEXT@;"
        " font-family: '@MONO@';"
        " font-size: @CODESIZE@; max-width: 100%; overflow-wrap: anywhere; }"
        "pre code, pre code.hljs { background: transparent !important; padding: 0; }"
        ".hljs-comment, .hljs-quote { color: @MUTED@; font-style: italic; }"
        ".hljs-keyword, .hljs-selector-tag, .hljs-built_in { color: @ACCENT@; }"
        ".hljs-string, .hljs-attr, .hljs-template-variable { color: @SUCCESS@; }"
        ".hljs-number, .hljs-literal, .hljs-symbol { color: @ERROR@; }"
        ".hljs-title, .hljs-function, .hljs-section { color: @TITLE@;"
        " font-weight: 600; }"
        ".hljs-type, .hljs-class .hljs-title { color: @ACCENT@; }"
        "a { color: @ACCENT@; text-decoration: none; }"
        "blockquote { color: @MUTED@; border-left: 3px solid @BORDER@;"
        " margin: 12px 0; padding: 7px 12px; background-color: rgba(127,127,127,.06); }"
        "table { border-collapse: collapse; margin: 12px 0; min-width: 45%;"
        " max-width: 100%; }"
        "th, td { border: 1px solid @BORDER@; padding: 7px 10px; text-align: left;"
        " overflow-wrap: anywhere; }"
        "th { color: @TITLE@; background-color: rgba(127,127,127,.1);"
        " font-weight: 600; }"
        "tbody tr:nth-child(even) { background-color: rgba(127,127,127,.045); }"
        "li::marker { color: @ACCENT@; }"
        ".katex-display { margin: 12px 0; overflow-x: auto; overflow-y: hidden; }"
        "::-webkit-scrollbar { width: 0; height: 0; }");
    // 不使用 %1..%14 批量替换：Qt 5 对两位数占位符的行为容易随参数组合
    // 变化，命名标记更直观，也能保证链接和 highlight.js 的所有主题色生效。
    css.replace(QStringLiteral("@TEXT@"), text);
    css.replace(QStringLiteral("@FAMILY@"), family);
    css.replace(QStringLiteral("@BODY_SIZE@"), bodySize);
    css.replace(QStringLiteral("@TITLE@"), title);
    css.replace(QStringLiteral("@TITLE_SIZE@"), titleSize);
    css.replace(QStringLiteral("@CODE_BG@"), codeBackground);
    css.replace(QStringLiteral("@CODE_TEXT@"), codeText);
    css.replace(QStringLiteral("@MONO@"), monospace);
    css.replace(QStringLiteral("@SMALL_SIZE@"), smallSize);
    css.replace(QStringLiteral("@ACCENT@"), accent);
    css.replace(QStringLiteral("@MUTED@"), mutedText);
    css.replace(QStringLiteral("@BORDER@"), border);
    css.replace(QStringLiteral("@SUCCESS@"), success);
    css.replace(QStringLiteral("@ERROR@"), error);
    css.replace(QStringLiteral("@SURFACE@"), surface);
    css.replace(QStringLiteral("@CODESIZE@"), codeSize);
    css.replace(QStringLiteral("@SMALL_RADIUS@"), smallRadius);
    return css;
}

QString WebEngineMarkdownItem::themeColor(
    const QString& path, const QColor& fallback) const
{
    // Qt 的 HexArgb 是 #AARRGGBB，而 CSS 的八位十六进制是 #RRGGBBAA。
    // 语义界面色都是不透明色，这里统一输出标准 #RRGGBB。
    QColor color = fallback;
    if (path.contains(QStringLiteral("appCodeSurface"))) {
        color = m_theme.codeBackground;
    } else if (path.contains(QStringLiteral("appCodeText"))) {
        color = m_theme.codeText;
    } else if (path.contains(QStringLiteral("appAccent"))) {
        color = m_theme.accent;
    } else if (path.contains(QStringLiteral("appTextMuted"))) {
        color = m_theme.muted;
    } else if (path.contains(QStringLiteral("appBorder"))) {
        color = m_theme.border;
    } else if (path.contains(QStringLiteral("appSuccess"))) {
        color = m_theme.success;
    } else if (path.contains(QStringLiteral("appError"))) {
        color = m_theme.error;
    } else if (path.contains(QStringLiteral("appText"))) {
        color = m_theme.text;
    }
    return color.isValid() ? color.name(QColor::HexRgb)
                           : fallback.name(QColor::HexRgb);
}

QString WebEngineMarkdownItem::themeText(
    const QString& path, const QString& fallback) const
{
    if (path.contains(QStringLiteral("familySans"))) {
        return m_theme.familySans;
    }
    if (path.contains(QStringLiteral("familyMono"))) {
        return m_theme.familyMono;
    }
    if (path.contains(QStringLiteral("sizeBody"))) {
        return m_theme.bodySize;
    }
    if (path.contains(QStringLiteral("sizeSmall"))) {
        return m_theme.smallSize;
    }
    if (path.contains(QStringLiteral("sizeCode"))) {
        return m_theme.codeSize;
    }
    if (path.contains(QStringLiteral("sizeTitle"))) {
        return m_theme.titleSize;
    }
    if (path.contains(QStringLiteral("radiusSmall"))) {
        return m_theme.smallRadius;
    }
    return fallback;
}




