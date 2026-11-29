#include "PreviewDocumentBuilder.h"

#include <nebula/theme/widget/DesignThemeManager.h>

#include <QColor>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QImage>
#include <QRegularExpression>
#include <QSize>
#include <QUrl>

namespace {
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
}
QString PreviewDocumentBuilder::injectHeadingAnchors(
    const QString& html, int* nextHeadingIndex)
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


QString PreviewDocumentBuilder::webDocument(
    const QString& html)
{
    QString document = qtDocument(html);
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

QString PreviewDocumentBuilder::fastWebDocument(
    const QString& html)
{
    QString document = qtDocument(html);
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

QString PreviewDocumentBuilder::qmlFragment(
    const QString& html, int qmlViewportWidth)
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

    const int availableWidth = qMax(180, qmlViewportWidth - 64);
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

QString PreviewDocumentBuilder::qtDocument(const QString& html)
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

