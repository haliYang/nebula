import mermaid from "mermaid";
import {
  initializeHost,
  readHostedDocumentText,
} from "../../shared/host-document.js";
import "./style.css";

const source = document.getElementById("source");
const preview = document.getElementById("preview");
const status = document.getElementById("status");
const selectionStatus =
  document.getElementById("selectionStatus");

const FENCE = /```mermaid[^\n]*\n([\s\S]*?)```/gi;
const STORAGE_FILE = "mermaid-studio.json";

let bridge = null;
let hostDocument = null;
let replacementRange = null;
let renderSerial = 0;

mermaid.initialize({
  startOnLoad: false,
  securityLevel: "strict",
  theme: window.matchMedia("(prefers-color-scheme: dark)").matches
    ? "dark"
    : "default",
});

function setStatus(message, error = false) {
  status.textContent = message;
  status.dataset.error = error ? "true" : "false";
}

function base64Utf8(text) {
  const bytes = new TextEncoder().encode(text);
  let binary = "";
  for (let offset = 0; offset < bytes.length; offset += 0x8000) {
    binary += String.fromCharCode(
      ...bytes.subarray(offset, offset + 0x8000));
  }
  return btoa(binary);
}

function utf8Base64(base64) {
  const binary = atob(base64);
  const bytes = new Uint8Array(binary.length);
  for (let index = 0; index < binary.length; index += 1) {
    bytes[index] = binary.charCodeAt(index);
  }
  return new TextDecoder().decode(bytes);
}

async function sha256(text) {
  const digest = await crypto.subtle.digest(
    "SHA-256", new TextEncoder().encode(text));
  return Array.from(new Uint8Array(digest))
    .map(value => value.toString(16).padStart(2, "0"))
    .join("");
}

function markdownBlock(code) {
  return "```mermaid\n" + code.trim() + "\n```";
}

async function saveDraft() {
  if (!bridge) return;
  bridge.writeStorage(
    STORAGE_FILE,
    base64Utf8(JSON.stringify({ source: source.value })));
}

function restoreDraft() {
  if (!bridge) return;
  const requestId = `mermaid-draft-${Date.now()}`;
  const handler = (id, base64, error) => {
    if (id !== requestId) return;
    bridge.storageReadFinished.disconnect(handler);
    if (error || !base64) return;
    try {
      const value = JSON.parse(utf8Base64(base64));
      if (typeof value.source === "string" && !hostDocument) {
        source.value = value.source;
        render();
      }
    } catch {
      // Ignore invalid draft data.
    }
  };
  bridge.storageReadFinished.connect(handler);
  bridge.readStorage(requestId, STORAGE_FILE);
}

async function loadHostedDocument() {
  if (!bridge?.documentUrl || Number(bridge.documentSize) <= 0) {
    return;
  }
  try {
    hostDocument = await readHostedDocumentText(bridge);
    if (!hostDocument) return;
    if ((bridge.documentName || "")
          .toLowerCase().endsWith(".mmd")) {
      source.value = hostDocument;
      selectionStatus.textContent = "已打开 Mermaid .mmd 文件";
      render();
      return;
    }
    const anchor = Number(
      bridge.documentSelectionStart >= 0
        ? bridge.documentSelectionStart
        : bridge.documentAnchorPosition);
    const matches = [];
    let match = null;
    FENCE.lastIndex = 0;
    while ((match = FENCE.exec(hostDocument))) {
      matches.push({
        match,
        index: match.index,
        end: match.index + match[0].length,
      });
    }
    let selected = matches.find(item =>
      anchor >= 0
      && anchor >= item.index
      && anchor <= item.end);
    if (!selected && anchor >= 0 && matches.length) {
      selected = matches.reduce((nearest, item) => {
        const distance = anchor < item.index
          ? item.index - anchor
          : anchor - item.end;
        if (!nearest || distance < nearest.distance) {
          return { item, distance };
        }
        return nearest;
      }, null).item;
    }
    if (!selected) selected = matches[0];
    if (selected) {
      const activeMatch = selected.match;
      source.value = activeMatch[1].trim();
      replacementRange = {
        start: selected.index,
        end: selected.end,
        block: activeMatch[0],
        hash: await sha256(activeMatch[0]),
      };
      selectionStatus.textContent =
        "已载入当前文档中的 Mermaid 图";
    } else {
      selectionStatus.textContent =
        "当前文档没有 Mermaid 围栏，可插入新图";
    }
    render();
  } catch (error) {
    setStatus(error.message || String(error), true);
  }
}

async function render() {
  const serial = ++renderSerial;
  const code = source.value.trim();
  if (!code) {
    preview.textContent = "输入 Mermaid 代码后显示预览";
    return;
  }
  try {
    const id = `nebula-mermaid-${Date.now()}-${serial}`;
    const result = await mermaid.render(id, code);
    if (serial !== renderSerial) return;
    preview.innerHTML = result.svg;
    setStatus("预览已更新");
    saveDraft();
  } catch (error) {
    setStatus(error.message || String(error), true);
  }
}

async function replaceCurrentBlock() {
  if (!bridge || !replacementRange) {
    setStatus("当前文档中没有可替换的 Mermaid 块", true);
    return;
  }
  const block = markdownBlock(source.value);
  bridge.replaceDocumentRange(
    replacementRange.start,
    replacementRange.end,
    replacementRange.hash,
    block);
  setStatus("已请求替换原 Mermaid 图");
}

document.getElementById("render")
  .addEventListener("click", render);
document.getElementById("copy").addEventListener("click", () => {
  if (bridge) {
    bridge.copyText(markdownBlock(source.value));
    setStatus("Mermaid Markdown 已复制");
  }
});
document.getElementById("insert").addEventListener("click", () => {
  if (bridge) {
    bridge.insertMarkdown(markdownBlock(source.value));
    setStatus("已请求插入 Markdown");
  }
});
document.getElementById("replace")
  .addEventListener("click", replaceCurrentBlock);
document.getElementById("export").addEventListener("click", () => {
  if (!bridge) return;
  const svg = preview.querySelector("svg");
  if (!svg) {
    setStatus("请先生成有效的 Mermaid 图", true);
    return;
  }
  bridge.saveFile(
    "mermaid-diagram.svg",
    "image/svg+xml",
    base64Utf8(new XMLSerializer().serializeToString(svg)));
  setStatus("已请求导出 SVG");
});

source.addEventListener("input", () => {
  window.clearTimeout(source.renderTimer);
  source.renderTimer = window.setTimeout(render, 350);
});

source.value = `flowchart LR
  A[Markdown] --> B[Mermaid Studio]
  B --> C[SVG / PNG]
  B --> D[插入文档]`;

initializeHost(host => {
  bridge = host;
  restoreDraft();
  loadHostedDocument();
});
render();
