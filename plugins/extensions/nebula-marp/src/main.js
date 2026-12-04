import { Marp } from "@marp-team/marp-core";
import {
  initializeHost,
  readHostedDocumentText,
} from "../../shared/host-document.js";
import "./style.css";

const source = document.getElementById("source");
const preview = document.getElementById("preview");
const status = document.getElementById("status");
const slideCount = document.getElementById("slideCount");
const marp = new Marp({ html: false });
const STORAGE_FILE = "marp-slides.json";

let bridge = null;
let hostDocument = null;
let renderedCss = "";
let renderedHtml = "";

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
  bridge?.writeStorage(
    STORAGE_FILE,
    base64Utf8(JSON.stringify({ source: source.value })));
}

function restoreDraft() {
  if (!bridge) return;
  const requestId = `marp-draft-${Date.now()}`;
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
    const result = marp.render(source.value);
    renderedHtml = Array.isArray(result.html)
      ? result.html.join("")
      : result.html;
    renderedCss = result.css;
    preview.innerHTML =
      `<style>${renderedCss}</style>${renderedHtml}`;
    slideCount.textContent =
      `${preview.querySelectorAll("section").length} 张幻灯片`;
    setStatus("幻灯片已更新");
    saveDraft();
  } catch (error) {
    setStatus(error.message || String(error), true);
  }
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
document.getElementById("export").addEventListener("click", () => {
  if (!bridge) return;
  const name = (bridge.documentName || "slides.md")
    .replace(/\.md$/i, "") + ".slides.html";
  const documentHtml =
    `<!doctype html><html><head><meta charset="utf-8">`
    + `<style>${renderedCss}</style></head><body>`
    + renderedHtml + `</body></html>`;
  bridge.saveFile(
    name,
    "text/html",
    base64Utf8(documentHtml));
  setStatus("已请求导出演示 HTML");
});
source.addEventListener("input", () => {
  window.clearTimeout(source.renderTimer);
  source.renderTimer = window.setTimeout(render, 350);
});

source.value = `---
marp: true
theme: default
paginate: true
---

# Nebula Slides

Markdown 驱动的演示文稿

---

## 插件能力

- Mermaid
- Markmap
- Office Preview
- SQLite Viewer`;

initializeHost(host => {
  bridge = host;
  restoreDraft();
  loadHostedDocument();
});
render();
