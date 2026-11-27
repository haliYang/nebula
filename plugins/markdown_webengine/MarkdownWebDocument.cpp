#include "MarkdownWebDocument.h"

namespace MarkdownWebDocument {

QString enhancementScript()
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
            if (code.dataset.nebulaHighlighted !== "1") {
                window.hljs.highlightElement(code);
                code.dataset.nebulaHighlighted = "1";
            }
        });
    }

    content.querySelectorAll("pre").forEach((pre) => {
        if (pre.parentElement
            && pre.parentElement.classList.contains("code-shell"))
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
                equation.classList.add("math-error");
            }
        });
    }

    if (window.renderMathInElement) {
        window.renderMathInElement(content, {
            delimiters: [
                {left: "\\[", right: "\\]", display: true},
                {left: "\\(", right: "\\)", display: false}
            ],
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

QString build(const QString& bodyHtml, const MarkdownWebStyle& style,
              bool scrollable)
{
    const QString css = QStringLiteral(
        "*,*::before,*::after{box-sizing:border-box}"
        "html,body{margin:0;padding:0;width:100%;max-width:100%;"
        "overflow-x:hidden;overflow-y:@OVERFLOW_Y@;background-color:@BACKGROUND@;color:@TEXT@;"
        "font-family:'@FAMILY@';font-size:@BODY_SIZE@;line-height:1.58;"
        "overflow-wrap:anywhere}"
        "#content{width:100%;max-width:100%;min-width:0}"
        "#conversation{width:100%;max-width:1000px;margin:0 auto;"
        "padding:18px 20px 28px;display:flex;flex-direction:column;gap:16px}"
        ".message{width:96%;align-self:flex-start;background:@SURFACE@;"
        "border:1px solid @BORDER@;border-radius:@CARD_RADIUS@;padding:14px 16px}"
        ".message.user{width:78%;align-self:flex-end;background:@USER_SURFACE@;"
        "border-color:@USER_BORDER@}"
        ".message.error{background:@ERROR_SURFACE@;border-color:@ERROR@}"
        ".message-header{display:flex;align-items:center;justify-content:space-between;"
        "margin-bottom:9px;color:@MUTED@;font-size:@SMALL_SIZE@}"
        ".message-header strong{color:@ACCENT@}"
        ".message.assistant .message-header strong{color:@SUCCESS@}"
        ".reasoning{border:1px solid @BORDER@;border-radius:@SMALL_RADIUS@;"
        "background:@CODE_BG@;padding:9px 12px;margin-bottom:11px;color:@MUTED@}"
        ".reasoning summary{cursor:pointer;font-weight:600;color:@MUTED@}"
        ".reasoning-body{margin-top:8px}"
        "p{margin:4px 0 10px}"
        "h1,h2,h3,h4{color:@TITLE@;margin:18px 0 9px;line-height:1.3}"
        "h1{font-size:22pt;border-bottom:1px solid @BORDER@;padding-bottom:8px}"
        "h2{font-size:@TITLE_SIZE@}h3,h4{font-size:13pt}"
        "strong{color:@TITLE@;font-weight:700}"
        "em{color:@ACCENT@}"
        "a{color:@ACCENT@;text-decoration:none}"
        ".code-shell{width:100%;max-width:100%;margin:12px 0;"
        "border:1px solid @BORDER@;border-radius:@SMALL_RADIUS@;"
        "overflow:hidden;background:@CODE_BG@}"
        ".code-toolbar{display:flex;align-items:center;"
        "justify-content:space-between;padding:7px 11px;color:@MUTED@;"
        "background:rgba(127,127,127,.09);border-bottom:1px solid @BORDER@;"
        "font-size:@SMALL_SIZE@;font-family:'@FAMILY@'}"
        ".code-toolbar button{color:@MUTED@;background:transparent;"
        "border:0;padding:2px 6px;border-radius:4px;cursor:pointer;"
        "font:inherit}.code-toolbar button:hover{color:@TEXT@;"
        "background:rgba(127,127,127,.14)}"
        "pre{width:100%;max-width:100%;margin:0;padding:13px;"
        "overflow-x:auto;overflow-y:hidden;white-space:pre-wrap;"
        "overflow-wrap:anywhere;background:transparent;color:@CODE_TEXT@;"
        "font-family:'@MONO@';font-size:@CODE_SIZE@;line-height:1.58}"
        "code{max-width:100%;background:@CODE_BG@;color:@CODE_TEXT@;"
        "font-family:'@MONO@';font-size:@CODE_SIZE@;overflow-wrap:anywhere}"
        "pre code,pre code.hljs{background:transparent!important;padding:0}"
        ".hljs-comment,.hljs-quote{color:@MUTED@;font-style:italic}"
        ".hljs-keyword,.hljs-selector-tag,.hljs-built_in{color:@ACCENT@}"
        ".hljs-string,.hljs-attr,.hljs-template-variable{color:@SUCCESS@}"
        ".hljs-number,.hljs-literal,.hljs-symbol{color:@ERROR@}"
        ".hljs-title,.hljs-function,.hljs-section{color:@TITLE@;font-weight:600}"
        ".hljs-type,.hljs-class .hljs-title{color:@ACCENT@}"
        "blockquote{color:@MUTED@;border-left:3px solid @BORDER@;"
        "margin:13px 0;padding:8px 13px;background:rgba(127,127,127,.07)}"
        "table{border-collapse:collapse;margin:14px 0;min-width:50%;"
        "max-width:100%;font-size:.96em}"
        "th,td{border:1px solid @BORDER@;padding:8px 11px;text-align:left;"
        "overflow-wrap:anywhere}th{color:@TITLE@;background:rgba(127,127,127,.12);"
        "font-weight:700}tbody tr:nth-child(even){background:rgba(127,127,127,.045)}"
        "li{margin:5px 0}li::marker{color:@ACCENT@}"
        "hr{border:0;border-top:1px solid @BORDER@;margin:16px 0}"
        ".katex-display{margin:14px 0;overflow-x:auto;overflow-y:hidden}"
        "::-webkit-scrollbar{width:0;height:0}");
    QString resolvedCss = css;
    resolvedCss.replace(QStringLiteral("@BACKGROUND@"), style.background);
    resolvedCss.replace(QStringLiteral("@TEXT@"), style.text);
    resolvedCss.replace(QStringLiteral("@TITLE@"), style.title);
    resolvedCss.replace(QStringLiteral("@ACCENT@"), style.accent);
    resolvedCss.replace(QStringLiteral("@CODE_BG@"), style.codeBackground);
    resolvedCss.replace(QStringLiteral("@CODE_TEXT@"), style.codeText);
    resolvedCss.replace(QStringLiteral("@MUTED@"), style.mutedText);
    resolvedCss.replace(QStringLiteral("@BORDER@"), style.border);
    resolvedCss.replace(QStringLiteral("@SUCCESS@"), style.success);
    resolvedCss.replace(QStringLiteral("@ERROR@"), style.error);
    resolvedCss.replace(QStringLiteral("@FAMILY@"), style.family);
    resolvedCss.replace(QStringLiteral("@MONO@"), style.monospace);
    resolvedCss.replace(QStringLiteral("@BODY_SIZE@"), style.bodySize);
    resolvedCss.replace(QStringLiteral("@SMALL_SIZE@"), style.smallSize);
    resolvedCss.replace(QStringLiteral("@CODE_SIZE@"), style.codeSize);
    resolvedCss.replace(QStringLiteral("@TITLE_SIZE@"), style.titleSize);
    resolvedCss.replace(QStringLiteral("@SMALL_RADIUS@"), style.smallRadius);
    resolvedCss.replace(QStringLiteral("@OVERFLOW_Y@"),
                        scrollable ? QStringLiteral("auto")
                                   : QStringLiteral("hidden"));
    resolvedCss.replace(QStringLiteral("@SURFACE@"), style.surface);
    resolvedCss.replace(QStringLiteral("@USER_SURFACE@"), style.userSurface);
    resolvedCss.replace(QStringLiteral("@USER_BORDER@"), style.userBorder);
    resolvedCss.replace(QStringLiteral("@ERROR_SURFACE@"), style.errorSurface);
    resolvedCss.replace(QStringLiteral("@CARD_RADIUS@"),
                        style.cardRadius);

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
        .arg(resolvedCss, bodyHtml, enhancementScript()
            + (scrollable ? QStringLiteral(R"JS(
document.addEventListener("wheel", () => {
    window.nebulaFollowOutput = false;
    clearTimeout(window.nebulaFollowTimer);
    window.nebulaFollowTimer = setTimeout(() => {
        window.nebulaFollowOutput = true;
    }, 1400);
}, {passive: true});
window.nebulaFollowOutput = true;
)JS") : QString()));
}

} // namespace MarkdownWebDocument

