import { Transformer } from "markmap-lib";
import { Markmap } from "markmap-view";
import {
  initializeHost,
  readHostedDocumentText,
} from "../../shared/host-document.js";
import "./style.css";

const source = document.getElementById("source");
const status = document.getElementById("status");
const svg = document.getElementById("mindmap");
const transformer = new Transformer();
const STORAGE_FILE = "markmap.json";

let bridge = null;
let hostDocument = null;
let markmap = null;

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

function saveDraft() {
  if (!bridge) return;
  bridge.writeStorage(
    STORAGE_FILE,
    base64Utf8(JSON.stringify({ source: source.value })));
}

function restoreDraft() {
  if (!bridge) return;
  const requestId = `markmap-draft-${Date.now()}`;
  const handler = (id, base64, error) => {
    if (id !== requestId) return;
    bridge.storageReadFinished.disconnect(handler);
    if (error || !base64 || hostDocument) return;
    try {
      const value = JSON.parse(utf8Base64(base64));
      if (typeof value.source === "string") {
        source.value = value.source;
        render();
      }
    } catch {
      // Ignore invalid drafts.
    }
  };
  bridge.storageReadFinished.connect(handler);
  bridge.readStorage(requestId, STORAGE_FILE);
}

function render() {
  try {
    const { root } = transformer.transform(source.value);
    if (!markmap) {
      markmap = Markmap.create(svg, {
        autoFit: true,
        colorFreezeLevel: 2,
        duration: 250,
        maxWidth: 320,
        paddingX: 18,
      }, root);
    } else {
      markmap.setData(root);
      markmap.fit();
    }
    setStatus("思维导图已更新");
    saveDraft();
  } catch (error) {
    setStatus(error.message || String(error), true);
  }
}

function svgMarkup() {
  const clone = svg.cloneNode(true);
  clone.setAttribute("xmlns", "http://www.w3.org/2000/svg");
  return new XMLSerializer().serializeToString(clone);
}

async function loadHostedDocument() {
  if (!bridge?.documentUrl || Number(bridge.documentSize) <= 0) {
    return;
  }
  try {
    hostDocument = await readHostedDocumentText(bridge);
    if (hostDocument) {
      source.value = hostDocument;
      render();
    }
  } catch (error) {
    setStatus(error.message || String(error), true);
  }
}

document.getElementById("refresh").addEventListener("click", render);
document.getElementById("fit").addEventListener("click", () => {
  markmap?.fit();
});
document.getElementById("export").addEventListener("click", () => {
  if (!bridge) return;
  bridge.saveFile(
    "markmap.svg",
    "image/svg+xml",
    base64Utf8(svgMarkup()));
  setStatus("已请求导出 SVG");
});
document.getElementById("insert").addEventListener("click", () => {
  if (!bridge) return;
  bridge.insertMarkdown(
    `![Markmap](data:image/svg+xml;base64,${base64Utf8(svgMarkup())})`);
  setStatus("已请求插入 SVG 图片");
});
source.addEventListener("input", () => {
  window.clearTimeout(source.renderTimer);
  source.renderTimer = window.setTimeout(render, 350);
});

source.value = `# Markdown
## 编辑
### 源码
## 预览
## 插件
### Mermaid
### Excalidraw
### Markmap`;

initializeHost(host => {
  bridge = host;
  restoreDraft();
  loadHostedDocument();
});
render();
