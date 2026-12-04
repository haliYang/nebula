import { parse as parseToml, stringify as stringifyToml } from "smol-toml";
import { parse as parseYaml, stringify as stringifyYaml } from "yaml";
import {
  initializeHost,
  readHostedDocumentText,
} from "../../shared/host-document.js";
import "./style.css";

const source = document.getElementById("source");
const format = document.getElementById("format");
const tree = document.getElementById("tree");
const status = document.getElementById("status");
const typeLabel = document.getElementById("typeLabel");
const STORAGE_FILE = "structured-editor.json";

let bridge = null;
let hostDocument = null;
let data = null;
let resolvedFormat = "json";
let replacementRange = null;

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

function detectFormat(text, name = "") {
  if (format.value !== "auto") return format.value;
  const extension = name.split(".").pop()?.toLowerCase();
  if (extension === "yaml" || extension === "yml") return "yaml";
  if (extension === "toml") return "toml";
  if (extension === "json") return "json";
  const trimmed = text.trim();
  if (trimmed.startsWith("{") || trimmed.startsWith("[")) {
    return "json";
  }
  if (/^\s*(?:\[[^\]]+\]|[A-Za-z0-9_.-]+)\s*=/m.test(trimmed)) {
    return "toml";
  }
  return "yaml";
}

function parseSource() {
  try {
    resolvedFormat = detectFormat(
      source.value, bridge?.documentName || "");
    data = resolvedFormat === "json"
      ? JSON.parse(source.value)
      : (resolvedFormat === "yaml"
        ? parseYaml(source.value)
        : parseToml(source.value));
    typeLabel.textContent = resolvedFormat.toUpperCase();
    renderTree();
    setStatus(`${resolvedFormat.toUpperCase()} 解析成功`);
    bridge?.writeStorage(
      STORAGE_FILE,
      base64Utf8(JSON.stringify({
        source: source.value,
        format: resolvedFormat,
      })));
  } catch (error) {
    setStatus(error.message || String(error), true);
  }
}

function serialize() {
  if (resolvedFormat === "json") {
    return JSON.stringify(data, null, 2);
  }
  if (resolvedFormat === "yaml") {
    return stringifyYaml(data);
  }
  return stringifyToml(data);
}

function updateSource() {
  source.value = serialize();
}

function primitiveEditor(value, onChange) {
  if (typeof value === "boolean") {
    const input = document.createElement("input");
    input.type = "checkbox";
    input.checked = value;
    input.addEventListener("change", () => {
      onChange(input.checked);
      updateSource();
    });
    return input;
  }
  const input = document.createElement("input");
  input.type = typeof value === "number" ? "number" : "text";
  input.value = value === null ? "" : String(value);
  input.placeholder = value === null ? "null" : "";
  input.addEventListener("input", () => {
    let next = input.value;
    if (typeof value === "number") {
      next = Number(input.value);
    } else if (value === null && input.value === "") {
      next = null;
    }
    onChange(next);
    updateSource();
  });
  return input;
}

function renderNode(value, label, onChange, depth = 0) {
  const row = document.createElement("div");
  row.className = "node";
  row.style.setProperty("--depth", String(depth));
  const key = document.createElement("span");
  key.className = "key";
  key.textContent = label;
  row.appendChild(key);
  if (value !== null && typeof value === "object") {
    const details = document.createElement("details");
    details.open = depth < 2;
    const summary = document.createElement("summary");
    summary.textContent = Array.isArray(value)
      ? `数组 · ${value.length} 项`
      : `对象 · ${Object.keys(value).length} 项`;
    details.appendChild(summary);
    const children = document.createElement("div");
    children.className = "children";
    const entries = Array.isArray(value)
      ? value.map((item, index) => [String(index), item])
      : Object.entries(value);
    for (const [childKey, childValue] of entries) {
      children.appendChild(renderNode(
        childValue,
        childKey,
        next => {
          if (Array.isArray(value)) {
            value[Number(childKey)] = next;
          } else {
            value[childKey] = next;
          }
        },
        depth + 1));
    }
    details.appendChild(children);
    row.appendChild(details);
  } else {
    row.appendChild(primitiveEditor(value, onChange));
  }
  return row;
}

function renderTree() {
  tree.innerHTML = "";
  tree.appendChild(renderNode(
    data, "root", next => { data = next; }));
}

function saveDraft() {
  if (!bridge) return;
  bridge.writeStorage(
    STORAGE_FILE,
    base64Utf8(JSON.stringify({
      source: source.value,
      format: resolvedFormat,
    })));
}

function restoreDraft() {
  if (!bridge) return;
  const requestId = `structured-${Date.now()}`;
  const handler = (id, base64, error) => {
    if (id !== requestId) return;
    bridge.storageReadFinished.disconnect(handler);
    if (error || !base64 || hostDocument) return;
    try {
      const value = JSON.parse(utf8Base64(base64));
      if (typeof value.source === "string") {
        source.value = value.source;
        if (["json", "yaml", "toml"].includes(value.format)) {
          format.value = value.format;
        }
        parseSource();
      }
    } catch {
      // Ignore invalid drafts.
    }
  };
  bridge.storageReadFinished.connect(handler);
  bridge.readStorage(requestId, STORAGE_FILE);
}

async function loadHostedDocument() {
  if (!bridge?.documentUrl || Number(bridge.documentSize) <= 0) return;
  try {
    hostDocument = await readHostedDocumentText(bridge);
    if (!hostDocument) return;
    const name = bridge.documentName || "";
    const extension = name.split(".").pop()?.toLowerCase();
    if (["json", "yaml", "yml", "toml"].includes(extension)) {
      source.value = hostDocument;
      format.value =
        extension === "yml" ? "yaml"
          : (extension === "json" ? "json"
            : (extension === "yaml" ? "yaml" : "toml"));
      replacementRange = null;
    } else {
      const anchor = Number(
        bridge.documentSelectionStart >= 0
          ? bridge.documentSelectionStart
          : bridge.documentAnchorPosition);
      const regex = /```(json|yaml|yml|toml)[^\n]*\n([\s\S]*?)```/gi;
      const blocks = [];
      let match = null;
      while ((match = regex.exec(hostDocument))) {
        blocks.push({
          match,
          index: match.index,
          end: match.index + match[0].length,
        });
      }
      let selected = blocks.find(item =>
        anchor >= 0 && anchor >= item.index && anchor <= item.end);
      if (!selected && blocks.length) selected = blocks[0];
      if (!selected) throw new Error("当前文档没有 JSON/YAML/TOML 代码块");
      source.value = selected.match[2].trim();
      format.value =
        selected.match[1].toLowerCase() === "yml"
          ? "yaml"
          : selected.match[1].toLowerCase();
      replacementRange = {
        start: selected.index,
        end: selected.end,
        hash: await sha256(selected.match[0]),
      };
    }
    parseSource();
  } catch (error) {
    setStatus(error.message || String(error), true);
  }
}

document.getElementById("refresh").addEventListener("click", parseSource);
document.getElementById("copy").addEventListener("click", () => {
  bridge?.copyText(source.value);
  setStatus("结构化源码已复制");
});
document.getElementById("save").addEventListener("click", () => {
  if (!bridge) return;
  const extension =
    resolvedFormat === "yaml" ? "yaml" : resolvedFormat;
  bridge.saveFile(
    `structured-data.${extension}`,
    resolvedFormat === "json"
      ? "application/json"
      : "text/plain",
    base64Utf8(source.value));
  setStatus("已请求保存文件");
});
document.getElementById("replace").addEventListener("click", () => {
  if (!bridge || !replacementRange) {
    setStatus("当前内容不是 Markdown 代码块，无法原位替换", true);
    return;
  }
  bridge.replaceDocumentRange(
    replacementRange.start,
    replacementRange.end,
    replacementRange.hash,
    "```" + resolvedFormat + "\n" + source.value.trim() + "\n```");
  setStatus("已请求替换原代码块");
});
source.addEventListener("input", () => {
  window.clearTimeout(source.parseTimer);
  source.parseTimer = window.setTimeout(parseSource, 400);
});

source.value = `{
  "name": "Nebula",
  "plugins": ["Mermaid", "Office", "SQLite"]
}`;

initializeHost(host => {
  bridge = host;
  restoreDraft();
  loadHostedDocument();
});
parseSource();
