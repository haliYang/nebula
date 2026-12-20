import {
  Compartment,
  EditorState,
  StateEffect
} from "@codemirror/state";
import {
  Decoration,
  EditorView,
  ViewPlugin,
  WidgetType,
  drawSelection,
  highlightActiveLine,
  keymap
} from "@codemirror/view";
import {
  HighlightStyle,
  foldGutter,
  foldService,
  syntaxHighlighting,
  syntaxTree
} from "@codemirror/language";
import {
  defaultKeymap,
  history,
  historyKeymap,
  indentWithTab,
  redo,
  redoDepth,
  undo,
  undoDepth
} from "@codemirror/commands";
import {
  markdown,
  markdownLanguage
} from "@codemirror/lang-markdown";
import {
  highlightSelectionMatches,
  searchKeymap
} from "@codemirror/search";
import { GFM } from "@lezer/markdown";
import { tags } from "@lezer/highlight";

let view = null;
let bridge = null;
let bridgeConnecting = false;
let changeTimer = null;
let darkTheme = true;
let programmaticChange = false;
let currentStateId = null;
let currentBaseUrl = "";
let mermaidWidgetSerial = 0;
const editorStates = new Map();
const scrollPositions = new Map();
const themeCompartment = new Compartment();
const refreshLivePreview = StateEffect.define();

const markClasses = {
  StrongEmphasis: "cm-lp-strong",
  Emphasis: "cm-lp-emphasis",
  Strikethrough: "cm-lp-strike",
  InlineCode: "cm-lp-inline-code",
  Link: "cm-lp-link",
  Image: "cm-lp-image-source",
  TaskMarker: "cm-lp-task-marker"
};

function notifyHistoryState() {
  if (view && bridge && bridge.updateHistoryState) {
    bridge.updateHistoryState(
      undoDepth(view.state) > 0,
      redoDepth(view.state) > 0);
  }
}

function notifySelectionState() {
  if (view && bridge && bridge.selectionUpdated) {
    const selection = view.state.selection.main;
    let popupX = 0;
    let popupY = 0;
    try {
      const coordinates = view.coordsAtPos(selection.head);
      if (coordinates) {
        popupX = Math.round(coordinates.right);
        popupY = Math.round(coordinates.bottom);
      }
    } catch {
    }
    bridge.selectionUpdated(
      selection.anchor, selection.head, popupX, popupY);
  }
}

function requestHostCommand(command, argument) {
  if (!bridge || !bridge.requestHostCommand) {
    return false;
  }
  bridge.requestHostCommand(command, argument == null ? null : argument);
  return true;
}

function initializeMermaid() {
  if (window.mermaid) {
    const styles = window.getComputedStyle(document.documentElement);
    const value = name => styles.getPropertyValue(name).trim();
    window.mermaid.initialize({
      startOnLoad: false,
      securityLevel: "strict",
      theme: "base",
      themeVariables: {
        darkMode: darkTheme,
        background: value("--lp-background"),
        primaryColor: value("--lp-surface"),
        primaryTextColor: value("--lp-text"),
        primaryBorderColor: value("--lp-border"),
        secondaryColor: value("--lp-code"),
        tertiaryColor: value("--lp-surface")
      }
    });
  }
}

const lineClasses = {
  ATXHeading1: "cm-lp-h1",
  ATXHeading2: "cm-lp-h2",
  ATXHeading3: "cm-lp-h3",
  ATXHeading4: "cm-lp-h4",
  ATXHeading5: "cm-lp-h5",
  ATXHeading6: "cm-lp-h6",
  Blockquote: "cm-lp-quote",
  FencedCode: "cm-lp-code",
  Table: "cm-lp-table",
  ListItem: "cm-lp-list-item",
  HorizontalRule: "cm-lp-rule"
};

const hiddenInactiveMarkers = new Set([
  "HeaderMark",
  "EmphasisMark",
  "StrikethroughMark",
  "CodeMark",
  "QuoteMark",
  "LinkMark"
]);

class WikiLinkWidget extends WidgetType {
  constructor(target, label) {
    super();
    this.target = target;
    this.label = label;
  }

  eq(other) {
    return other.target === this.target
      && other.label === this.label;
  }

  toDOM() {
    const link = document.createElement("span");
    link.className = "cm-lp-wiki-link";
    link.dataset.wikiTarget = this.target;
    link.title = "Ctrl+单击打开：“" + this.target + "”";
    link.textContent = this.label;
    return link;
  }

  ignoreEvent() {
    return false;
  }
}

function openImagePreview(source, alt) {
  const overlay = document.createElement("div");
  overlay.className = "cm-lp-image-lightbox";
  overlay.setAttribute("role", "dialog");
  overlay.setAttribute("aria-modal", "true");
  overlay.setAttribute("aria-label", alt || "图片预览");
  const image = document.createElement("img");
  image.src = source;
  image.alt = alt || "";
  const close = document.createElement("button");
  close.type = "button";
  close.textContent = "×";
  close.setAttribute("aria-label", "关闭图片预览");
  const dismiss = () => {
    overlay.remove();
    document.removeEventListener("keydown", keydown);
  };
  const keydown = event => {
    if (event.key === "Escape") {
      dismiss();
    }
  };
  close.addEventListener("click", dismiss);
  overlay.addEventListener("click", event => {
    if (event.target === overlay) {
      dismiss();
    }
  });
  document.addEventListener("keydown", keydown);
  overlay.appendChild(close);
  overlay.appendChild(image);
  document.body.appendChild(overlay);
}

class InlineImageWidget extends WidgetType {
  constructor(url, title, inline, from, previewBelow) {
    super();
    this.url = url;
    this.title = title;
    this.inline = Boolean(inline);
    this.from = from || 0;
    this.previewBelow = Boolean(previewBelow);
  }

  get lineBreaks() {
    return this.inline ? 0 : 1;
  }

  eq(other) {
    return other.url === this.url
      && other.title === this.title
      && other.inline === this.inline
      && other.from === this.from
      && other.previewBelow === this.previewBelow;
  }

  toDOM() {
    const wrapper = document.createElement("span");
    wrapper.className = this.inline
      ? "cm-lp-image-widget cm-lp-image-inline"
      : "cm-lp-image-widget";
    const image = document.createElement("img");
    try {
      image.src = new URL(this.url, currentBaseUrl).href;
    } catch {
      image.src = this.url;
    }
    image.alt = this.title;
    image.loading = "lazy";
    image.title = this.previewBelow || this.inline
      ? "单击查看大图，双击编辑 Markdown"
      : "单击编辑 Markdown";
    image.addEventListener("click", event => {
      event.preventDefault();
      event.stopPropagation();
      if (!this.inline && !this.previewBelow) {
        if (view) {
          view.dispatch({
            selection: {
              anchor: Math.min(
                this.from + 2, view.state.doc.length)
            }
          });
          view.focus();
        }
        return;
      }
      openImagePreview(image.src, image.alt);
    });
    image.addEventListener("dblclick", event => {
      event.preventDefault();
      event.stopPropagation();
      if (view) {
        view.dispatch({
          selection: { anchor: Math.min(this.from + 2, view.state.doc.length) }
        });
        view.focus();
      }
    });
    wrapper.appendChild(image);
    return wrapper;
  }

  ignoreEvent() {
    return false;
  }
}

class TaskCheckboxWidget extends WidgetType {
  constructor(checked, from, to) {
    super();
    this.checked = checked;
    this.from = from;
    this.to = to;
  }

  eq(other) {
    return other.checked === this.checked
      && other.from === this.from
      && other.to === this.to;
  }

  toDOM() {
    const button = document.createElement("button");
    button.type = "button";
    button.className = "cm-lp-task-checkbox";
    button.textContent = this.checked ? "✓" : "";
    button.setAttribute(
      "aria-label", this.checked ? "标记为未完成" : "标记为已完成");
    button.addEventListener("click", event => {
      event.preventDefault();
      event.stopPropagation();
      if (!view) {
        return;
      }
      view.dispatch({
        changes: {
          from: this.from,
          to: this.to,
          insert: this.checked ? "[ ]" : "[x]"
        },
        userEvent: "input.toggleTask"
      });
      view.focus();
    });
    return button;
  }

  ignoreEvent() {
    return false;
  }
}

function splitTableRow(text) {
  let value = text.trim();
  if (value.startsWith("|")) {
    value = value.slice(1);
  }
  if (value.endsWith("|")) {
    value = value.slice(0, -1);
  }
  const cells = [];
  let current = "";
  let escaped = false;
  for (const character of value) {
    if (escaped) {
      current += character;
      escaped = false;
    } else if (character === "\\") {
      escaped = true;
    } else if (character === "|") {
      cells.push(current.trim());
      current = "";
    } else {
      current += character;
    }
  }
  cells.push(current.trim());
  return cells;
}

function tableAlignment(cell) {
  const value = cell.trim();
  const left = value.startsWith(":");
  const right = value.endsWith(":");
  if (left && right) {
    return "center";
  }
  return right ? "right" : "left";
}

function appendInlineMarkdown(parent, source, depth) {
  if ((depth || 0) > 2) {
    parent.appendChild(document.createTextNode(source));
    return;
  }
  const pattern =
    /(\*\*[^*\n]+\*\*|__[^_\n]+__|~~[^~\n]+~~|`[^`\n]+`|==[^=\n]+==|\[\[[^\]\n]+\]\]|\[[^\]\n]+\]\([^)\n]+\)|\*[^*\n]+\*|_[^_\n]+_)/g;
  let cursor = 0;
  let match = null;
  while ((match = pattern.exec(source)) !== null) {
    if (match.index > cursor) {
      parent.appendChild(
        document.createTextNode(source.slice(cursor, match.index)));
    }
    const token = match[0];
    let element = null;
    let inner = token;
    if (token.startsWith("**") || token.startsWith("__")) {
      element = document.createElement("strong");
      inner = token.slice(2, -2);
    } else if (token.startsWith("~~")) {
      element = document.createElement("del");
      inner = token.slice(2, -2);
    } else if (token.startsWith("`")) {
      element = document.createElement("code");
      inner = token.slice(1, -1);
    } else if (token.startsWith("==")) {
      element = document.createElement("mark");
      inner = token.slice(2, -2);
    } else if (token.startsWith("[[")) {
      element = document.createElement("span");
      element.className = "cm-lp-wiki-link";
      const parts = token.slice(2, -2).split("|");
      inner = (parts.length > 1 ? parts.slice(1).join("|") : parts[0]).trim();
    } else if (token.startsWith("[")) {
      element = document.createElement("span");
      element.className = "cm-lp-link";
      const separator = token.lastIndexOf("](");
      inner = token.slice(1, separator);
    } else {
      element = document.createElement("em");
      inner = token.slice(1, -1);
    }
    if (element.tagName === "CODE" || element.tagName === "DEL") {
      element.textContent = inner;
    } else {
      appendInlineMarkdown(element, inner, (depth || 0) + 1);
    }
    parent.appendChild(element);
    cursor = match.index + token.length;
  }
  if (cursor < source.length) {
    parent.appendChild(document.createTextNode(source.slice(cursor)));
  }
}

class MarkdownTableWidget extends WidgetType {
  constructor(source, from) {
    super();
    this.source = source;
    this.from = from || 0;
  }

  get lineBreaks() {
    return 1;
  }

  eq(other) {
    return other.source === this.source
      && other.from === this.from;
  }

  toDOM() {
    const wrapper = document.createElement("div");
    wrapper.className = "cm-lp-table-widget";
    const lines = this.source
      .split("\n")
      .filter(line => line.trim());
    if (lines.length < 2) {
      wrapper.textContent = this.source;
      return wrapper;
    }
    const header = splitTableRow(lines[0]);
    const delimiter = splitTableRow(lines[1]);
    const alignments = delimiter.map(tableAlignment);
    const table = document.createElement("table");
    const thead = document.createElement("thead");
    const headerRow = document.createElement("tr");
    header.forEach((cell, index) => {
      const element = document.createElement("th");
      appendInlineMarkdown(element, cell, 0);
      element.style.textAlign = alignments[index] || "left";
      headerRow.appendChild(element);
    });
    thead.appendChild(headerRow);
    table.appendChild(thead);
    const tbody = document.createElement("tbody");
    lines.slice(2).forEach(line => {
      const row = document.createElement("tr");
      splitTableRow(line).forEach((cell, index) => {
        const element = document.createElement("td");
        appendInlineMarkdown(element, cell, 0);
        element.style.textAlign = alignments[index] || "left";
        row.appendChild(element);
      });
      tbody.appendChild(row);
    });
    table.appendChild(tbody);
    wrapper.appendChild(table);
    wrapper.addEventListener("mousedown", event => {
      event.preventDefault();
      event.stopPropagation();
      if (view) {
        view.dispatch({
          selection: {
            anchor: Math.min(
              this.from + 1, view.state.doc.length)
          }
        });
        view.focus();
      }
    });
    return wrapper;
  }

  ignoreEvent() {
    return false;
  }
}

class MathBlockWidget extends WidgetType {
  constructor(source) {
    super();
    this.source = source;
  }

  eq(other) {
    return other.source === this.source;
  }

  toDOM() {
    const wrapper = document.createElement("div");
    wrapper.className = "cm-lp-math-widget";
    if (window.katex) {
      try {
        window.katex.render(this.source, wrapper, {
          displayMode: true,
          throwOnError: false
        });
        return wrapper;
      } catch {
      }
    }
    wrapper.textContent = this.source;
    return wrapper;
  }
}

class InlineMathWidget extends WidgetType {
  constructor(source) {
    super();
    this.source = source;
  }

  eq(other) {
    return other.source === this.source;
  }

  toDOM() {
    const element = document.createElement("span");
    element.className = "cm-lp-inline-math";
    if (window.katex) {
      try {
        window.katex.render(this.source, element, {
          displayMode: false,
          throwOnError: false
        });
        return element;
      } catch {
      }
    }
    element.textContent = "$" + this.source + "$";
    return element;
  }

  ignoreEvent() {
    return false;
  }
}

class FootnoteReferenceWidget extends WidgetType {
  constructor(label) {
    super();
    this.label = label;
  }

  eq(other) {
    return other.label === this.label;
  }

  toDOM() {
    const element = document.createElement("sup");
    element.className = "cm-lp-footnote";
    element.textContent = this.label;
    element.title = "脚注：" + this.label;
    return element;
  }

  ignoreEvent() {
    return false;
  }
}

class MermaidBlockWidget extends WidgetType {
  constructor(source) {
    super();
    this.source = source;
  }

  eq(other) {
    return other.source === this.source;
  }

  toDOM() {
    const wrapper = document.createElement("div");
    wrapper.className = "cm-lp-mermaid-widget";
    const diagram = document.createElement("pre");
    diagram.className = "mermaid";
    diagram.textContent = this.source;
    wrapper.appendChild(diagram);
    window.requestAnimationFrame(() => {
      if (!window.mermaid) {
        diagram.classList.add("cm-lp-widget-fallback");
        diagram.textContent = "Mermaid runtime unavailable";
        return;
      }
      const id = "cm-live-mermaid-" + (++mermaidWidgetSerial);
      window.mermaid.render(id, this.source)
        .then(result => {
          diagram.innerHTML =
            typeof result === "string" ? result : result.svg;
          if (result && typeof result.bindFunctions === "function") {
            result.bindFunctions(diagram);
          }
        })
        .catch(error => {
          diagram.classList.add("cm-lp-widget-fallback");
          diagram.textContent =
            "Mermaid preview error: "
            + (error && error.message ? error.message : error);
          console.error("Mermaid preview:", error);
        });
    });
    return wrapper;
  }
}

class CodeBlockWidget extends WidgetType {
  constructor(source, language, from) {
    super();
    this.source = source;
    this.language = language;
    this.from = from;
  }

  eq(other) {
    return other.source === this.source
      && other.language === this.language
      && other.from === this.from;
  }

  toDOM() {
    const wrapper = document.createElement("div");
    wrapper.className = "cm-lp-code-widget";
    const header = document.createElement("div");
    header.className = "cm-lp-code-header";
    const label = document.createElement("span");
    label.textContent = this.language || "text";
    header.appendChild(label);
    if (this.language && this.language.toLowerCase() !== "mermaid") {
      const copy = document.createElement("button");
      copy.type = "button";
      copy.textContent = "复制";
      copy.addEventListener("click", event => {
        event.preventDefault();
        event.stopPropagation();
        if (navigator.clipboard && navigator.clipboard.writeText) {
          navigator.clipboard.writeText(this.source).catch(() => {});
        }
      });
      header.appendChild(copy);
    }
    const pre = document.createElement("pre");
    const code = document.createElement("code");
    code.textContent = this.source;
    if (this.language) {
      code.className = "language-" + this.language;
    }
    pre.appendChild(code);
    wrapper.appendChild(header);
    wrapper.appendChild(pre);
    wrapper.addEventListener("mousedown", event => {
      if (event.target.closest && event.target.closest("button")) {
        return;
      }
      event.preventDefault();
      if (view) {
        view.dispatch({
          selection: { anchor: this.from + 1 }
        });
        view.focus();
      }
    });
    window.requestAnimationFrame(() => {
      if (window.hljs && this.language) {
        try {
          window.hljs.highlightElement(code);
        } catch {
        }
      }
    });
    return wrapper;
  }

  ignoreEvent() {
    return false;
  }
}

function activeLineStarts(state) {
  const result = new Set();
  for (const range of state.selection.ranges) {
    result.add(state.doc.lineAt(range.head).from);
  }
  return result;
}

function buildLiveDecorations(view) {
  const renderImageWidgets = true;
  const renderTableWidgets = true;
  const renderMathWidgets = true;
  const renderMermaidWidgets = true;
  const ranges = [];
  const lineKeys = new Set();
  const activeLines = activeLineStarts(view.state);
  const blockedRanges = [];
  const state = view.state;
  const tree = syntaxTree(state);
  const first = state.doc.lineAt(view.viewport.from);
  const last = state.doc.lineAt(view.viewport.to);

  function rangeIsActive(from, to) {
    return state.selection.ranges.some(
      range => range.from <= to && range.to >= from);
  }

  function lineIsBlocked(position) {
    return blockedRanges.some(
      range => position >= range.from && position <= range.to);
  }

  function addBlockWidget(firstLine, lastLine, widget) {
    const blockTo = lastLine.number < state.doc.lines
      ? lastLine.to + 1 : lastLine.to;
    blockedRanges.push({
      from: firstLine.from,
      to: blockTo
    });
    let line = firstLine;
    while (true) {
      if (line.number === firstLine.number) {
        ranges.push(
          Decoration.replace({ widget })
            .range(line.from, line.to));
      } else {
        ranges.push(
          Decoration.line({ class: "cm-lp-widget-row" })
            .range(line.from));
        if (line.from < line.to) {
          ranges.push(
            Decoration.replace({})
              .range(line.from, line.to));
        }
      }
      if (line.number >= lastLine.number) {
        break;
      }
      line = state.doc.line(line.number + 1);
    }
  }

  function addPreviewBelow(lastLine, widget) {
    const position = lastLine.to;
    ranges.push(
      Decoration.widget({
        widget,
        side: 1
      }).range(position));
  }

  function nodeIsInside(position, name) {
    let node = tree.resolveInner(position, 1);
    while (node) {
      if (node.name === name) {
        return true;
      }
      node = node.parent;
    }
    return false;
  }

  for (let line = first; ; line = state.doc.line(line.number + 1)) {
    const trimmed = line.text.trim();
    const image = trimmed.match(
      /^!\[([^\]]*)\]\(\s*(<[^>]+>|[^)\s]+)(?:\s+"([^"]*)")?\s*\)$/);
    if (renderImageWidgets && image) {
      const imageTarget = image[2].startsWith("<") && image[2].endsWith(">")
        ? image[2].slice(1, -1) : image[2];
      const widget = new InlineImageWidget(
        imageTarget, image[3] || image[1], false, line.from,
        activeLines.has(line.from));
      if (activeLines.has(line.from)) {
        addPreviewBelow(line, widget);
      } else {
        addBlockWidget(line, line, widget);
      }
    } else if (!nodeIsInside(line.from, "FencedCode")) {
      const singleLineMath = trimmed.match(/^\$\$([\s\S]+)\$\$$/);
      if (renderMathWidgets
          && singleLineMath && !activeLines.has(line.from)) {
        addBlockWidget(
          line, line,
          new MathBlockWidget(singleLineMath[1].trim()));
      } else if (renderMathWidgets && trimmed === "$$"
                 && !activeLines.has(line.from)) {
        let endLine = line;
        const source = [];
        while (endLine.number < state.doc.lines) {
          endLine = state.doc.line(endLine.number + 1);
          if (endLine.text.trim() === "$$") {
            addBlockWidget(
              line, endLine,
              new MathBlockWidget(source.join("\n")));
            break;
          }
          source.push(endLine.text);
        }
      }
    }
    const codeFence = trimmed.match(
      /^(```+|~~~+)\s*([^`\s~]+)?.*$/);
    const mermaidFence = trimmed.match(/^(```+|~~~+)mermaid\s*$/i);
    if (codeFence && !lineIsBlocked(line.from) && !mermaidFence
        && (!codeFence[2]
            || codeFence[2].toLowerCase() !== "mermaid")) {
      let endLine = line;
      const source = [];
      const marker = codeFence[1].charAt(0);
      let found = false;
      while (endLine.number < state.doc.lines) {
        endLine = state.doc.line(endLine.number + 1);
        const closing = endLine.text.trim();
        if (closing.startsWith(marker.repeat(3))
            && /^[`~]+\s*$/.test(closing)
            && !closing.includes(" ")) {
          found = true;
          break;
        }
        source.push(endLine.text);
      }
      if (found
          && !rangeIsActive(line.from, endLine.to)) {
        addBlockWidget(
          line, endLine,
          new CodeBlockWidget(
            source.join("\n"),
            (codeFence[2] || "").toLowerCase(),
            line.from));
      }
    }
    if (renderMermaidWidgets && !lineIsBlocked(line.from)
        && mermaidFence) {
      let endLine = line;
      const source = [];
      const marker = mermaidFence[1].charAt(0);
      let found = false;
      while (endLine.number < state.doc.lines) {
        endLine = state.doc.line(endLine.number + 1);
        if (endLine.text.trim().startsWith(marker.repeat(3))) {
          found = true;
          break;
        }
        source.push(endLine.text);
      }
      if (found && !rangeIsActive(line.from, endLine.to)) {
        addBlockWidget(
          line, endLine,
          new MermaidBlockWidget(source.join("\n")));
      }
    }
    if (line.number >= last.number) {
      break;
    }
  }

  function addLine(position, className) {
    const line = state.doc.lineAt(position);
    const key = line.from + ":" + className;
    if (lineKeys.has(key) || lineIsBlocked(line.from)) {
      return;
    }
    lineKeys.add(key);
    ranges.push(Decoration.line({ class: className }).range(line.from));
  }

  function addBlockLines(from, to, className) {
    let line = state.doc.lineAt(from);
    const endLine = state.doc.lineAt(to);
    while (true) {
      addLine(line.from, className);
      if (line.number >= endLine.number) {
        break;
      }
      line = state.doc.line(line.number + 1);
    }
  }

  tree.iterate({
    from: view.viewport.from,
    to: view.viewport.to,
    enter(node) {
      const line = state.doc.lineAt(node.from);
      if (lineIsBlocked(node.from)) {
        return false;
      }
      if (renderTableWidgets && node.name === "Table") {
        const firstTableLine = state.doc.lineAt(node.from);
        const lastTableLine = state.doc.lineAt(node.to);
        const widget = new MarkdownTableWidget(
          state.sliceDoc(
            firstTableLine.from, lastTableLine.to),
          firstTableLine.from);
        if (rangeIsActive(firstTableLine.from, lastTableLine.to)) {
          addPreviewBelow(lastTableLine, widget);
        } else {
          addBlockWidget(
            firstTableLine, lastTableLine, widget);
          return false;
        }
      }
      if (lineClasses[node.name]) {
        if (node.name === "Blockquote"
            || node.name === "FencedCode"
            || node.name === "Table") {
          addBlockLines(node.from, node.to, lineClasses[node.name]);
        } else {
          addLine(node.from, lineClasses[node.name]);
        }
      }
      if (markClasses[node.name]
          && (node.name !== "TaskMarker"
              || activeLines.has(line.from))) {
        ranges.push(
          Decoration.mark({ class: markClasses[node.name] })
            .range(node.from, node.to));
      }
      if (node.name === "TaskMarker"
          && !activeLines.has(line.from)) {
        ranges.push(
          Decoration.replace({
            widget: new TaskCheckboxWidget(
              state.sliceDoc(node.from, node.to).toLowerCase()
                .includes("x"),
              node.from,
              node.to)
          }).range(node.from, node.to));
      }
      if (node.name === "URL"
          && !activeLines.has(line.from)
          && node.node.parent
          && node.node.parent.name === "Link") {
        ranges.push(Decoration.replace({}).range(node.from, node.to));
      }
      if (node.name === "Link" && !activeLines.has(line.from)) {
        const source = state.sliceDoc(node.from, node.to);
        const match = source.match(
          /^!?\[[^\]]*\]\(\s*(<[^>]+>|[^)\s]+)/);
        if (match) {
          let target = match[1];
          if (target.startsWith("<") && target.endsWith(">")) {
            target = target.slice(1, -1);
          }
          ranges.push(
            Decoration.mark({
              class: "cm-lp-document-link",
              attributes: { "data-document-target": target }
            }).range(node.from, node.to));
        }
      }
      if (hiddenInactiveMarkers.has(node.name)
          && !activeLines.has(line.from)) {
        ranges.push(Decoration.replace({}).range(node.from, node.to));
      }
    }
  });

  for (let line = first; ; line = state.doc.line(line.number + 1)) {
    if (!activeLines.has(line.from)
        && !lineIsBlocked(line.from)
        && !nodeIsInside(line.from, "FencedCode")) {
      const wikiLink = /\[\[([^\]\n]+)\]\]/g;
      let match = null;
      while ((match = wikiLink.exec(line.text)) !== null) {
        const parts = match[1].split("|");
        const target = (parts.shift() || "").trim();
        const label = parts.join("|").trim() || target;
        if (!target) {
          continue;
        }
        ranges.push(
          Decoration.replace({
            widget: new WikiLinkWidget(target, label)
          }).range(
            line.from + match.index,
            line.from + match.index + match[0].length));
      }
      const insideInlineCode = position => {
        let node = tree.resolveInner(position, 1);
        while (node) {
          if (node.name === "InlineCode") {
            return true;
          }
          node = node.parent;
        }
        return false;
      };
      const admonition = line.text.match(
        /^\s*>\s*\[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION)\]/i);
      if (admonition) {
        const kind = admonition[1].toLowerCase();
        ranges.push(
          Decoration.line({
            class: "cm-lp-admonition cm-lp-admonition-" + kind
          }).range(line.from),
          Decoration.mark({
            class: "cm-lp-admonition-label"
          }).range(
            line.from + admonition[0].lastIndexOf("[!"),
            line.from + admonition[0].length));
      }
      const highlight = /==([^=\n]+)==/g;
      while ((match = highlight.exec(line.text)) !== null) {
        const start = line.from + match.index;
        if (insideInlineCode(start + 2)) {
          continue;
        }
        const inner = line.from + match.index + 2;
        ranges.push(
          Decoration.replace({}).range(start, inner),
          Decoration.mark({ class: "cm-lp-highlight" })
            .range(inner, inner + match[1].length),
          Decoration.replace({}).range(
            inner + match[1].length,
            start + match[0].length));
      }
      const inlineMath = /\$(?!\$)(?=\S)([^$\n]*?\S)\$/g;
      while ((match = inlineMath.exec(line.text)) !== null) {
        const start = line.from + match.index;
        if (line.text.charAt(match.index - 1) === "\\"
            || insideInlineCode(start + 1)) {
          continue;
        }
        ranges.push(
          Decoration.replace({
            widget: new InlineMathWidget(match[1])
          }).range(start, start + match[0].length));
      }
      const inlineImage =
        /!\[([^\]\n]*)\]\(\s*(<[^>]+>|[^)\s]+)(?:\s+"([^"]*)")?\s*\)/g;
      while ((match = inlineImage.exec(line.text)) !== null) {
        const start = line.from + match.index;
        if (insideInlineCode(start + 1)) {
          continue;
        }
        const target = match[2].startsWith("<") && match[2].endsWith(">")
          ? match[2].slice(1, -1) : match[2];
        ranges.push(
          Decoration.replace({
            widget: new InlineImageWidget(
              target, match[3] || match[1], true, start, false)
          }).range(start, start + match[0].length));
      }
      const definition = line.text.match(/^\[\^([^\]\n]+)\]:\s*/);
      const footnote = /\[\^([^\]\n]+)\]/g;
      while ((match = footnote.exec(line.text)) !== null) {
        const start = line.from + match.index;
        if (insideInlineCode(start + 1)
            || (definition && match.index === 0)) {
          continue;
        }
        ranges.push(
          Decoration.replace({
            widget: new FootnoteReferenceWidget(match[1])
          }).range(start, start + match[0].length));
      }
      if (definition) {
        ranges.push(
          Decoration.line({
            class: "cm-lp-footnote-definition"
          }).range(line.from),
          Decoration.replace({
            widget: new FootnoteReferenceWidget(definition[1])
          }).range(
            line.from,
            line.from + definition[0].length));
      }
    }
    if (line.number >= last.number) {
      break;
    }
  }

  return Decoration.set(ranges, true);
}

const livePreview = ViewPlugin.fromClass(
  class {
    constructor(editorView) {
      this.decorations = buildLiveDecorations(editorView);
    }

    update(update) {
      if (update.docChanged
          || update.viewportChanged
          || update.selectionSet
          || update.transactions.some(
            transaction => transaction.effects.some(
              effect => effect.is(refreshLivePreview)))) {
        this.decorations = buildLiveDecorations(update.view);
      }
    }
  },
  {
    decorations: value => value.decorations
  }
);

function headingLevel(name) {
  const match = name.match(/^ATXHeading([1-6])$/);
  return match ? Number(match[1]) : 0;
}

const markdownFoldService = foldService.of(
  (state, lineStart) => {
    const line = state.doc.lineAt(lineStart);
    const heading = line.text.match(/^(#{1,6})\s+/);
    if (heading) {
      const level = heading[1].length;
      let destination = null;
      syntaxTree(state).iterate({
        enter(node) {
          const nextLevel = headingLevel(node.name);
          if (nextLevel > 0 && node.from > line.to
              && nextLevel <= level) {
            destination = state.doc.lineAt(node.from);
            return false;
          }
          return undefined;
        }
      });
      return destination
        ? { from: line.to, to: destination.from }
        : null;
    }

    let node = syntaxTree(state).resolveInner(line.from, 1);
    while (node) {
      if (node.name === "FencedCode") {
        const firstLine = state.doc.lineAt(node.from);
        const lastLine = state.doc.lineAt(node.to);
        if (firstLine.from === line.from
            && lastLine.number > firstLine.number) {
          return { from: firstLine.to, to: lastLine.from };
        }
      }
      node = node.parent;
    }
    return null;
  });

const markdownHighlightStyle = HighlightStyle.define([
  { tag: tags.monospace, class: "cm-lp-token-code" },
  { tag: tags.link, class: "cm-lp-link" },
  { tag: tags.url, class: "cm-lp-url" },
  { tag: tags.processingInstruction, class: "cm-lp-token-meta" },
  { tag: tags.contentSeparator, class: "cm-lp-token-muted" }
]);

function themeExtension(dark) {
  return EditorView.theme({
    "&": {
      height: "100%",
      backgroundColor: "var(--lp-background)",
      color: "var(--lp-text)"
    },
    ".cm-scroller": {
      fontFamily: "var(--lp-sans)",
      lineHeight: "1.7",
      overflow: "auto"
    },
    ".cm-content": {
      maxWidth: "1040px",
      width: "100%",
      margin: "0 auto",
      padding: "28px 42px 64px",
      caretColor: "var(--lp-accent)"
    },
    ".cm-line": {
      padding: "0 4px"
    },
    ".cm-activeLine": {
      backgroundColor: "rgba(127, 180, 255, .09)"
    },
    ".cm-selectionBackground, ::selection": {
      backgroundColor: "var(--lp-selection) !important"
    },
    ".cm-cursor": {
      borderLeftColor: "var(--lp-accent)"
    },
    ".cm-gutters": {
      backgroundColor: "var(--lp-gutter)",
      color: "var(--lp-muted)",
      border: "none"
    },
    ".cm-panels": {
      backgroundColor: "var(--lp-surface)",
      color: "var(--lp-text)"
    },
    ".cm-tooltip": {
      backgroundColor: "var(--lp-surface)",
      color: "var(--lp-text)",
      border: "1px solid var(--lp-border)"
    }
  }, { dark });
}

function formatWrap(view, before, after, placeholder) {
  const changes = [];
  for (const range of view.state.selection.ranges) {
    const source = view.state.sliceDoc(range.from, range.to);
    const outerFrom = range.from - before.length;
    const outerTo = range.to + after.length;
    if (outerFrom >= 0
        && view.state.sliceDoc(outerFrom, range.from) === before
        && view.state.sliceDoc(range.to, outerTo) === after) {
      changes.push({
        from: outerFrom,
        to: outerTo,
        insert: source
      });
      continue;
    }
    if (source.startsWith(before)
        && source.endsWith(after)
        && source.length >= before.length + after.length) {
      changes.push({
        from: range.from,
        to: range.to,
        insert: source.slice(
          before.length, source.length - after.length)
      });
      continue;
    }
    const selected = source || placeholder;
    changes.push({
      from: range.from,
      to: range.to,
      insert: before + selected + after
    });
  }
  view.dispatch({ changes, userEvent: "input.format" });
  view.focus();
}

function formatLink(view, address) {
  const url = address || "https://";
  const changes = [];
  for (const range of view.state.selection.ranges) {
    const selected = view.state.sliceDoc(range.from, range.to)
      || "链接文本";
    changes.push({
      from: range.from,
      to: range.to,
      insert: "[" + selected + "](" + url + ")"
    });
  }
  view.dispatch({ changes, userEvent: "input.format" });
  view.focus();
}

function selectedLineNumbers(view) {
  const lines = new Set();
  for (const range of view.state.selection.ranges) {
    const start = view.state.doc.lineAt(range.from).number;
    let end = view.state.doc.lineAt(range.to).number;
    if (range.to > range.from
        && range.to === view.state.doc.lineAt(range.to).from
        && end > start) {
      --end;
    }
    for (let number = start; number <= end; ++number) {
      lines.add(number);
    }
  }
  return Array.from(lines).sort((left, right) => left - right);
}

function updateSelectedLines(view, transform) {
  const changes = [];
  selectedLineNumbers(view).forEach((number, index) => {
    const line = view.state.doc.line(number);
    const updated = transform(line.text, index);
    if (updated !== line.text) {
      changes.push({
        from: line.from,
        to: line.to,
        insert: updated
      });
    }
  });
  if (!changes.length) {
    view.focus();
    return;
  }
  view.dispatch({ changes, userEvent: "input.format" });
  view.focus();
}

function applyHeading(view, requestedLevel) {
  const level = Math.max(1, Math.min(6, Number(requestedLevel) || 1));
  updateSelectedLines(view, text => {
    const marker = text.match(/^#{1,6}\s+/);
    const body = text.replace(/^#{1,6}\s+/, "");
    return marker && marker[0].trim().length === level
      ? body : "#".repeat(level) + " " + body;
  });
}

function applyQuote(view) {
  updateSelectedLines(view, text => text.startsWith("> ")
    ? text.slice(2) : "> " + text);
}

function applyBulletList(view) {
  updateSelectedLines(view, text => {
    const task = text.match(/^([-+*])\s+\[[ xX]\]\s+(.*)$/);
    if (task) {
      return task[1] + " " + task[2];
    }
    if (/^[-+*]\s+/.test(text)) {
      return text.replace(/^[-+*]\s+/, "");
    }
    const body = text.replace(/^(?:#{1,6}\s+|>\s*|\d+[.)]\s+)/, "");
    return "- " + body;
  });
}

function applyTaskList(view) {
  updateSelectedLines(view, text => {
    const task = text.match(/^([-+*])\s+\[[ xX]\]\s+(.*)$/);
    if (task) {
      return task[1] + " " + task[2];
    }
    const bullet = text.match(/^([-+*])\s+(.*)$/);
    if (bullet) {
      return bullet[1] + " [ ] " + bullet[2];
    }
    const body = text.replace(/^(?:#{1,6}\s+|>\s*|\d+[.)]\s+)/, "");
    return "- [ ] " + body;
  });
}

function applyOrderedList(view) {
  updateSelectedLines(view, (text, index) => {
    const body = text.replace(
      /^(?:#{1,6}\s+|>\s*|[-+*]\s+(?:\[[ xX]\]\s+)?)/, "");
    return (index + 1) + ". " + body;
  });
}

function insertBlock(
  view, block, rangeOverride, cursorOffset, selectionLength) {
  const range = rangeOverride || view.state.selection.main;
  const before = view.state.sliceDoc(0, range.from);
  const after = view.state.sliceDoc(range.to);
  const prefix = before.length === 0
    ? "" : (before.endsWith("\n\n")
      ? "" : (before.endsWith("\n") ? "\n" : "\n\n"));
  const suffix = after.length === 0
    ? "" : (after.startsWith("\n\n")
      ? "" : (after.startsWith("\n") ? "\n" : "\n\n"));
  const anchor = range.from + prefix.length
    + Math.max(0, Math.min(block.length, cursorOffset || 0));
  const head = anchor + Math.max(
    0, Math.min(block.length - (anchor - range.from - prefix.length),
      selectionLength || 0));
  view.dispatch({
    changes: {
      from: range.from,
      to: range.to,
      insert: prefix + block + suffix
    },
    selection: { anchor, head },
    userEvent: "input.format"
  });
  view.focus();
}

function formatCodeBlock(view) {
  const range = view.state.selection.main;
  const selected = view.state.sliceDoc(range.from, range.to);
  const block = "```cpp\n" + selected + "\n```";
  insertBlock(view, block, range, 7, selected.length);
}

function insertWikiLink(view, targetValue) {
  const target = String(targetValue || "").trim();
  if (!target) {
    return;
  }
  const range = view.state.selection.main;
  const selected = view.state.sliceDoc(range.from, range.to).trim();
  let body = target;
  if (selected && selected !== target && !target.includes("|")) {
    body += "|" + selected;
  }
  const insertion = "[[" + body + "]]";
  view.dispatch({
    changes: {
      from: range.from,
      to: range.to,
      insert: insertion
    },
    selection: { anchor: range.from + 2 + target.length },
    userEvent: "input.format"
  });
  view.focus();
}

function insertImage(view, markdown) {
  if (!markdown) {
    return;
  }
  const value = String(markdown);
  insertBlock(view, value, null, value.length);
}

const defaultTableMarkdown =
  "| 列 1 | 列 2 | 列 3 |\n"
  + "| --- | --- | --- |\n"
  + "| 内容 | 内容 | 内容 |\n"
  + "| 内容 | 内容 | 内容 |";

const markdownFormatKeymap = [
  {
    key: "Mod-b",
    run: editorView => {
      if (requestHostCommand("bold")) {
        return true;
      }
      formatWrap(editorView, "**", "**", "粗体");
      return true;
    }
  },
  {
    key: "Mod-i",
    run: editorView => {
      if (requestHostCommand("italic")) {
        return true;
      }
      formatWrap(editorView, "*", "*", "斜体");
      return true;
    }
  },
  {
    key: "Mod-Shift-x",
    run: editorView => {
      if (requestHostCommand("strike")) {
        return true;
      }
      formatWrap(editorView, "~~", "~~", "删除线");
      return true;
    }
  },
  {
    key: "Mod-e",
    run: editorView => {
      if (requestHostCommand("inlineCode")) {
        return true;
      }
      formatWrap(editorView, "`", "`", "代码");
      return true;
    }
  },
  {
    key: "Mod-k",
    run: editorView => {
      if (requestHostCommand("link")) {
        return true;
      }
      formatLink(editorView);
      return true;
    }
  },
  {
    key: "Mod-Alt-k",
    run: () => requestHostCommand("wikiLink")
  },
  {
    key: "Mod-Shift-i",
    run: () => requestHostCommand("image")
  },
  {
    key: "Mod-Alt-h",
    run: () => requestHostCommand("highlight")
  }
];

function createState(content) {
  return EditorState.create({
    doc: content || "",
    extensions: [
      history(),
      drawSelection(),
      highlightActiveLine(),
      highlightSelectionMatches(),
      markdown({
        base: markdownLanguage,
        extensions: [GFM]
      }),
      syntaxHighlighting(markdownHighlightStyle),
      foldGutter(),
      markdownFoldService,
      livePreview,
      EditorView.lineWrapping,
      keymap.of([
        ...markdownFormatKeymap,
        indentWithTab,
        ...defaultKeymap,
        ...historyKeymap,
        ...searchKeymap
      ]),
      EditorView.updateListener.of(update => {
        if (update.docChanged && !programmaticChange) {
          window.clearTimeout(changeTimer);
          const length = view.state.doc.length;
          const delay = length > 250000 ? 300 : (length > 100000 ? 120 : 60);
          changeTimer = window.setTimeout(() => {
            if (bridge && bridge.contentChanged) {
              bridge.contentChanged(
                currentStateId || "",
                view.state.doc.toString());
            }
          }, delay);
          notifyHistoryState();
        }
        if (update.selectionSet && bridge && bridge.cursorChanged) {
          const head = update.state.selection.main.head;
          const line = update.state.doc.lineAt(head);
          bridge.cursorChanged(
            line.number,
            head - line.from + 1);
        }
        if (update.selectionSet || update.docChanged) {
          notifySelectionState();
        }
      }),
      themeCompartment.of(themeExtension(darkTheme))
    ]
  });
}

function sendImageFile(file) {
  if (!file || !file.type || !file.type.startsWith("image/")
      || !bridge || !bridge.pasteImage) {
    return false;
  }
  const reader = new FileReader();
  reader.addEventListener("load", () => {
    const result = String(reader.result || "");
    const separator = result.indexOf(",");
    if (separator >= 0) {
      bridge.pasteImage(file.type, result.slice(separator + 1));
    }
  });
  reader.readAsDataURL(file);
  return true;
}

function clipboardImageFiles(clipboard) {
  if (!clipboard) {
    return [];
  }
  const files = Array.from(clipboard.files || []);
  if (files.length) {
    return files;
  }
  return Array.from(clipboard.items || []).map(item => {
    return item.kind === "file" ? item.getAsFile() : null;
  }).filter(Boolean);
}

function createEditor(content) {
  const parent = document.getElementById("editor");
  if (view) {
    return view;
  }
  view = new EditorView({
    parent,
    state: createState(content)
  });
  view.dom.addEventListener("mousedown", event => {
    if (!event.ctrlKey && !event.metaKey) {
      return;
    }
    const link = event.target.closest
      ? event.target.closest(".cm-lp-wiki-link") : null;
    if (!link || !bridge
        || typeof bridge.openWikiLink !== "function") {
      const documentLink = event.target.closest
        ? event.target.closest(".cm-lp-document-link") : null;
      if (documentLink && bridge
          && typeof bridge.openDocumentLink === "function") {
        event.preventDefault();
        event.stopPropagation();
        bridge.openDocumentLink(
          documentLink.dataset.documentTarget || "");
      }
      return;
    }
    event.preventDefault();
    event.stopPropagation();
    bridge.openWikiLink(link.dataset.wikiTarget || "");
  });
  view.dom.addEventListener("paste", event => {
    const file = clipboardImageFiles(event.clipboardData)
      .find(item => item.type.startsWith("image/"));
    if (sendImageFile(file)) {
      event.preventDefault();
      event.stopPropagation();
    }
  });
  view.dom.addEventListener("dragover", event => {
    const files = Array.from(
      (event.dataTransfer && event.dataTransfer.files) || []);
    if (files.some(file => file.type.startsWith("image/"))) {
      event.preventDefault();
    }
  });
  view.dom.addEventListener("drop", event => {
    const files = Array.from(
      (event.dataTransfer && event.dataTransfer.files) || []);
    const file = files.find(item => item.type.startsWith("image/"));
    if (sendImageFile(file)) {
      event.preventDefault();
      event.stopPropagation();
    }
  });
  return view;
}

function connectBridge() {
  if (bridge || bridgeConnecting
      || !window.QWebChannel
      || !window.qt
      || !window.qt.webChannelTransport) {
    return;
  }
  bridgeConnecting = true;
  new window.QWebChannel(
    window.qt.webChannelTransport,
    channel => {
      bridgeConnecting = false;
      bridge = channel.objects.nebulaLiveEditor;
      if (bridge && bridge.editorReady) {
        bridge.editorReady();
      }
    });
}

export function create(options) {
  darkTheme = Boolean(options && options.darkTheme);
  initializeMermaid();
  createEditor(options ? options.content : "");
  connectBridge();
  return true;
}

export function setContent(stateId, content, baseUrl) {
  if (!view) {
    createEditor(content);
    currentStateId = stateId;
    editorStates.set(stateId, view.state);
    currentBaseUrl = baseUrl || "";
    notifyHistoryState();
    notifySelectionState();
    return;
  }
  if (currentStateId !== null) {
    editorStates.set(currentStateId, view.state);
    scrollPositions.set(
      currentStateId, view.scrollDOM.scrollTop);
  }
  currentBaseUrl = baseUrl || "";
  let nextState = editorStates.get(stateId);
  if (!nextState || nextState.doc.toString() !== content) {
    nextState = createState(content);
  }
  const scrollTop = scrollPositions.get(stateId) || 0;
  currentStateId = stateId;
  editorStates.set(stateId, nextState);
  if (view.state === nextState) {
    view.dispatch({ effects: refreshLivePreview.of(null) });
    notifyHistoryState();
    notifySelectionState();
    return;
  }
  programmaticChange = true;
  view.setState(nextState);
  programmaticChange = false;
  view.dispatch({
    effects: themeCompartment.reconfigure(themeExtension(darkTheme))
  });
  window.requestAnimationFrame(() => {
    view.scrollDOM.scrollTop = scrollTop;
  });
  notifyHistoryState();
  notifySelectionState();
}

export function getContent() {
  return view ? view.state.doc.toString() : "";
}

export function flush() {
  window.clearTimeout(changeTimer);
  if (view && bridge && bridge.contentChanged) {
    bridge.contentChanged(
      currentStateId || "",
      view.state.doc.toString());
  }
}

export function removeState(stateId) {
  if (stateId === currentStateId) {
    return;
  }
  editorStates.delete(stateId);
  scrollPositions.delete(stateId);
}

export function setTheme(theme) {
  if (!theme) {
    return;
  }
  darkTheme = Boolean(theme.darkTheme);
  const root = document.documentElement;
  root.style.setProperty("--lp-background", theme.background || "#111820");
  root.style.setProperty("--lp-surface", theme.surface || "#181d24");
  root.style.setProperty("--lp-gutter", theme.surface || "#181d24");
  root.style.setProperty("--lp-text", theme.text || "#e8edf5");
  root.style.setProperty("--lp-muted", theme.muted || "#9aa7b8");
  root.style.setProperty("--lp-accent", theme.accent || "#84b4ff");
  root.style.setProperty("--lp-selection", theme.selection || "#29445f");
  root.style.setProperty("--lp-border", theme.border || "#344052");
  root.style.setProperty("--lp-code", theme.codeSurface || "#111827");
  root.style.setProperty("--lp-code-text", theme.codeText || "#d19a66");
  root.style.setProperty("--lp-sans", theme.sansFamily || "Microsoft YaHei UI");
  root.style.setProperty("--lp-mono", theme.monoFamily || "Consolas");
  root.style.setProperty("--lp-body-size", theme.bodySize || "15px");
  if (view) {
    view.dispatch({
      effects: [
        themeCompartment.reconfigure(themeExtension(darkTheme)),
        refreshLivePreview.of(null)
      ]
    });
  }
  initializeMermaid();
}

export function applyCommand(command, argument) {
  if (!view) {
    return;
  }
  switch (command) {
  case "undo":
    undo(view);
    view.focus();
    break;
  case "redo":
    redo(view);
    view.focus();
    break;
  case "bold":
    formatWrap(view, "**", "**", "粗体");
    break;
  case "italic":
    formatWrap(view, "*", "*", "斜体");
    break;
  case "strike":
    formatWrap(view, "~~", "~~", "删除线");
    break;
  case "inlineCode":
    formatWrap(view, "`", "`", "代码");
    break;
  case "highlight":
    formatWrap(view, "==", "==", "高亮文字");
    break;
  case "link":
    formatLink(view, argument);
    break;
  case "wikiLink":
    insertWikiLink(view, argument);
    break;
  case "image":
    insertImage(view, argument);
    break;
  case "heading":
    applyHeading(view, argument);
    break;
  case "quote":
    applyQuote(view);
    break;
  case "bulletList":
    applyBulletList(view);
    break;
  case "orderedList":
    applyOrderedList(view);
    break;
  case "taskList":
    applyTaskList(view);
    break;
  case "codeBlock":
    formatCodeBlock(view);
    break;
  case "table":
    insertBlock(
      view, defaultTableMarkdown, null,
      defaultTableMarkdown.length);
    break;
  case "horizontalRule":
    insertBlock(view, "---", null, 3);
    break;
  default:
    break;
  }
}

export function focus() {
  if (view) {
    view.focus();
  }
}

export function scrollToLine(line) {
  if (!view) {
    return false;
  }
  const number = Math.max(
    1, Math.min(view.state.doc.lines, Number(line) || 1));
  const position = view.state.doc.line(number).from;
  view.dispatch({
    effects: EditorView.scrollIntoView(position, {
      y: "center"
    })
  });
  view.focus();
  return true;
}

export function ready() {
  return Boolean(view);
}
