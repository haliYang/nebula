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
<script src="qrc:///webvendor/echarts/echarts.min.js"></script>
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
            return [];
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
            line.dataset.nebulaLineIndex = String(index + 1);
            if (highlightedLines[index + 1]) {
                line.classList.add("is-highlighted");
            }
            var fragment = range.cloneContents();
            if (!fragment.childNodes.length) {
                fragment.appendChild(document.createTextNode("\u200b"));
            }
            var foldSlot = document.createElement("span");
            foldSlot.className = "code-line-fold-slot";
            foldSlot.setAttribute("aria-hidden", "true");
            line.appendChild(foldSlot);
            var lineTextElement = document.createElement("span");
            lineTextElement.className = "code-line-text";
            lineTextElement.appendChild(fragment);
            line.appendChild(lineTextElement);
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
        return lines;
    }

    function deduplicateFoldRanges(ranges) {
        var byStart = {};
        ranges.forEach(function (range) {
            if (!range || range.end <= range.start) {
                return;
            }
            var current = byStart[range.start];
            if (!current || range.end > current.end) {
                byStart[range.start] = range;
            }
        });
        return Object.keys(byStart).map(function (key) {
            return byStart[key];
        });
    }

    function jsonFoldRanges(lines) {
        var ranges = [];
        var stack = [];
        var inString = false;
        var escaped = false;
        lines.forEach(function (lineText, index) {
            for (var column = 0; column < lineText.length; ++column) {
                var character = lineText.charAt(column);
                if (inString) {
                    if (escaped) {
                        escaped = false;
                    } else if (character === "\\") {
                        escaped = true;
                    } else if (character === "\"") {
                        inString = false;
                    }
                    continue;
                }
                if (character === "\"") {
                    inString = true;
                } else if (character === "{" || character === "[") {
                    stack.push({character: character, line: index + 1});
                } else if (character === "}" || character === "]") {
                    var expected = character === "}" ? "{" : "[";
                    if (!stack.length
                        || stack[stack.length - 1].character !== expected) {
                        continue;
                    }
                    var opening = stack.pop();
                    ranges.push({
                        start: opening.line,
                        end: index + 1,
                        keepEnd: true
                    });
                }
            }
        });
        return deduplicateFoldRanges(ranges);
    }

    function xmlFoldRanges(lines) {
        var ranges = [];
        var stack = [];
        var inComment = false;
        var inCdata = false;
        lines.forEach(function (text, index) {
            var lineText = text;
            if (inComment) {
                var commentEnd = lineText.indexOf("-->");
                if (commentEnd < 0) {
                    return;
                }
                inComment = false;
                lineText = lineText.slice(commentEnd + 3);
            }
            if (inCdata) {
                var cdataEnd = lineText.indexOf("]]>");
                if (cdataEnd < 0) {
                    return;
                }
                inCdata = false;
                lineText = lineText.slice(cdataEnd + 3);
            }
            var commentStart = lineText.indexOf("<!--");
            if (commentStart >= 0
                && lineText.indexOf("-->", commentStart + 4) < 0) {
                inComment = true;
                lineText = lineText.slice(0, commentStart);
            }
            var cdataStart = lineText.indexOf("<![CDATA[");
            if (cdataStart >= 0
                && lineText.indexOf("]]>", cdataStart + 9) < 0) {
                inCdata = true;
                lineText = lineText.slice(0, cdataStart);
            }
            lineText = lineText.replace(/<!--[\s\S]*?-->/g, "");
            lineText = lineText.replace(/<!\[CDATA\[[\s\S]*?\]\]>/g, "");
            var tagPattern = /<(\/?)([A-Za-z_][A-Za-z0-9_.:-]*)([^>]*?)(\/?)>/g;
            var match = tagPattern.exec(lineText);
            while (match) {
                var closing = match[1] === "/";
                var name = match[2];
                var selfClosing = match[4] === "/";
                if (closing) {
                    for (var stackIndex = stack.length - 1;
                         stackIndex >= 0; --stackIndex) {
                        if (stack[stackIndex].name === name) {
                            var opening = stack[stackIndex];
                            stack.length = stackIndex;
                            ranges.push({
                                start: opening.line,
                                end: index + 1,
                                keepEnd: true
                            });
                            break;
                        }
                    }
                } else if (!selfClosing) {
                    stack.push({name: name, line: index + 1});
                }
                match = tagPattern.exec(lineText);
            }
        });
        return deduplicateFoldRanges(ranges);
    }

    function indentationWidth(text) {
        var width = 0;
        for (var index = 0; index < text.length; ++index) {
            if (text.charAt(index) === " ") {
                ++width;
            } else if (text.charAt(index) === "\t") {
                width += 4;
            } else {
                break;
            }
        }
        return width;
    }

    function indentationFoldRanges(lines) {
        var ranges = [];
        lines.forEach(function (lineText, index) {
            if (!lineText.trim()) {
                return;
            }
            var baseIndent = indentationWidth(lineText);
            var end = index;
            while (end + 1 < lines.length) {
                var next = lines[end + 1];
                if (!next.trim()) {
                    ++end;
                    continue;
                }
                if (indentationWidth(next) <= baseIndent) {
                    break;
                }
                ++end;
            }
            if (end > index) {
                ranges.push({
                    start: index + 1,
                    end: end + 1,
                    keepEnd: false
                });
            }
        });
        return deduplicateFoldRanges(ranges);
    }

    function updateCodeLineFolds(code) {
        var collapsedButtons = Array.from(
            code.querySelectorAll(
                ".code-line-fold[aria-expanded=\"false\"]"));
        code.querySelectorAll(".code-line").forEach(function (line, index) {
            var lineNumber = index + 1;
            var hidden = collapsedButtons.some(function (button) {
                var start = Number(button.dataset.foldStart);
                var end = Number(button.dataset.foldEnd);
                var keepEnd = button.dataset.keepEnd === "true";
                return lineNumber > start
                    && (keepEnd ? lineNumber < end : lineNumber <= end);
            });
            line.classList.toggle("is-fold-hidden", hidden);
        });
    }

    function enhanceLineFolds(code, language, lines) {
        if (!lines.length || code.dataset.nebulaLineFolds === "1") {
            return;
        }
        var ranges;
        if (language === "json") {
            ranges = jsonFoldRanges(lines);
        } else if (language === "xml"
                   || language === "html"
                   || language === "svg") {
            ranges = xmlFoldRanges(lines);
        } else {
            ranges = indentationFoldRanges(lines);
        }
        var lineElements = code.querySelectorAll(".code-line");
        ranges.forEach(function (range) {
            var line = lineElements[range.start - 1];
            var slot = line
                ? line.querySelector(".code-line-fold-slot") : null;
            var lineText = line
                ? line.querySelector(".code-line-text") : null;
            if (!line || !slot || !lineText) {
                return;
            }
            var hiddenCount = range.keepEnd
                ? range.end - range.start - 1
                : range.end - range.start;
            if (hiddenCount <= 0) {
                return;
            }
            var button = document.createElement("button");
            button.type = "button";
            button.className = "code-line-fold";
            button.textContent = "⌄";
            button.dataset.foldStart = String(range.start);
            button.dataset.foldEnd = String(range.end);
            button.dataset.keepEnd = range.keepEnd ? "true" : "false";
            button.setAttribute("aria-expanded", "true");
            button.setAttribute(
                "aria-label", "折叠第 " + range.start + " 行代码段");
            button.title = "折叠代码段";
            var summary = document.createElement("span");
            summary.className = "code-fold-summary";
            summary.textContent = " … " + hiddenCount + " 行";
            button.addEventListener("click", function () {
                var collapsed =
                    button.getAttribute("aria-expanded") === "true";
                button.setAttribute(
                    "aria-expanded", collapsed ? "false" : "true");
                button.textContent = collapsed ? "›" : "⌄";
                button.setAttribute(
                    "aria-label", collapsed
                        ? "展开第 " + range.start + " 行代码段"
                        : "折叠第 " + range.start + " 行代码段");
                button.title = collapsed ? "展开代码段" : "折叠代码段";
                line.classList.toggle(
                    "is-fold-start-collapsed", collapsed);
                updateCodeLineFolds(code);
            });
            slot.appendChild(button);
            lineText.appendChild(summary);
        });
        code.dataset.nebulaLineFolds = "1";
        code.classList.add("code-with-folds");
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
        var plainLines = splitCodeIntoLines(code, highlightedLines);

        var shell = document.createElement("div");
        shell.className = "code-shell";
        var toolbar = document.createElement("div");
        toolbar.className = "code-toolbar";
        var language = document.createElement("span");
        language.className = "code-language";
        var match = (code.className || "").match(/language-([\w+#.-]+)/);
        var baseLanguage = match ? match[1] : "code";
        enhanceLineFolds(code, baseLanguage, plainLines);
        language.textContent = baseLanguage;
        var lineCount = code.querySelectorAll(".code-line").length;
        var actions = document.createElement("div");
        actions.className = "code-toolbar-actions";
        var fold = document.createElement("button");
        fold.type = "button";
        fold.className = "code-fold";
        fold.textContent = "⌄ 折叠";
        fold.setAttribute("aria-expanded", "true");
        fold.setAttribute("aria-label", "折叠代码块");
        fold.addEventListener("click", function () {
            var collapsed = !shell.classList.contains("is-collapsed");
            shell.classList.toggle("is-collapsed", collapsed);
            fold.textContent = collapsed ? "› 展开" : "⌄ 折叠";
            fold.setAttribute(
                "aria-expanded", collapsed ? "false" : "true");
            fold.setAttribute(
                "aria-label", collapsed ? "展开代码块" : "折叠代码块");
            language.textContent = collapsed
                ? baseLanguage + " · 已折叠 · " + lineCount + " 行"
                : baseLanguage;
        });
        var copy = document.createElement("button");
        copy.type = "button";
        copy.className = "code-copy";
        copy.textContent = "复制";
        copy.setAttribute("aria-label", "复制代码");
        copy.addEventListener("click", function () {
            copyWithFallback(code._nebulaSource || code.innerText, copy);
        });
        actions.appendChild(fold);
        actions.appendChild(copy);
        toolbar.appendChild(language);
        toolbar.appendChild(actions);
        pre.parentNode.insertBefore(shell, pre);
        shell.appendChild(toolbar);
        var body = document.createElement("div");
        body.className = "code-body";
        body.appendChild(pre);
        shell.appendChild(body);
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
            if (href.indexOf("nebula-wikilink:") === 0) {
                if (window.nebulaPreview
                    && typeof window.nebulaPreview.openWikiLink
                        === "function") {
                    event.preventDefault();
                    event.stopPropagation();
                    var wikiTarget =
                        href.slice("nebula-wikilink:".length);
                    try {
                        wikiTarget = decodeURIComponent(wikiTarget);
                    } catch (error) {
                        return;
                    }
                    window.nebulaPreview.openWikiLink(wikiTarget);
                }
                return;
            }
            if (href.charAt(0) !== "#") {
                var scheme = href.match(
                    /^([a-z][a-z0-9+.-]*):/i);
                if (!scheme
                    || scheme[1].toLowerCase() === "file") {
                    if (window.nebulaPreview
                        && typeof window.nebulaPreview.openDocumentLink
                            === "function") {
                        event.preventDefault();
                        event.stopPropagation();
                        window.nebulaPreview.openDocumentLink(href);
                    }
                }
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
        }

        function createImageZoomController() {
            var state = {
                scale: 1,
                x: 0,
                y: 0,
                minimumScale: 0.25,
                maximumScale: 8,
                pointers: {},
                gesture: null,
                trigger: null
            };

            function clamp(value, minimum, maximum) {
                return Math.max(minimum, Math.min(maximum, value));
            }

            var toolbar = overlay.querySelector(
                ".markdown-image-toolbar");
            if (!toolbar) {
                toolbar = document.createElement("div");
                toolbar.className = "markdown-image-toolbar";
                toolbar.setAttribute("role", "toolbar");
                toolbar.setAttribute("aria-label", "图片缩放");
                toolbar.innerHTML =
                    "<button type=\"button\" class=\"markdown-image-tool\""
                    + " data-image-action=\"zoom-out\""
                    + " aria-label=\"缩小图片\" title=\"缩小\">−</button>"
                    + "<span class=\"markdown-image-zoom-level\""
                    + " aria-live=\"polite\">100%</span>"
                    + "<button type=\"button\" class=\"markdown-image-tool\""
                    + " data-image-action=\"fit\""
                    + " aria-label=\"适应窗口\" title=\"适应窗口\">适应</button>"
                    + "<button type=\"button\" class=\"markdown-image-tool\""
                    + " data-image-action=\"zoom-in\""
                    + " aria-label=\"放大图片\" title=\"放大\">+</button>";
                overlay.appendChild(toolbar);
            }

            var zoomOutButton = toolbar.querySelector(
                "[data-image-action='zoom-out']");
            var zoomInButton = toolbar.querySelector(
                "[data-image-action='zoom-in']");
            var fitButton = toolbar.querySelector(
                "[data-image-action='fit']");
            var zoomLevel = toolbar.querySelector(
                ".markdown-image-zoom-level");
            largeImage.draggable = false;
            close.type = "button";
            close.title = "关闭";
            overlay.setAttribute("role", "dialog");
            overlay.setAttribute("aria-modal", "true");
            overlay.setAttribute("aria-label", "图片预览");

            function isOpen() {
                return overlay.classList.contains("is-open");
            }

            function pointerCount() {
                return Object.keys(state.pointers).length;
            }

            function pointerValues() {
                return Object.keys(state.pointers).map(function (id) {
                    return state.pointers[id];
                });
            }

            function pointerMidpoint(points) {
                return {
                    x: (points[0].x + points[1].x) / 2,
                    y: (points[0].y + points[1].y) / 2
                };
            }

            function pointerDistance(points) {
                return Math.hypot(
                    points[0].x - points[1].x,
                    points[0].y - points[1].y);
            }

            function beginPinch() {
                var points = pointerValues();
                if (points.length < 2) {
                    return;
                }
                state.gesture = {
                    distance: Math.max(1, pointerDistance(points)),
                    scale: state.scale,
                    midpoint: pointerMidpoint(points)
                };
                state.dragging = false;
                largeImage.classList.remove("is-dragging");
            }

            function clearPointers() {
                state.pointers = {};
                state.gesture = null;
                state.dragging = false;
                largeImage.classList.remove("is-dragging");
            }

            function applyTransform() {
                var baseWidth = largeImage.offsetWidth || 0;
                var baseHeight = largeImage.offsetHeight || 0;
                var maximumX = Math.max(
                    0, (baseWidth * state.scale - overlay.clientWidth) / 2);
                var maximumY = Math.max(
                    0, (baseHeight * state.scale - overlay.clientHeight) / 2);
                state.x = clamp(state.x, -maximumX, maximumX);
                state.y = clamp(state.y, -maximumY, maximumY);
                largeImage.style.transform =
                    "translate3d(" + state.x.toFixed(2) + "px, "
                    + state.y.toFixed(2) + "px, 0) scale("
                    + state.scale + ")";
                zoomLevel.textContent =
                    Math.round(state.scale * 100) + "%";
                zoomOutButton.disabled =
                    state.scale <= state.minimumScale + 0.0001;
                zoomInButton.disabled =
                    state.scale >= state.maximumScale - 0.0001;
                largeImage.dataset.zoomScale = String(state.scale);
            }

            function resetZoom() {
                state.scale = 1;
                state.x = 0;
                state.y = 0;
                clearPointers();
                applyTransform();
            }

            function setScale(scale, focalX, focalY) {
                var nextScale = clamp(
                    scale, state.minimumScale, state.maximumScale);
                if (Math.abs(nextScale - state.scale) < 0.0001) {
                    return;
                }
                var bounds = overlay.getBoundingClientRect();
                var anchorX = typeof focalX === "number"
                    ? focalX : bounds.left + bounds.width / 2;
                var anchorY = typeof focalY === "number"
                    ? focalY : bounds.top + bounds.height / 2;
                var centerX = bounds.left + bounds.width / 2 + state.x;
                var centerY = bounds.top + bounds.height / 2 + state.y;
                var ratio = nextScale / state.scale;
                state.x += (anchorX - centerX) * (1 - ratio);
                state.y += (anchorY - centerY) * (1 - ratio);
                state.scale = nextScale;
                applyTransform();
            }

            function zoomBy(factor, focalX, focalY) {
                setScale(state.scale * factor, focalX, focalY);
            }

            function closeOverlay() {
                if (!isOpen()) {
                    return;
                }
                overlay.classList.remove("is-open");
                overlay.setAttribute("aria-hidden", "true");
                document.body.style.overflow = "";
                clearPointers();
                if (state.trigger && typeof state.trigger.focus === "function") {
                    state.trigger.focus({preventScroll: true});
                }
            }

            function openOverlay(image) {
                state.trigger = image;
                largeImage.src = image.currentSrc || image.src;
                largeImage.alt = image.alt || "";
                resetZoom();
                overlay.classList.add("is-open");
                overlay.setAttribute("aria-hidden", "false");
                document.body.style.overflow = "hidden";
                close.focus({preventScroll: true});
            }

            close.addEventListener("click", closeOverlay);
            overlay.addEventListener("click", function (event) {
                if (event.target === overlay) {
                    closeOverlay();
                }
            });
            zoomOutButton.addEventListener("click", function () {
                zoomBy(1 / 1.25);
            });
            zoomInButton.addEventListener("click", function () {
                zoomBy(1.25);
            });
            fitButton.addEventListener("click", function () {
                resetZoom();
            });
            largeImage.addEventListener("load", function () {
                if (isOpen()) {
                    applyTransform();
                }
            });
            largeImage.addEventListener("dblclick", function (event) {
                event.preventDefault();
                event.stopPropagation();
                if (Math.abs(state.scale - 1) < 0.01) {
                    setScale(2);
                } else {
                    resetZoom();
                }
            });
            overlay.addEventListener("wheel", function (event) {
                event.preventDefault();
                event.stopPropagation();
                var delta = event.deltaY;
                if (event.deltaMode === 1) {
                    delta *= 16;
                } else if (event.deltaMode === 2) {
                    delta *= 100;
                }
                delta = clamp(delta, -600, 600);
                zoomBy(
                    Math.exp(-delta * 0.0015),
                    event.clientX,
                    event.clientY);
            }, {passive: false});

            largeImage.addEventListener("pointerdown", function (event) {
                if (event.pointerType === "mouse" && event.button !== 0) {
                    return;
                }
                event.preventDefault();
                state.pointers[event.pointerId] = {
                    x: event.clientX,
                    y: event.clientY
                };
                if (typeof largeImage.setPointerCapture === "function") {
                    largeImage.setPointerCapture(event.pointerId);
                }
                if (pointerCount() === 1) {
                    state.dragging = true;
                    largeImage.classList.add("is-dragging");
                } else {
                    beginPinch();
                }
            });
            largeImage.addEventListener("pointermove", function (event) {
                var previous = state.pointers[event.pointerId];
                if (!previous) {
                    return;
                }
                event.preventDefault();
                var next = {x: event.clientX, y: event.clientY};
                state.pointers[event.pointerId] = next;
                var count = pointerCount();
                if (count === 1 && state.dragging) {
                    state.x += next.x - previous.x;
                    state.y += next.y - previous.y;
                    applyTransform();
                    return;
                }
                if (count < 2 || !state.gesture) {
                    return;
                }
                var points = pointerValues();
                var midpoint = pointerMidpoint(points);
                state.x += midpoint.x - state.gesture.midpoint.x;
                state.y += midpoint.y - state.gesture.midpoint.y;
                state.gesture.midpoint = midpoint;
                var distance = Math.max(1, pointerDistance(points));
                var targetScale = state.gesture.scale
                    * distance / state.gesture.distance;
                setScale(targetScale, midpoint.x, midpoint.y);
                applyTransform();
            });

            function finishPointer(event) {
                if (!state.pointers[event.pointerId]) {
                    return;
                }
                delete state.pointers[event.pointerId];
                if (typeof largeImage.releasePointerCapture === "function"
                    && largeImage.hasPointerCapture
                    && largeImage.hasPointerCapture(event.pointerId)) {
                    largeImage.releasePointerCapture(event.pointerId);
                }
                if (pointerCount() === 1) {
                    state.gesture = null;
                    state.dragging = true;
                    largeImage.classList.add("is-dragging");
                } else {
                    clearPointers();
                }
            }

            largeImage.addEventListener("pointerup", finishPointer);
            largeImage.addEventListener("pointercancel", finishPointer);
            window.addEventListener("resize", function () {
                if (isOpen()) {
                    applyTransform();
                }
            });
            document.addEventListener("keydown", function (event) {
                if (!isOpen()) {
                    return;
                }
                if (event.key === "Escape") {
                    event.preventDefault();
                    closeOverlay();
                } else if (event.key === "+" || event.key === "=") {
                    event.preventDefault();
                    zoomBy(1.25);
                } else if (event.key === "-" || event.key === "_") {
                    event.preventDefault();
                    zoomBy(1 / 1.25);
                } else if (event.key === "0") {
                    event.preventDefault();
                    resetZoom();
                }
            });

            return {
                open: openOverlay
            };
        }

        var imageZoom = overlay.nebulaImageZoom;
        if (!imageZoom) {
            imageZoom = createImageZoomController();
            overlay.nebulaImageZoom = imageZoom;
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
                    imageZoom.open(image);
                });
            });
    }


    function mermaidLabel(value) {
        return String(value || "")
            .replace(/"/g, "'")
            .replace(/[\r\n]+/g, " ")
            .trim();
    }

    function mermaidIdentifier(value) {
        var identifier = String(value || "").trim()
            .replace(/^["']|["']$/g, "")
            .replace(/[^A-Za-z0-9_]/g, "_");
        if (!identifier || /^[0-9]/.test(identifier)) {
            identifier = "N_" + identifier;
        }
        return identifier;
    }

    function convertDotToMermaid(source) {
        var direction = /rankdir\s*=\s*"?LR"?/i.test(source)
            ? "LR" : "TD";
        var labels = {};
        var nodes = {};
        var nodePattern = /(?:^|[;\n{])\s*([A-Za-z_][\w.-]*|"[^"]+")\s*\[([^\]]*)\]/g;
        var match;
        while ((match = nodePattern.exec(source)) !== null) {
            var id = mermaidIdentifier(match[1]);
            var labelMatch = match[2].match(/label\s*=\s*"([^"]*)"/i);
            labels[id] = mermaidLabel(
                labelMatch ? labelMatch[1] : match[1]);
            nodes[id] = true;
        }
        var lines = [];
        var edgePattern = /([A-Za-z_][\w.-]*|"[^"]+")\s*(->|--)\s*([A-Za-z_][\w.-]*|"[^"]+")(?:\s*\[([^\]]*)\])?/g;
        while ((match = edgePattern.exec(source)) !== null) {
            var from = mermaidIdentifier(match[1]);
            var to = mermaidIdentifier(match[3]);
            var edgeLabelMatch =
                (match[4] || "").match(/label\s*=\s*"([^"]*)"/i);
            nodes[from] = true;
            nodes[to] = true;
            var edge = match[2] === "--" ? " --- " : " --> ";
            if (edgeLabelMatch) {
                edge = match[2] === "--"
                    ? " ---|" + mermaidLabel(edgeLabelMatch[1]) + "| "
                    : " -->|" + mermaidLabel(edgeLabelMatch[1]) + "| ";
            }
            lines.push("    " + from + edge + to);
        }
        Object.keys(nodes).forEach(function (id) {
            if (labels[id]) {
                lines.unshift(
                    "    " + id + "[\"" + labels[id] + "\"]");
            }
        });
        return "flowchart " + direction + "\n" + lines.join("\n");
    }

    function convertMarkdownMindmap(source) {
        if (/^\s*mindmap\b/i.test(source)) {
            return source;
        }
        var lines = source.split(/\r?\n/);
        var nodes = [];
        var currentHeadingLevel = 0;
        lines.forEach(function (rawLine) {
            var line = rawLine
                .replace(/^(?:&#x20;|&nbsp;|\u00a0)+/i, "")
                .replace(/^\\+/, "")
                .trim();
            var heading = line.match(/^(#{1,6})\s+(.+)$/);
            if (heading) {
                currentHeadingLevel = heading[1].length;
                nodes.push({
                    level: currentHeadingLevel,
                    text: mermaidLabel(heading[2]),
                    kind: "heading"
                });
                return;
            }
            var item = line.match(/^[-*+]\s+(.+)$/);
            if (item && currentHeadingLevel > 0) {
                nodes.push({
                    level: currentHeadingLevel + 1,
                    text: mermaidLabel(item[1]),
                    kind: "item"
                });
            }
        });
        if (!nodes.length) {
            return "";
        }
        var rootLevel = nodes[0].level;
        var output = ["mindmap"];
        nodes.forEach(function (node, index) {
            if (index === 0) {
                output.push("  root((" + node.text + "))");
            } else {
                var depth = Math.max(1, node.level - rootLevel + 1);
                if (node.kind === "item") {
                    ++depth;
                }
                output.push(
                    new Array(depth + 1).join("  ") + node.text);
            }
        });
        return output.join("\n");
    }

    function convertActivityFlowchart(source) {
        var directionMatch = source.match(
            /^\s*flowchart\s+(LR|RL|TD|TB|BT)\b/i);
        var direction = directionMatch
            ? directionMatch[1].toUpperCase() : "TD";
        var definitions = {};
        var edges = [];
        source.split(/\r?\n/).forEach(function (rawLine) {
            var line = rawLine
                .replace(/^(?:&#x20;|&nbsp;|\u00a0)+/i, "")
                .trim();
            if (!line || /^flowchart\s+/i.test(line)) {
                return;
            }
            var definition = line.match(
                /^([A-Za-z_][\w]*)\s*=>\s*([A-Za-z_][\w]*)\s*:\s*(.+)$/);
            if (definition) {
                definitions[definition[1]] = {
                    id: plantUmlId(definition[1], "Step_"),
                    label: mermaidLabel(definition[3]),
                    shape: definition[2].toLowerCase()
                };
                return;
            }
            if (line.indexOf("->") >= 0) {
                var tokens = line.split(/\s*->\s*/);
                for (var index = 0; index + 1 < tokens.length; index++) {
                    var from = tokens[index].match(
                        /^([A-Za-z_][\w]*)(?:\(([^)]*)\))?$/);
                    var to = tokens[index + 1].match(
                        /^([A-Za-z_][\w]*)(?:\(([^)]*)\))?$/);
                    if (!from || !to) {
                        continue;
                    }
                    edges.push({
                        from: from[1],
                        to: to[1],
                        label: from[2] || ""
                    });
                }
            }
        });
        var output = ["flowchart " + direction];
        function activityNodeId(id) {
            return definitions[id]
                ? definitions[id].id : plantUmlId(id, "Step_");
        }
        function nodeDeclaration(id, fallbackLabel) {
            var node = definitions[id];
            var label = mermaidLabel(
                node ? node.label : fallbackLabel || id);
            var shape = node ? node.shape : "operation";
            if (shape === "condition") {
                return node.id + "{\"" + label + "\"}";
            }
            if (shape === "start" || shape === "end") {
                return node.id + "([\"" + label + "\"])";
            }
            return (node ? node.id : plantUmlId(id, "Step_"))
                + "[\"" + label + "\"]";
        }
        Object.keys(definitions).forEach(function (id) {
            output.push("    " + nodeDeclaration(id, id));
        });
        var unknown = {};
        edges.forEach(function (edge) {
            if (!definitions[edge.from]) {
                unknown[edge.from] = true;
            }
            if (!definitions[edge.to]) {
                unknown[edge.to] = true;
            }
        });
        Object.keys(unknown).forEach(function (id) {
            output.push("    " + nodeDeclaration(id, id));
        });
        edges.forEach(function (edge) {
            output.push(
                "    " + activityNodeId(edge.from)
                + (edge.label
                    ? " -->|" + mermaidLabel(edge.label) + "| "
                    : " --> ")
                + activityNodeId(edge.to));
        });
        return output.join("\n");
    }

    function plantUmlLines(source) {
        return source.split(/\r?\n/)
            .map(function (line) {
                return line
                    .replace(/^(?:&#x20;|&nbsp;|\u00a0)+/i, "")
                    .trim();
            })
            .filter(function (line) {
                return line
                    && !/^@(start|end)uml\b/i.test(line)
                    && !/^(skinparam|title|hide|show|caption|legend)\b/i.test(line)
                    && !/^left to right direction$/i.test(line);
            });
    }

    function plantUmlId(value, prefix) {
        var id = mermaidIdentifier(value);
        return id.replace(/^N_/, prefix || "N_");
    }

    function plantUmlArrow(arrow, label) {
        var dotted = arrow.indexOf("..") >= 0;
        var line = dotted ? " -.->" : " -->";
        if (label) {
            line += "|" + mermaidLabel(label)
                .replace(/\|/g, "/")
                .replace(/<</g, "«")
                .replace(/>>/g, "»") + "|";
        }
        return line;
    }

    function convertPlantUmlUseCase(lines) {
        var actors = {};
        var useCases = {};
        var topNodes = [];
        var blocks = [];
        var relations = [];
        var currentBlock = null;

        function declaration(line) {
            var match = line.match(
                /^(actor|usecase)\s+(?:"([^"]+)"|([^\s]+))(?:\s+as\s+([A-Za-z_][\w]*))?$/i);
            if (!match) {
                return null;
            }
            var kind = match[1].toLowerCase();
            var label = mermaidLabel(match[2] || match[3]);
            var alias = match[4] || label;
            var id = plantUmlId(alias, kind === "actor" ? "Actor_" : "UseCase_");
            var node = {id: id, label: label, kind: kind};
            if (kind === "actor") {
                actors[alias] = id;
                actors[label] = id;
            } else {
                useCases[alias] = id;
                useCases[label] = id;
            }
            if (currentBlock) {
                currentBlock.nodes.push(node);
            } else {
                topNodes.push(node);
            }
            return node;
        }

        function resolve(name) {
            var key = String(name || "").replace(/^["']|["']$/g, "");
            return actors[key] || useCases[key]
                || plantUmlId(key, "Node_");
        }

        lines.forEach(function (line) {
            var block = line.match(
                /^rectangle\s+(?:"([^"]+)"|([^\s{]+))(?:\s+as\s+([A-Za-z_][\w]*))?\s*\{$/i);
            if (block) {
                currentBlock = {
                    id: plantUmlId(
                        block[3] || block[1] || block[2], "Boundary_"),
                    label: mermaidLabel(block[1] || block[2]),
                    nodes: []
                };
                blocks.push(currentBlock);
                return;
            }
            if (line === "}") {
                currentBlock = null;
                return;
            }
            if (declaration(line)) {
                return;
            }
            var relation = line.match(
                /^([A-Za-z_][\w]*)\s+([-.|>]+)\s+([A-Za-z_][\w]*)(?:\s*:\s*(.*))?$/);
            if (relation) {
                relations.push({
                    from: resolve(relation[1]),
                    to: resolve(relation[3]),
                    arrow: relation[2],
                    label: relation[4] || ""
                });
            }
        });

        var output = ["flowchart LR"];
        function appendNode(node, indent) {
            output.push(
                indent + node.id + "([\"" + node.label + "\"]):::"
                + node.kind);
        }
        topNodes.forEach(function (node) { appendNode(node, "    "); });
        blocks.forEach(function (block) {
            output.push(
                "    subgraph " + block.id
                + "[\"" + block.label + "\"]");
            block.nodes.forEach(function (node) {
                appendNode(node, "        ");
            });
            output.push("    end");
        });
        relations.forEach(function (relation) {
            output.push(
                "    " + relation.from
                + plantUmlArrow(relation.arrow, relation.label)
                + " " + relation.to);
        });
        output.push(
            "    classDef actor fill:#e8f1ff,stroke:#4f8cff,"
            + "stroke-width:1.5px,color:#17345f;");
        output.push(
            "    classDef usecase fill:#f4f7fb,stroke:#718096,"
            + "color:#1f2937;");
        return output.join("\n");
    }

    function convertPlantUmlClass(lines) {
        var output = ["classDiagram"];
        var inClass = false;
        var stereotype = "";
        var relationPattern =
            /^[A-Za-z_][\w]*(?:\s+"[^"]*")?\s*(?:<\|--|--\|>|\*--|--\*|o--|--o|<--|-->|\.\.>|<\.\.|--)\s*[A-Za-z_][\w]*(?:\s+"[^"]*")?(?:\s*:\s*.+)?$/;
        lines.forEach(function (line) {
            if (/^(class|interface|abstract\s+class|enum)\s+/i.test(line)) {
                var declaration = line.match(
                    /^(class|interface|abstract\s+class|enum)\s+([A-Za-z_][\w]*)(?:\s+as\s+([A-Za-z_][\w]*))?\s*(\{)?$/i);
                if (!declaration) {
                    return;
                }
                var kind = declaration[1].toLowerCase();
                var name = declaration[3] || declaration[2];
                var label = declaration[3] && declaration[3] !== declaration[2]
                    ? "[\"" + mermaidLabel(declaration[2]) + "\"]" : "";
                output.push("    class " + name + label + " {");
                inClass = true;
                stereotype = kind === "interface" ? "interface"
                    : (kind.indexOf("abstract") === 0 ? "abstract"
                       : (kind === "enum" ? "enumeration" : ""));
                if (stereotype) {
                    output.push("        <<" + stereotype + ">>");
                }
                return;
            }
            if (inClass && line === "}") {
                output.push("    }");
                inClass = false;
                stereotype = "";
                return;
            }
            if (inClass) {
                var member = line
                    .replace(/\{[^}]*\}/g, "")
                    .replace(/^[~#]/, "+")
                    .trim();
                if (!member) {
                    return;
                }
                if (!/^[+\-#~]/.test(member)) {
                    member = "+" + member;
                }
                member = member.replace(
                    /\)\s*:\s*([A-Za-z_][\w<>\[\], ]*)$/,
                    ") $1");
                output.push("        " + member);
                return;
            }
            var namespace = line.match(
                /^package\s+(?:"([^"]+)"|([^\s{]+))(?:\s+as\s+([A-Za-z_][\w]*))?\s*\{$/i);
            if (namespace) {
                output.push(
                    "    namespace " + (namespace[3] || "Package")
                    + " {");
                return;
            }
            if (line === "}" && output.length > 1) {
                output.push("    }");
                return;
            }
            if (relationPattern.test(line)) {
                output.push("    " + line);
            }
        });
        return output.length > 1 ? output.join("\n") : "";
    }

    function convertPlantUmlSequence(lines) {
        var output = ["sequenceDiagram"];
        lines.forEach(function (line) {
            var declaration = line.match(
                /^(participant|actor|boundary|control|entity|database|collections|queue)\s+(.+)$/i);
            if (declaration) {
                var keyword = declaration[1].toLowerCase();
                output.push(
                    "    " + (keyword === "actor" ? "actor" : "participant")
                    + " " + declaration[2]);
                return;
            }
            var relation = line.match(
                /^([^:\s]+)\s+([-.<>]+)\s+([^:\s]+)\s*:\s*(.*)$/);
            if (relation) {
                var dotted = relation[2].indexOf("..") >= 0
                    || relation[2].indexOf("--") >= 0;
                output.push(
                    "    " + relation[1]
                    + (dotted ? " -->> " : " ->> ")
                    + relation[3] + ": " + relation[4]);
            }
        });
        return output.length > 1 ? output.join("\n") : "";
    }

    function convertPlantUmlMindmap(lines) {
        var output = ["mindmap"];
        var rootAdded = false;
        lines.forEach(function (line) {
            var marker = line.match(/^(\*+)\s+(.+)$/);
            if (!marker) {
                return;
            }
            var depth = marker[1].length;
            var text = mermaidLabel(marker[2]);
            output.push(
                new Array(depth + 1).join("  ")
                + (!rootAdded ? "root((" + text + "))" : text));
            rootAdded = true;
        });
        return output.length > 1 ? output.join("\n") : "";
    }

    function convertPlantUmlToMermaid(source) {
        var lines = plantUmlLines(source);
        if (!lines.length) {
            return "";
        }
        if (lines.some(function (line) {
            return /^(actor|usecase)\s+/i.test(line)
                || /^rectangle\s+/i.test(line);
        })) {
            return convertPlantUmlUseCase(lines);
        }
        if (lines.some(function (line) {
            return /^(class|interface|abstract\s+class|enum)\s+/i.test(line)
                || /<\|--|--\|>|\*--|--\*|o--|--o/.test(line);
        })) {
            var classDiagram = convertPlantUmlClass(lines);
            if (classDiagram) {
                return classDiagram;
            }
        }
        if (lines.some(function (line) {
            return /^(participant|actor|boundary|control|entity|database|collections|queue)\s+/i.test(line)
                || /(?:->|-->|->>|-->>|\.\.>)\s*[^:]+:/.test(line);
        })) {
            var sequence = convertPlantUmlSequence(lines);
            if (sequence) {
                return sequence;
            }
        }
        if (lines.some(function (line) {
            return /^\*+\s+/.test(line);
        })) {
            return convertPlantUmlMindmap(lines);
        }

        var steps = lines.filter(function (line) {
            return /^:.*;$/.test(line) || /^[^@{}]+$/.test(line);
        }).map(function (line) {
            return line.replace(/^:\s*/, "").replace(/;$/, "").trim();
        }).filter(Boolean);
        if (!steps.length) {
            return "";
        }
        var flow = ["flowchart TD"];
        steps.forEach(function (step, index) {
            flow.push(
                "    S" + index + "[\"" + mermaidLabel(step) + "\"]");
            if (index > 0) {
                flow.push(
                    "    S" + (index - 1) + " --> S" + index);
            }
        });
        return flow.join("\n");
    }

    function mermaidSourceForLanguage(language, source) {
        if (language === "mermaid") {
            return normalizeMermaidSource(source);
        }
        if (language === "mindmap") {
            return convertMarkdownMindmap(source);
        }
        if (language === "flowchart" || language === "flow") {
            if (/=>\s*(start|end|condition|operation)\s*:/i.test(source)) {
                return convertActivityFlowchart(source);
            }
            return /^\s*(flowchart|graph)\b/i.test(source)
                ? normalizeMermaidSource(source)
                : "flowchart TD\n" + normalizeMermaidSource(source);
        }
        if (language === "graphviz"
            || language === "dot"
            || language === "graph") {
            if (/^\s*(flowchart|graph)\b/i.test(source)) {
                return normalizeMermaidSource(source);
            }
            return convertDotToMermaid(source);
        }
        if (language === "plantuml" || language === "puml") {
            return convertPlantUmlToMermaid(source);
        }
        return "";
    }

    function diagramLanguage(code) {
        var match = (code.className || "")
            .match(/language-([A-Za-z0-9_-]+)/);
        return match ? match[1].toLowerCase() : "";
    }

    function normalizeMermaidSource(source) {
        return source.split(/\r?\n/).map(function (line) {
            var normalized = line
                .replace(/&#x20;|&nbsp;|&#160;|\u00a0/gi, " ")
                .trim();
            if (/^end$/i.test(normalized)) {
                return normalized;
            }
            var reserved = {
                graph: "graph_node",
                end: "end_node",
                subgraph: "subgraph_node",
                style: "style_node",
                classDef: "classDef_node",
                class: "class_node",
                click: "click_node"
            };
            return normalized.replace(
                /(^|[\s|])(graph|end|subgraph|style|classDef|class|click)(?=\s*(?:\[|\(|\{|-->|---|-\.->|==>|$))/gi,
                function (all, prefix, id) {
                    var mapped = reserved[id]
                        || reserved[id.toLowerCase()];
                    return prefix + (mapped || id);
                });
        }).join("\n");
    }

    function convertMermaidBlocks() {
        var diagrams = [];
        if (!window.mermaid) {
            return diagrams;
        }
        document.querySelectorAll("pre code")
            .forEach(function (code) {
                var language = diagramLanguage(code);
                var source = mermaidSourceForLanguage(
                    language, code.textContent);
                if (!source) {
                    return;
                }
                var diagram = document.createElement("div");
                diagram.className = "mermaid-diagram";
                diagram.dataset.diagramType = language;
                diagram.dataset.exportSource = code.textContent;
                diagram.textContent = source;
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

    var echartInstances = [];

    function disposeECharts() {
        echartInstances.forEach(function (chart) {
            try {
                chart.dispose();
            } catch (error) {
                console.warn("ECharts dispose:", error);
            }
        });
        echartInstances = [];
    }

    function convertEChartsBlocks() {
        var charts = [];
        document.querySelectorAll(
            "pre code.language-echarts, pre code.language-echart")
            .forEach(function (code) {
                var chart = document.createElement("div");
                chart.className = "echarts-diagram";
                chart.dataset.source = code.textContent;
                code.parentElement.replaceWith(chart);
                charts.push(chart);
            });
        return charts;
    }

    function showEChartsError(chart, source, error) {
        chart.classList.add("echarts-error");
        var message = document.createElement("p");
        message.className = "echarts-error-message";
        message.textContent = "ECharts 配置解析失败";
        var pre = document.createElement("pre");
        var code = document.createElement("code");
        code.className = "language-json";
        code.textContent = source;
        pre.appendChild(code);
        chart.appendChild(message);
        chart.appendChild(pre);
        console.warn("ECharts:", error);
    }

    function renderEChartsCharts(charts) {
        disposeECharts();
        if (!charts.length) {
            return;
        }
        if (!window.echarts) {
            charts.forEach(function (chart) {
                showEChartsError(
                    chart, chart.dataset.source || "",
                    "ECharts runtime unavailable");
            });
            return;
        }
        var styles = window.getComputedStyle(document.documentElement);
        function cssValue(name, fallback) {
            return styles.getPropertyValue(name).trim() || fallback;
        }
        charts.forEach(function (chart) {
            var source = chart.dataset.source || "";
            var option;
            try {
                option = JSON.parse(
                    source.trim().replace(/;\s*$/, ""));
            } catch (error) {
                showEChartsError(chart, source, error);
                return;
            }
            try {
                chart.style.height =
                    Number(option.height) > 0
                        ? Number(option.height) + "px" : "360px";
                delete option.height;
                option.backgroundColor = "transparent";
                option.textStyle = Object.assign({
                    color: cssValue("--md-text", "#273142"),
                    fontFamily: "'Microsoft YaHei UI', sans-serif"
                }, option.textStyle || {});
                if (!option.color) {
                    option.color = [
                        cssValue("--md-accent", "#4493f8"),
                        "#3fb950",
                        "#d29922",
                        "#a371f7",
                        "#f85149"
                    ];
                }
                var instance = window.echarts.init(
                    chart, null, {renderer: "canvas"});
                instance.setOption(option, true);
                echartInstances.push(instance);
            } catch (error) {
                showEChartsError(chart, source, error);
            }
        });
    }

    window.addEventListener("resize", function () {
        echartInstances.forEach(function (chart) {
            chart.resize();
        });
    });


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
        var scrollMaximum = Math.max(
            0,
            Math.max(
                document.documentElement.scrollHeight,
                document.body.scrollHeight)
                - window.innerHeight);
        if (typeof window.nebulaPreview.reportScrollRatio === "function") {
            window.nebulaPreview.reportScrollRatio(
                scrollMaximum > 0
                    ? Math.max(0, Math.min(1, window.scrollY / scrollMaximum))
                    : 0);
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
    document.addEventListener("dblclick", function (event) {
        var table = event.target && event.target.closest
            ? event.target.closest("table")
            : null;
        if (!table || !window.nebulaPreview
            || typeof window.nebulaPreview.openTableEditor
                !== "function") {
            return;
        }
        var tables = Array.prototype.slice.call(
            document.querySelectorAll("table"));
        var index = tables.indexOf(table);
        if (index >= 0) {
            window.nebulaPreview.openTableEditor(index);
            event.preventDefault();
        }
    });
            scheduleCurrentHeadingReport();
        });
    }

    async function enhanceMarkdownContent() {
        prepareAlerts();
        wrapTables();
        disposeECharts();
        var mermaidDiagrams = convertMermaidBlocks();
        var echarts = convertEChartsBlocks();
        enhanceTasks();
        enhanceCodeBlocks();
        enhanceMath();
        enhanceImages();
        enhanceInternalLinks();
        await renderMermaidDiagrams(mermaidDiagrams);
        renderEChartsCharts(echarts);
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
