import { renderAsync } from "docx-preview";
import readXlsxFile from "read-excel-file/browser";
import "./style.css";

const fileInput = document.getElementById("file");
const fileName = document.getElementById("fileName");
const status = document.getElementById("status");
const zoomInput = document.getElementById("zoom");
const zoomValue = document.getElementById("zoomValue");
const empty = document.getElementById("empty");
const docx = document.getElementById("docx");
const spreadsheet = document.getElementById("spreadsheet");
const sheetTable = document.getElementById("sheetTable");
const sheets = document.getElementById("sheets");
const moreRows = document.getElementById("moreRows");

const MAX_FILE_BYTES = 48 * 1024 * 1024;
const INITIAL_ROWS = 500;
const ROW_BATCH = 500;
const MAX_ROWS = 10000;
const MAX_COLUMNS = 500;

let zoom = 1;
let currentFile = null;
let workbook = null;
let sheetNames = [];
let sheetRows = new Map();
let currentSheet = "";
let loadedRows = [];
let visibleRows = INITIAL_ROWS;
let hostedLoadStarted = false;

function setStatus(message, error = false) {
  status.textContent = message;
  status.dataset.error = error ? "true" : "false";
}

function clearElement(element) {
  while (element.firstChild) {
    element.removeChild(element.firstChild);
  }
}

function showPage(page) {
  empty.classList.toggle("hidden", page !== "empty");
  docx.classList.toggle("hidden", page !== "docx");
  spreadsheet.classList.toggle("hidden", page !== "spreadsheet");
}

function formatSize(bytes) {
  return bytes >= 1024 * 1024
    ? `${(bytes / 1024 / 1024).toFixed(1)} MB`
    : `${(bytes / 1024).toFixed(1)} KB`;
}

function applyZoom() {
  zoom = Number(zoomInput.value) / 100;
  zoomValue.textContent = `${zoomInput.value}%`;
  docx.style.zoom = String(zoom);
  sheetTable.style.zoom = String(zoom);
}

function extensionOf(name) {
  return name.split(".").pop()?.toLowerCase() || "";
}

function base64ToBytes(base64) {
  const binary = atob(base64);
  const bytes = new Uint8Array(binary.length);
  for (let index = 0; index < binary.length; index += 1) {
    bytes[index] = binary.charCodeAt(index);
  }
  return bytes;
}

function requestChunk(bridge, requestId, offset) {
  return new Promise((resolve, reject) => {
    const handler = (
      responseId,
      base64Data,
      last,
      error) => {
      if (responseId !== requestId) return;
      bridge.documentChunkReady.disconnect(handler);
      if (error) {
        reject(new Error(error));
        return;
      }
      resolve({ data: base64ToBytes(base64Data), last });
    };
    bridge.documentChunkReady.connect(handler);
    bridge.requestDocumentChunk(
      requestId, offset, 1024 * 1024);
  });
}

async function loadFile(file) {
  if (!file) return;
  if (file.size > MAX_FILE_BYTES) {
    setStatus("文件超过 48 MB", true);
    return;
  }
  currentFile = file;
  fileName.textContent = file.name;
  document.title = `${file.name} · Office Preview`;
  const extension = extensionOf(file.name);
  setStatus(`正在读取 ${formatSize(file.size)}`);
  try {
    if (extension === "docx") {
      await renderWord(file);
    } else if (extension === "xlsx") {
      await loadWorkbook(file);
    } else if (extension === "csv") {
      await loadCsv(file);
    } else {
      throw new Error("仅支持 .docx、.xlsx 和 .csv");
    }
  } catch (error) {
    setStatus(error?.message || String(error), true);
    showPage("empty");
  }
}

async function renderWord(file) {
  showPage("docx");
  clearElement(docx);
  const data = await file.arrayBuffer();
  await renderAsync(data, docx, null, {
    className: "document",
    inWrapper: true,
    breakPages: true,
    ignoreWidth: false,
    ignoreHeight: false,
    renderHeaders: true,
    renderFooters: true,
    renderFootnotes: true,
    useBase64URL: true,
  });
  applyZoom();
  setStatus(`Word 只读预览 · ${formatSize(file.size)}`);
}

function displayCell(value) {
  if (value === null || value === undefined) return "";
  if (value instanceof Date) {
    return value.toLocaleString();
  }
  if (typeof value === "object") {
    if ("error" in value) return value.error;
    if ("formula" in value) {
      return value.result ?? value.formula;
    }
    if ("text" in value) return value.text;
    if ("richText" in value) {
      return value.richText.map(part => part.text).join("");
    }
  }
  return String(value);
}

function renderRows() {
  const maximum = Math.min(
    loadedRows.length,
    visibleRows,
    MAX_ROWS);
  const columnCount = Math.min(
    MAX_COLUMNS,
    loadedRows.reduce(
      (count, row) => Math.max(count, row.length),
      0));
  clearElement(sheetTable);
  const thead = document.createElement("thead");
  const header = document.createElement("tr");
  const corner = document.createElement("th");
  corner.className = "row-header";
  corner.textContent = "#";
  header.appendChild(corner);
  for (let column = 0; column < columnCount; column += 1) {
    const cell = document.createElement("th");
    cell.textContent = columnName(column);
    header.appendChild(cell);
  }
  thead.appendChild(header);
  sheetTable.appendChild(thead);

  const tbody = document.createElement("tbody");
  const fragment = document.createDocumentFragment();
  for (let rowIndex = 0; rowIndex < maximum; rowIndex += 1) {
    const row = loadedRows[rowIndex] || [];
    const tr = document.createElement("tr");
    const rowHeader = document.createElement("th");
    rowHeader.className = "row-header";
    rowHeader.textContent = String(rowIndex + 1);
    tr.appendChild(rowHeader);
    for (let column = 0; column < columnCount; column += 1) {
      const td = document.createElement("td");
      const value = displayCell(row[column]);
      td.textContent = value;
      td.title = value;
      tr.appendChild(td);
    }
    fragment.appendChild(tr);
  }
  tbody.appendChild(fragment);
  sheetTable.appendChild(tbody);
  moreRows.classList.toggle(
    "hidden",
    maximum >= loadedRows.length || maximum >= MAX_ROWS);
  applyZoom();
}

function columnName(index) {
  let value = "";
  let current = index + 1;
  while (current > 0) {
    const remainder = (current - 1) % 26;
    value = String.fromCharCode(65 + remainder) + value;
    current = Math.floor((current - 1) / 26);
  }
  return value;
}

async function activateSheet(name) {
  currentSheet = name;
  visibleRows = INITIAL_ROWS;
  setStatus(`正在读取工作表 ${name}…`);
  loadedRows = sheetRows.get(name) || [];
  for (const button of sheets.querySelectorAll("button")) {
    button.classList.toggle(
      "active", button.dataset.sheet === name);
  }
  renderRows();
  setStatus(
    `${name} · ${loadedRows.length} 行 · 只读`);
}

async function loadWorkbook(file) {
  showPage("spreadsheet");
  workbook = file;
  const parsedSheets = await readXlsxFile(file);
  sheetRows = new Map(
    parsedSheets.map(sheet => [sheet.sheet, sheet.data]));
  sheetNames = parsedSheets.map(sheet => sheet.sheet);
  if (!sheetNames.length) {
    throw new Error("工作簿中没有工作表");
  }
  clearElement(sheets);
  for (const name of sheetNames) {
    const button = document.createElement("button");
    button.textContent = name;
    button.dataset.sheet = name;
    button.addEventListener("click", () => {
      activateSheet(name).catch(error => {
        setStatus(error?.message || String(error), true);
      });
    });
    sheets.appendChild(button);
  }
  await activateSheet(sheetNames[0]);
}

function parseCsv(text) {
  const rows = [];
  let row = [];
  let value = "";
  let quoted = false;
  for (let index = 0; index < text.length; index += 1) {
    const character = text[index];
    if (quoted) {
      if (character === '"') {
        if (text[index + 1] === '"') {
          value += '"';
          index += 1;
        } else {
          quoted = false;
        }
      } else {
        value += character;
      }
    } else if (character === '"') {
      quoted = true;
    } else if (character === ",") {
      row.push(value);
      value = "";
    } else if (character === "\n") {
      row.push(value.replace(/\r$/, ""));
      rows.push(row);
      row = [];
      value = "";
    } else {
      value += character;
    }
  }
  if (value.length || row.length) {
    row.push(value.replace(/\r$/, ""));
    rows.push(row);
  }
  return rows;
}

async function loadCsv(file) {
  const text = await file.text();
  loadedRows = parseCsv(text);
  sheetNames = [];
  currentSheet = "CSV";
  clearElement(sheets);
  visibleRows = INITIAL_ROWS;
  showPage("spreadsheet");
  renderRows();
  setStatus(`CSV · ${loadedRows.length} 行 · 只读`);
}

async function loadHostedDocument() {
  const bridge = window.nebula;
  if (!bridge?.documentUrl || hostedLoadStarted) return;
  try {
    const size = Number(bridge.documentSize || 0);
    if (size <= 0) {
      return;
    }
    hostedLoadStarted = true;
    setStatus("正在读取 Nebula 关联文档…");
    if (size > MAX_FILE_BYTES) {
      throw new Error("关联文档超过 48 MB");
    }
    const chunks = [];
    let offset = 0;
    let requestIndex = 0;
    while (true) {
      const result = await requestChunk(
        bridge,
        `nebula-document-${Date.now()}-${requestIndex}`,
        offset);
      if (result.data.length) {
        chunks.push(result.data);
        offset += result.data.length;
      }
      if (result.last) break;
      requestIndex += 1;
    }
    const name = bridge.documentName
      || decodeURIComponent(
           bridge.documentUrl.split("/").pop());
    const extension = extensionOf(name);
    const mimeType =
      extension === "docx"
        ? "application/vnd.openxmlformats-officedocument.wordprocessingml.document"
        : (extension === "xlsx"
          ? "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"
          : "text/csv");
    const blob = new Blob(chunks, { type: mimeType });
    const file = new File(
      [blob], name, { type: blob.type });
    await loadFile(file);
  } catch (error) {
    setStatus(error?.message || String(error), true);
  }
}

function initializeBridge() {
  if (!window.qt?.webChannelTransport
      || typeof QWebChannel !== "function") {
    return;
  }
  new QWebChannel(qt.webChannelTransport, channel => {
    window.nebula = channel.objects.nebula || null;
    window.setTimeout(loadHostedDocument, 0);
  });
}

document.getElementById("open")
  .addEventListener("click", () => fileInput.click());
document.getElementById("emptyOpen")
  .addEventListener("click", () => fileInput.click());
fileInput.addEventListener("change", event => {
  const file = event.target.files?.[0];
  event.target.value = "";
  loadFile(file);
});
zoomInput.addEventListener("input", applyZoom);
moreRows.addEventListener("click", () => {
  visibleRows += ROW_BATCH;
  renderRows();
});
window.addEventListener("dragover", event => event.preventDefault());
window.addEventListener("drop", event => {
  event.preventDefault();
  loadFile(event.dataTransfer?.files?.[0]);
});

initializeBridge();
window.setTimeout(loadHostedDocument, 300);
