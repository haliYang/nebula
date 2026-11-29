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
