import initSqlJs from "sql.js/dist/sql-asm.js";
import {
  initializeHost,
  readHostedDocumentBytes,
} from "../../shared/host-document.js";
import "./style.css";

const databaseName = document.getElementById("databaseName");
const status = document.getElementById("status");
const objects = document.getElementById("objects");
const result = document.getElementById("result");
const resultTitle = document.getElementById("resultTitle");
const pageStatus = document.getElementById("pageStatus");
const query = document.getElementById("query");
const fileInput = document.getElementById("file");

const MAX_DATABASE_BYTES = 48 * 1024 * 1024;
const PAGE_SIZE = 200;
const MAX_RESULT_ROWS = 1000;
const STORAGE_FILE = "sqlite-viewer.json";
const READ_ONLY = /^(select|with|pragma|explain)\b/i;
const WRITE_KEYWORD =
  /\b(insert|update|delete|drop|alter|create|replace|attach|detach|vacuum|reindex)\b/i;

let bridge = null;
let SQL = null;
let database = null;
let currentTable = "";
let currentPage = 0;
let currentSql = "";
let currentResult = { columns: [], values: [] };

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

function quoteIdentifier(value) {
  return `"${String(value).replace(/"/g, '""')}"`;
}

function formatValue(value) {
  if (value === null || value === undefined) return "NULL";
  if (value instanceof Uint8Array) {
    return `[BLOB ${value.length} bytes]`;
  }
  return String(value);
}

function saveHistory(sql) {
  if (!bridge) return;
  bridge.writeStorage(
    STORAGE_FILE,
    base64Utf8(JSON.stringify({
      lastQuery: sql,
    })));
}

function restoreHistory() {
  if (!bridge) return;
  const requestId = `sqlite-history-${Date.now()}`;
  const handler = (id, base64, error) => {
    if (id !== requestId) return;
    bridge.storageReadFinished.disconnect(handler);
    if (error || !base64) return;
    try {
      const value = JSON.parse(utf8Base64(base64));
      if (typeof value.lastQuery === "string") {
        query.value = value.lastQuery;
      }
    } catch {
      // Ignore invalid history.
    }
  };
  bridge.storageReadFinished.connect(handler);
  bridge.readStorage(requestId, STORAGE_FILE);
}

function renderObjects() {
  objects.innerHTML = "";
  if (!database) return;
  const response = database.exec(
    `SELECT type, name FROM sqlite_master
     WHERE type IN ('table', 'view')
       AND name NOT LIKE 'sqlite_%'
     ORDER BY type, name;`);
  const rows = response[0]?.values || [];
  for (const [type, name] of rows) {
    const button = document.createElement("button");
    button.className = "object-button";
    button.textContent = `${type === "view" ? "视图" : "表"} · ${name}`;
    button.addEventListener("click", () => browseTable(name, 0));
    objects.appendChild(button);
  }
  if (!rows.length) {
    objects.textContent = "此数据库没有用户表或视图";
  }
}

function renderResult(title, response) {
  currentResult = {
    columns: response.columns || [],
    values: (response.values || []).slice(0, MAX_RESULT_ROWS),
  };
  resultTitle.textContent =
    `${title} · ${response.values?.length || 0} 行`;
  result.innerHTML = "";
  const thead = document.createElement("thead");
  const headRow = document.createElement("tr");
  const indexHead = document.createElement("th");
  indexHead.className = "row-index";
  indexHead.textContent = "#";
  headRow.appendChild(indexHead);
  for (const column of currentResult.columns) {
    const cell = document.createElement("th");
    cell.textContent = column;
    headRow.appendChild(cell);
  }
  thead.appendChild(headRow);
  result.appendChild(thead);
  const tbody = document.createElement("tbody");
  currentResult.values.forEach((row, rowIndex) => {
    const tr = document.createElement("tr");
    const indexCell = document.createElement("th");
    indexCell.className = "row-index";
    indexCell.textContent = String(
      currentTable
        ? currentPage * PAGE_SIZE + rowIndex + 1
        : rowIndex + 1);
    tr.appendChild(indexCell);
    for (const value of row) {
      const td = document.createElement("td");
      td.textContent = formatValue(value);
      td.title = td.textContent;
      tr.appendChild(td);
    }
    tbody.appendChild(tr);
  });
  result.appendChild(tbody);
}

function browseTable(name, page = 0) {
  if (!database) return;
  currentTable = name;
  currentPage = Math.max(0, page);
  currentSql = "";
  try {
    const countResponse = database.exec(
      `SELECT COUNT(*) AS count FROM ${quoteIdentifier(name)};`);
    const count = Number(countResponse[0]?.values?.[0]?.[0] || 0);
    const sql =
      `SELECT * FROM ${quoteIdentifier(name)}
       LIMIT ${PAGE_SIZE} OFFSET ${currentPage * PAGE_SIZE};`;
    const response = database.exec(sql)[0] ||
      { columns: [], values: [] };
    renderResult(`表 ${name}`, response);
    pageStatus.textContent =
      `${currentPage + 1} / ${Math.max(1, Math.ceil(count / PAGE_SIZE))}`;
    document.getElementById("previous").disabled = currentPage === 0;
    document.getElementById("next").disabled =
      (currentPage + 1) * PAGE_SIZE >= count;
    setStatus(`已载入 ${name}`);
  } catch (error) {
    setStatus(error.message || String(error), true);
  }
}

function validateReadOnly(sql) {
  const cleaned = sql
    .replace(/--.*$/gm, "")
    .replace(/\/\*[\s\S]*?\*\//g, "")
    .trim();
  return READ_ONLY.test(cleaned) && !WRITE_KEYWORD.test(cleaned);
}

function executeQuery(sql = query.value) {
  if (!database) {
    setStatus("请先打开 SQLite 数据库", true);
    return;
  }
  if (!validateReadOnly(sql)) {
    setStatus("SQLite Viewer 仅允许 SELECT、WITH、PRAGMA 和 EXPLAIN", true);
    return;
  }
  try {
    currentTable = "";
    currentPage = 0;
    currentSql = sql;
    saveHistory(sql);
    const response = database.exec(sql);
    if (!response.length) {
      renderResult("查询完成", { columns: [], values: [] });
      setStatus("查询完成，没有结果集");
      return;
    }
    renderResult("查询结果", response[response.length - 1]);
    pageStatus.textContent = "";
    document.getElementById("previous").disabled = true;
    document.getElementById("next").disabled = true;
    setStatus("只读查询完成");
  } catch (error) {
    setStatus(error.message || String(error), true);
  }
}

function resultToMarkdown() {
  if (!currentResult.columns.length) {
    return "";
  }
  const escape = value =>
    formatValue(value).replace(/\|/g, "\\|").replace(/\n/g, "<br>");
  const header =
    `| ${currentResult.columns.map(escape).join(" | ")} |`;
  const divider =
    `| ${currentResult.columns.map(() => "---").join(" | ")} |`;
  const rows = currentResult.values.slice(0, 100).map(row =>
    `| ${row.map(escape).join(" | ")} |`);
  return [header, divider, ...rows].join("\n");
}

function resultToCsv() {
  const escape = value => {
    const text = formatValue(value);
    return /[",\n]/.test(text)
      ? `"${text.replace(/"/g, '""')}"`
      : text;
  };
  return [
    currentResult.columns.map(escape).join(","),
    ...currentResult.values.map(row => row.map(escape).join(",")),
  ].join("\n");
}

async function loadDatabase(bytes, name) {
  if (!SQL) {
    SQL = await initSqlJs();
  }
  if (bytes.length > MAX_DATABASE_BYTES) {
    throw new Error("数据库超过 48 MB");
  }
  database?.close();
  database = new SQL.Database(bytes);
  databaseName.textContent = name || "SQLite 数据库";
  document.title = `${name || "SQLite"} · SQLite Viewer`;
  currentTable = "";
  currentPage = 0;
  renderObjects();
  const first = objects.querySelector("button");
  if (first) first.click();
  else {
    executeQuery();
  }
  setStatus("数据库已在内存副本中只读打开");
}

async function loadHostedDatabase() {
  if (!bridge?.documentUrl || Number(bridge.documentSize) <= 0) {
    return;
  }
  try {
    setStatus("正在读取 Nebula 关联数据库…");
    const bytes = await readHostedDocumentBytes(bridge);
    await loadDatabase(
      bytes,
      bridge.documentName || "SQLite 数据库");
  } catch (error) {
    setStatus(error.message || String(error), true);
  }
}

fileInput.addEventListener("change", async event => {
  const file = event.target.files?.[0];
  event.target.value = "";
  if (!file) return;
  try {
    await loadDatabase(
      new Uint8Array(await file.arrayBuffer()),
      file.name);
  } catch (error) {
    setStatus(error.message || String(error), true);
  }
});
document.getElementById("open")
  .addEventListener("click", () => fileInput.click());
document.getElementById("queryForm")
  .addEventListener("submit", event => {
    event.preventDefault();
    executeQuery();
  });
document.getElementById("previous").addEventListener("click", () => {
  if (currentTable) browseTable(currentTable, currentPage - 1);
});
document.getElementById("next").addEventListener("click", () => {
  if (currentTable) browseTable(currentTable, currentPage + 1);
});
document.getElementById("copy").addEventListener("click", () => {
  const markdown = resultToMarkdown();
  if (bridge && markdown) {
    bridge.copyText(markdown);
    setStatus("结果 Markdown 表已复制");
  }
});
document.getElementById("insert").addEventListener("click", () => {
  const markdown = resultToMarkdown();
  if (bridge && markdown) {
    bridge.insertMarkdown(markdown + "\n");
    setStatus("已请求插入 Markdown 表");
  }
});
document.getElementById("exportCsv").addEventListener("click", () => {
  if (!bridge || !currentResult.columns.length) {
    setStatus("没有可导出的结果集", true);
    return;
  }
  bridge.saveFile(
    "sqlite-result.csv",
    "text/csv",
    base64Utf8(resultToCsv()));
  setStatus("已请求导出 CSV");
});

initializeHost(host => {
  bridge = host;
  restoreHistory();
  loadHostedDatabase();
});
