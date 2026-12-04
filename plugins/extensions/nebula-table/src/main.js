import {
  initializeHost,
  readHostedDocumentText,
} from "../../shared/host-document.js";
import "./style.css";

const status = document.getElementById("status");
const grid = document.getElementById("grid");
const markdownSource =
  document.getElementById("markdownSource");

const STORAGE_FILE = "table-editor.json";
const TABLE_LINE = /^\s*\|.*\|\s*$/;
const DIVIDER_LINE = /^\s*\|?\s*:?-{3,}/;

let bridge = null;
let hostDocument = null;
let tableRange = null;
let columns = [
  { align: "left", values: ["名称", "状态"] },
  { align: "left", values: ["任务", "进行中"] },
];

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

function splitRow(line) {
  let value = line.trim();
  if (value.startsWith("|")) value = value.slice(1);
  if (value.endsWith("|")) value = value.slice(0, -1);
  const cells = [];
  let cell = "";
  let escaped = false;
  for (const character of value) {
    if (escaped) {
      cell += character;
      escaped = false;
    } else if (character === "\\") {
      escaped = true;
      cell += character;
    } else if (character === "|") {
      cells.push(cell.trim());
      cell = "";
    } else {
      cell += character;
    }
  }
  cells.push(cell.trim());
  return cells;
}

function parseAlignment(value) {
  const trimmed = value.trim();
  if (trimmed.startsWith(":") && trimmed.endsWith(":")) return "center";
  if (trimmed.endsWith(":")) return "right";
  return "left";
}

function parseTable(text) {
  const header = splitRow(text);
  const rows = Math.max(1, header.length);
  return Array.from({ length: rows }, (_, column) => ({
    align: "left",
    values: [header[column] || ""],
  }));
}

function findMarkdownTable(
  documentText,
  anchorPosition = -1,
  requestedIndex = -1) {
  const lines = documentText.split("\n");
  const lineOffsets = [];
  let documentOffset = 0;
  for (const line of lines) {
    lineOffsets.push(documentOffset);
    documentOffset += line.length + 1;
  }
  const tables = [];
  for (let index = 0; index + 1 < lines.length; index += 1) {
    if (!TABLE_LINE.test(lines[index])
        || !TABLE_LINE.test(lines[index + 1])
        || !DIVIDER_LINE.test(lines[index + 1])) {
      continue;
    }
    let endLine = index + 2;
    while (endLine < lines.length
           && TABLE_LINE.test(lines[endLine])) {
      endLine += 1;
    }
    const header = splitRow(lines[index]);
    const divider = splitRow(lines[index + 1]);
    const dataRows = lines
      .slice(index + 2, endLine)
      .map(splitRow);
    const parsed = header.map((value, column) => ({
      align: parseAlignment(divider[column] || "---"),
      values: [
        value,
        ...dataRows.map(row => row[column] || ""),
      ],
    }));
    const block = lines.slice(index, endLine).join("\n");
    tables.push({
      columns: parsed,
      start: lineOffsets[index],
      end: lineOffsets[index] + block.length,
      block,
    });
    index = endLine - 1;
  }
  if (!tables.length) return null;
  if (requestedIndex >= 0 && requestedIndex < tables.length) {
    return tables[requestedIndex];
  }
  if (anchorPosition >= 0) {
    const containing = tables.find(table =>
      anchorPosition >= table.start
      && anchorPosition <= table.end);
    if (containing) return containing;
    return tables.reduce((nearest, table) => {
      const distance = anchorPosition < table.start
        ? table.start - anchorPosition
        : anchorPosition - table.end;
      if (!nearest || distance < nearest.distance) {
        return { table, distance };
      }
      return nearest;
    }, null).table;
  }
  return tables[0];
}

function markdownTable() {
  const headers = columns.map(column =>
    ` ${column.values[0] || ""} `).join("|");
  const dividers = columns.map(column => {
    if (column.align === "center") return " :---: ";
    if (column.align === "right") return " ---: ";
    return " :--- ";
  }).join("|");
  const rowCount = Math.max(
    1,
    ...columns.map(column => Math.max(1, column.values.length - 1)));
  const rows = [];
  for (let row = 1; row <= rowCount; row += 1) {
    rows.push(
      "|" + columns.map(column =>
        ` ${column.values[row] || ""} `).join("|") + "|");
  }
  return `|${headers}|\n|${dividers}|\n${rows.join("\n")}`;
}

function renderGrid() {
  grid.innerHTML = "";
  const table = document.createElement("table");
  const thead = document.createElement("thead");
  const headerRow = document.createElement("tr");
  columns.forEach((column, index) => {
    const th = document.createElement("th");
    const input = document.createElement("input");
    input.value = column.values[0] || "";
    input.dataset.column = String(index);
    input.dataset.row = "0";
    input.addEventListener("input", updateCell);
    th.appendChild(input);
    headerRow.appendChild(th);
  });
  thead.appendChild(headerRow);
  table.appendChild(thead);

  const body = document.createElement("tbody");
  const rowCount = Math.max(
    1,
    ...columns.map(column => Math.max(1, column.values.length - 1)));
  for (let row = 1; row <= rowCount; row += 1) {
    const tr = document.createElement("tr");
    columns.forEach((column, columnIndex) => {
      const td = document.createElement("td");
      const input = document.createElement("input");
      input.value = column.values[row] || "";
      input.dataset.column = String(columnIndex);
      input.dataset.row = String(row);
      input.addEventListener("input", updateCell);
      td.appendChild(input);
      tr.appendChild(td);
    });
    body.appendChild(tr);
  }
  table.appendChild(body);
  grid.appendChild(table);
  refreshSource();
}

function updateCell(event) {
  const input = event.currentTarget;
  const column = Number(input.dataset.column);
  const row = Number(input.dataset.row);
  if (!columns[column]) return;
  columns[column].values[row] = input.value;
  refreshSource();
  saveDraft();
}

function refreshSource() {
  markdownSource.value = markdownTable();
}

function parseSource() {
  const found = findMarkdownTable(markdownSource.value);
  if (!found) {
    const lines = markdownSource.value
      .split("\n")
      .filter(line => line.trim());
    if (!lines.length) {
      setStatus("源码中没有可导入的表格", true);
      return;
    }
    columns = parseTable(lines[0]);
  } else {
    columns = found.columns;
  }
  tableRange = null;
  renderGrid();
  setStatus("表格已从源码导入");
}

function saveDraft() {
  if (!bridge) return;
  bridge.writeStorage(
    STORAGE_FILE,
    base64Utf8(JSON.stringify({ columns })));
}

function restoreDraft() {
  if (!bridge) return;
  const requestId = `table-draft-${Date.now()}`;
  const handler = (id, base64, error) => {
    if (id !== requestId) return;
    bridge.storageReadFinished.disconnect(handler);
    if (error || !base64 || hostDocument) return;
    try {
      const value = JSON.parse(utf8Base64(base64));
      if (Array.isArray(value.columns) && value.columns.length) {
        columns = value.columns;
        renderGrid();
      }
    } catch {
      // Ignore invalid drafts.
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
    const commandMatch = /^edit-preview-table:(\d+)$/.exec(
      bridge.commandId || "");
    const anchorPosition = Number(
      bridge.documentSelectionStart >= 0
        ? bridge.documentSelectionStart
        : bridge.documentAnchorPosition);
    const found = findMarkdownTable(
      hostDocument,
      anchorPosition,
      commandMatch ? Number(commandMatch[1]) : -1);
    if (!found) {
      setStatus("当前文档没有 Markdown 表格");
      return;
    }
    columns = found.columns;
    tableRange = {
      start: found.start,
      end: found.end,
      hash: await sha256(found.block),
    };
    renderGrid();
    setStatus("已载入当前文档中的表格");
  } catch (error) {
    setStatus(error.message || String(error), true);
  }
}

function replaceTable() {
  if (!bridge || !tableRange) {
    setStatus("当前文档中没有可替换的表格", true);
    return;
  }
  bridge.replaceDocumentRange(
    tableRange.start,
    tableRange.end,
    tableRange.hash,
    markdownTable());
  setStatus("已请求替换原表格");
}

document.getElementById("addRow").addEventListener("click", () => {
  columns.forEach(column => column.values.push(""));
  renderGrid();
});
document.getElementById("addColumn").addEventListener("click", () => {
  const rowCount = Math.max(
    1,
    ...columns.map(column => Math.max(1, column.values.length - 1)));
  columns.push({
    align: "left",
    values: Array.from({ length: rowCount + 1 }, () => ""),
  });
  renderGrid();
});
document.getElementById("removeRow").addEventListener("click", () => {
  const rowCount = Math.max(
    1,
    ...columns.map(column => Math.max(1, column.values.length - 1)));
  if (rowCount > 1) {
    columns.forEach(column => column.values.pop());
    renderGrid();
  }
});
document.getElementById("removeColumn").addEventListener("click", () => {
  if (columns.length > 1) {
    columns.pop();
    renderGrid();
  }
});
document.getElementById("align").addEventListener("click", () => {
  const order = ["left", "center", "right"];
  columns.forEach(column => {
    column.align = order[(order.indexOf(column.align) + 1) % 3];
  });
  renderGrid();
});
document.getElementById("parse").addEventListener("click", parseSource);
document.getElementById("refresh").addEventListener("click", refreshSource);
document.getElementById("insert").addEventListener("click", () => {
  bridge?.insertMarkdown(markdownTable() + "\n");
  setStatus("已请求插入 Markdown");
});
document.getElementById("replace").addEventListener("click", replaceTable);

initializeHost(host => {
  bridge = host;
  restoreDraft();
  loadHostedDocument();
});
renderGrid();
