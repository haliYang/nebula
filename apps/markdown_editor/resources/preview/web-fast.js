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
            var targetId = href.slice(1);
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
            if (window.nebulaPreview
                && typeof window.nebulaPreview.reportScrollRatio
                    === "function") {
                var maximum = Math.max(
                    0,
                    document.documentElement.scrollHeight
                        - window.innerHeight);
                window.nebulaPreview.reportScrollRatio(
                    maximum > 0
                        ? Math.max(0, Math.min(1, window.scrollY / maximum))
                        : 0);
            }
        });
        window.addEventListener("scroll", function () {
            var maximum = Math.max(
                0, document.documentElement.scrollHeight - window.innerHeight);
            if (window.nebulaPreview
                && typeof window.nebulaPreview.reportScrollRatio
                    === "function") {
                window.nebulaPreview.reportScrollRatio(
                    maximum > 0
                        ? Math.max(0, Math.min(1, window.scrollY / maximum))
                        : 0);
            }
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
