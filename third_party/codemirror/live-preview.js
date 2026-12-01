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
  indentWithTab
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

function updateStatus(text) {
  const status = document.getElementById("live-status");
  if (status) {
    status.textContent = text;
  }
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

class InlineImageWidget extends WidgetType {
  constructor(url, title) {
    super();
    this.url = url;
    this.title = title;
  }

  eq(other) {
    return other.url === this.url && other.title === this.title;
  }

  toDOM() {
    const wrapper = document.createElement("span");
    wrapper.className = "cm-lp-image-widget";
    const image = document.createElement("img");
    try {
      image.src = new URL(this.url, currentBaseUrl).href;
    } catch {
      image.src = this.url;
    }
    image.alt = this.title;
    image.loading = "lazy";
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

class MarkdownTableWidget extends WidgetType {
  constructor(source) {
    super();
    this.source = source;
  }

  eq(other) {
    return other.source === this.source;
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
      element.textContent = cell;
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
        element.textContent = cell;
        element.style.textAlign = alignments[index] || "left";
        row.appendChild(element);
      });
      tbody.appendChild(row);
    });
    table.appendChild(tbody);
    wrapper.appendChild(table);
    return wrapper;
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
      /^!\[([^\]]*)\]\(([^)\s]+)(?:\s+"([^"]*)")?\)$/);
    if (renderImageWidgets
        && image && !activeLines.has(line.from)) {
      addBlockWidget(
        line, line,
        new InlineImageWidget(image[2], image[3] || image[1]));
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
    const mermaidFence = trimmed.match(/^(```+|~~~+)mermaid\s*$/i);
    if (renderMermaidWidgets
        && mermaidFence && !activeLines.has(line.from)) {
      let endLine = line;
      const source = [];
      const marker = mermaidFence[1].charAt(0);
      while (endLine.number < state.doc.lines) {
        endLine = state.doc.line(endLine.number + 1);
        if (endLine.text.trim().startsWith(marker.repeat(3))) {
          addBlockWidget(
            line, endLine,
            new MermaidBlockWidget(source.join("\n")));
          break;
        }
        source.push(endLine.text);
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
      if (renderTableWidgets && node.name === "Table"
          && !rangeIsActive(
              state.doc.lineAt(node.from).from,
              state.doc.lineAt(node.to).to)) {
        const firstTableLine = state.doc.lineAt(node.from);
        const lastTableLine = state.doc.lineAt(node.to);
        addBlockWidget(
          firstTableLine,
          lastTableLine,
          new MarkdownTableWidget(
            state.sliceDoc(
              firstTableLine.from, lastTableLine.to)));
        return false;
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
    const selected = view.state.sliceDoc(range.from, range.to)
      || placeholder;
    changes.push({
      from: range.from,
      to: range.to,
      insert: before + selected + after
    });
  }
  view.dispatch({ changes, userEvent: "input.format" });
  view.focus();
}

function formatLink(view) {
  const changes = [];
  for (const range of view.state.selection.ranges) {
    const selected = view.state.sliceDoc(range.from, range.to)
      || "链接文本";
    changes.push({
      from: range.from,
      to: range.to,
      insert: "[" + selected + "](https://)"
    });
  }
  view.dispatch({ changes, userEvent: "input.format" });
  view.focus();
}

function prefixSelectedLines(view, prefix) {
  const changes = [];
  const lines = new Set();
  for (const range of view.state.selection.ranges) {
    const start = view.state.doc.lineAt(range.from).number;
    const end = view.state.doc.lineAt(range.to).number;
    for (let number = start; number <= end; ++number) {
      lines.add(number);
    }
  }
  for (const number of lines) {
    const line = view.state.doc.line(number);
    changes.push({ from: line.from, insert: prefix });
  }
  view.dispatch({ changes, userEvent: "input.format" });
  view.focus();
}

const markdownFormatKeymap = [
  {
    key: "Mod-b",
    run: editorView => {
      formatWrap(editorView, "**", "**", "粗体");
      return true;
    }
  },
  {
    key: "Mod-i",
    run: editorView => {
      formatWrap(editorView, "*", "*", "斜体");
      return true;
    }
  },
  {
    key: "Mod-Shift-x",
    run: editorView => {
      formatWrap(editorView, "~~", "~~", "删除线");
      return true;
    }
  },
  {
    key: "Mod-e",
    run: editorView => {
      formatWrap(editorView, "`", "`", "代码");
      return true;
    }
  },
  {
    key: "Mod-k",
    run: editorView => {
      formatLink(editorView);
      return true;
    }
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
          changeTimer = window.setTimeout(() => {
            if (bridge && bridge.contentChanged) {
              bridge.contentChanged(
                currentStateId || "",
                view.state.doc.toString());
            }
          }, 60);
        }
        if (update.selectionSet && bridge && bridge.cursorChanged) {
          const head = update.state.selection.main.head;
          const line = update.state.doc.lineAt(head);
          bridge.cursorChanged(
            line.number,
            head - line.from + 1);
        }
      }),
      themeCompartment.of(themeExtension(darkTheme))
    ]
  });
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
      updateStatus("实时预览编辑 · WebChannel 已连接");
      if (bridge && bridge.editorReady) {
        bridge.editorReady();
      }
    });
}

export function create(options) {
  darkTheme = Boolean(options && options.darkTheme);
  initializeMermaid();
  const editor = createEditor(options ? options.content : "");
  updateStatus("实时预览编辑 · 编辑器已初始化");
  connectBridge();
  document.querySelectorAll("[data-live-command]").forEach(button => {
    button.addEventListener("click", () => {
      applyCommand(
        button.dataset.liveCommand,
        Number(button.dataset.heading || 0));
    });
  });
  return true;
}

export function setContent(stateId, content, baseUrl) {
  updateStatus("实时预览编辑 · 正在载入文档");
  if (!view) {
    createEditor(content);
    currentStateId = stateId;
    editorStates.set(stateId, view.state);
    currentBaseUrl = baseUrl || "";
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
    updateStatus("实时预览编辑 · 已载入 " + content.length + " 字符");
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
  updateStatus("实时预览编辑 · 已载入 " + content.length + " 字符");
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
  case "link":
    formatLink(view);
    break;
  case "heading":
    prefixSelectedLines(view, "#".repeat(argument || 1) + " ");
    break;
  case "quote":
    prefixSelectedLines(view, "> ");
    break;
  case "bulletList":
    prefixSelectedLines(view, "- ");
    break;
  case "taskList":
    prefixSelectedLines(view, "- [ ] ");
    break;
  case "codeBlock":
    formatWrap(view, "\n```\n", "\n```\n", "代码");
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

export function ready() {
  return Boolean(view);
}
