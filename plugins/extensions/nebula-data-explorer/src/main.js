import readXlsxFile from "read-excel-file/browser";
import {
  initializeHost,
  readHostedDocumentBytes,
  readHostedDocumentText,
} from "../../shared/host-document.js";
import "./style.css";

const elements = {
  fileInput: document.getElementById("fileInput"),
  openFile: document.getElementById("openFile"),
  sheets: document.getElementById("sheets"),
  search: document.getElementById("search"),
  status: document.getElementById("status"),
  table: document.getElementById("dataTable"),
  datasetTitle: document.getElementById("datasetTitle"),
  rowSummary: document.getElementById("rowSummary"),
  resetSort: document.getElementById("resetSort"),
  stats: document.getElementById("stats"),
  groupColumn: document.getElementById("groupColumn"),
  metricColumn: document.getElementById("metricColumn"),
  aggregate: document.getElementById("aggregate"),
  groupResult: document.getElementById("groupResult"),
  insertGroup: document.getElementById("insertGroup"),
  chartType: document.getElementById("chartType"),
  chart: document.getElementById("chart"),
  saveSvg: document.getElementById("saveSvg"),
  savePng: document.getElementById("savePng"),
  insertChart: document.getElementById("insertChart"),
  exportCsv: document.getElementById("exportCsv"),
  exportMarkdown: document.getElementById("exportMarkdown"),
};

const MAX_FILE_BYTES = 48 * 1024 * 1024;
const MAX_RENDER_ROWS = 1200;
const MAX_INSERT_ROWS = 500;

let bridge = null;
let sheets = new Map();
let activeSheet = "";
let columns = [];
let rows = [];
let search = "";
let sortColumn = -1;
let sortDirection = 1;
let groupedRows = [];
let groupHeaders = [];
let chartSvg = null;

function setStatus(message, error = false) {
  elements.status.textContent = message;
  elements.status.dataset.error = error ? "true" : "false";
}

function escapeHtml(value) {
  return String(value)
    .replaceAll("&", "&amp;")
    .replaceAll("<", "&lt;")
    .replaceAll(">", "&gt;")
    .replaceAll('"', "&quot;");
}

function displayValue(value) {
  if (value === null || value === undefined) return "";
  if (value instanceof Date) return value.toLocaleString();
  if (typeof value === "object") {
    if ("error" in value) return value.error;
    if ("text" in value) return value.text;
    if ("richText" in value) {
      return value.richText.map(part => part.text).join("");
    }
    return JSON.stringify(value);
  }
  return String(value);
}

function numericValue(value) {
  if (typeof value === "number" && Number.isFinite(value)) {
    return value;
  }
  const text = displayValue(value).trim().replaceAll(",", "");
  if (!text) return null;
  const number = Number(text);
  return Number.isFinite(number) ? number : null;
}

function extensionOf(name) {
  return name.split(".").pop()?.toLowerCase() || "";
}

function normalizeCell(value) {
  if (value === null || value === undefined) return "";
  if (value instanceof Date) return value.toISOString();
  if (typeof value !== "object") return value;
  if ("text" in value) return value.text;
  if ("richText" in value) {
    return value.richText.map(part => part.text).join("");
  }
  if ("result" in value) return value.result;
  if ("error" in value) return value.error;
  return JSON.stringify(value);
}

function normalizeRows(inputRows) {
  const normalized = inputRows.map(row =>
    Array.isArray(row)
      ? row.map(normalizeCell)
      : [normalizeCell(row)]);
  if (!normalized.length) return { columns: [], rows: [] };
  const width = normalized.reduce(
    (maximum, row) => Math.max(maximum, row.length), 0);
  const first = normalized[0] || [];
  const firstLooksLikeHeader =
    first.some(value => typeof value === "string" && value.trim())
    && normalized.slice(1, 8).every(row =>
      row.some(value => numericValue(value) === null));
  const names = firstLooksLikeHeader
    ? Array.from(
        { length: width },
        (_, index) =>
          String(first[index] || `列 ${index + 1}`).trim()
          || `列 ${index + 1}`)
    : Array.from({ length: width }, (_, index) => `列 ${index + 1}`);
  const dataRows = firstLooksLikeHeader
    ? normalized.slice(1)
    : normalized;
  const namesSeen = new Map();
  const uniqueColumns = names.map(name => {
    const count = (namesSeen.get(name) || 0) + 1;
    namesSeen.set(name, count);
    return count === 1 ? name : `${name} (${count})`;
  });
  return {
    columns: uniqueColumns,
    rows: dataRows.map(row =>
      Array.from({ length: width }, (_, index) =>
        row[index] ?? "")),
  };
}

function parseCsv(text, delimiter = ",") {
  const result = [];
  let row = [];
  let value = "";
  let quoted = false;
  for (let index = 0; index < text.length; index += 1) {
    const character = text[index];
    if (quoted) {
      if (character === '"' && text[index + 1] === '"') {
        value += '"';
        index += 1;
      } else if (character === '"') {
        quoted = false;
      } else {
        value += character;
      }
    } else if (character === '"') {
      quoted = true;
    } else if (character === delimiter) {
      row.push(value);
      value = "";
    } else if (character === "\n") {
      row.push(value.replace(/\r$/, ""));
      result.push(row);
      row = [];
      value = "";
    } else {
      value += character;
    }
  }
  if (value.length || row.length) {
    row.push(value.replace(/\r$/, ""));
    result.push(row);
  }
  return result;
}

function parseJsonData(text, name) {
  if (extensionOf(name) === "jsonl") {
    return text.split(/\r?\n/)
      .filter(line => line.trim())
      .map(line => JSON.parse(line));
  }
  const value = JSON.parse(text);
  if (Array.isArray(value)) return value;
  if (value && typeof value === "object") {
    for (const key of ["rows", "data", "items", "records"]) {
      if (Array.isArray(value[key])) return value[key];
    }
    return [value];
  }
  throw new Error("JSON 顶层必须是数组或对象");
}

function objectRowsToMatrix(inputRows) {
  if (!inputRows.some(row =>
    row && typeof row === "object" && !Array.isArray(row))) {
    return inputRows;
  }
  const names = [];
  for (const row of inputRows) {
    if (!row || typeof row !== "object" || Array.isArray(row)) continue;
    for (const key of Object.keys(row)) {
      if (!names.includes(key)) names.push(key);
    }
  }
  return [
    names,
    ...inputRows.map(row =>
      names.map(key => row && typeof row === "object" ? row[key] : "")),
  ];
}

async function loadFile(file) {
  if (!file) return;
  if (file.size > MAX_FILE_BYTES) {
    setStatus("数据文件超过 48 MB", true);
    return;
  }
  const extension = extensionOf(file.name);
  setStatus(`正在读取 ${file.name}…`);
  try {
    sheets = new Map();
    if (extension === "xlsx") {
      const parsed = await readXlsxFile(file);
      for (const sheet of parsed) {
        sheets.set(
          sheet.sheet,
          normalizeRows(sheet.data));
      }
      if (!sheets.size) throw new Error("工作簿中没有工作表");
      populateSheets(file.name);
      activateSheet(sheets.keys().next().value);
    } else {
      const text = await file.text();
      let matrix = [];
      if (extension === "csv") {
        matrix = parseCsv(text, ",");
      } else if (extension === "tsv") {
        matrix = parseCsv(text, "\t");
      } else if (extension === "json" || extension === "jsonl") {
        matrix = objectRowsToMatrix(parseJsonData(text, file.name));
      } else {
        throw new Error("支持 .csv、.tsv、.xlsx、.json 和 .jsonl");
      }
      const normalized = normalizeRows(matrix);
      sheets.set(file.name, normalized);
      elements.sheets.classList.add("hidden");
      activeSheet = file.name;
      applyDataset(file.name, normalized);
    }
    elements.datasetTitle.textContent = file.name;
    setStatus(`${file.name} · ${sheets.get(activeSheet)?.rows.length || 0} 行`);
  } catch (error) {
    setStatus(error.message || String(error), true);
  }
}

function populateSheets(fileName) {
  elements.sheets.innerHTML = "";
  for (const name of sheets.keys()) {
    const option = document.createElement("option");
    option.value = name;
    option.textContent = name;
    elements.sheets.appendChild(option);
  }
  elements.sheets.classList.toggle("hidden", sheets.size < 2);
  elements.datasetTitle.textContent = fileName;
}

function activateSheet(name) {
  if (!sheets.has(name)) return;
  activeSheet = name;
  elements.sheets.value = name;
  applyDataset(name, sheets.get(name));
}

function applyDataset(name, dataset) {
  activeSheet = name;
  columns = dataset.columns;
  rows = dataset.rows;
  search = "";
  elements.search.value = "";
  sortColumn = -1;
  sortDirection = 1;
  populateSelectors();
  renderTable();
  renderStats();
  renderGroup();
  renderChart();
}

function filteredRows() {
  const value = search.trim().toLocaleLowerCase();
  let result = value
    ? rows.filter(row =>
        row.some(cell =>
          displayValue(cell).toLocaleLowerCase().includes(value)))
    : [...rows];
  if (sortColumn >= 0) {
    result.sort((left, right) => {
      const a = left[sortColumn] ?? "";
      const b = right[sortColumn] ?? "";
      const numberA = numericValue(a);
      const numberB = numericValue(b);
      if (numberA !== null && numberB !== null) {
        return (numberA - numberB) * sortDirection;
      }
      return displayValue(a).localeCompare(
        displayValue(b), "zh-CN", { numeric: true }) * sortDirection;
    });
  }
  return result;
}

function renderTable() {
  const result = filteredRows();
  elements.rowSummary.textContent =
    `${result.length} / ${rows.length} 行 · ${columns.length} 列`;
  if (!rows.length) {
    elements.table.innerHTML =
      "<tbody><tr><td class=\"table-placeholder\">没有可显示的数据</td></tr></tbody>";
    return;
  }
  const visibleRows = result.slice(0, MAX_RENDER_ROWS);
  const headerCells = columns.map((column, index) => {
    const indicator = index === sortColumn
      ? (sortDirection > 0 ? " ↑" : " ↓")
      : "";
    return `<th data-column="${index}">${escapeHtml(column)}${indicator}</th>`;
  }).join("");
  const body = visibleRows.map((row, rowIndex) =>
    `<tr><th class="row-index">${rowIndex + 1}</th>${
      columns.map((_, columnIndex) =>
        `<td title="${escapeHtml(displayValue(row[columnIndex]))}">${
          escapeHtml(displayValue(row[columnIndex]))}</td>`).join("")
    }</tr>`).join("");
  const truncated = result.length > MAX_RENDER_ROWS
    ? `<tr><td class="table-note" colspan="${columns.length + 1}">仅显示前 ${MAX_RENDER_ROWS} 行，导出仍包含全部筛选结果。</td></tr>`
    : "";
  elements.table.innerHTML =
    `<thead><tr><th class="row-index">#</th>${headerCells}</tr></thead>`
    + `<tbody>${body}${truncated}</tbody>`;
  for (const header of elements.table.querySelectorAll("th[data-column]")) {
    header.addEventListener("click", () => {
      const index = Number(header.dataset.column);
      if (sortColumn === index) {
        sortDirection *= -1;
      } else {
        sortColumn = index;
        sortDirection = 1;
      }
      renderTable();
    });
  }
  elements.exportCsv.disabled = false;
  elements.exportMarkdown.disabled = false;
}

function populateSelectors() {
  for (const select of [elements.groupColumn, elements.metricColumn]) {
    select.innerHTML = "";
  }
  const groupPlaceholder = document.createElement("option");
  groupPlaceholder.value = "";
  groupPlaceholder.textContent = "选择分组列";
  elements.groupColumn.appendChild(groupPlaceholder);
  for (const column of columns) {
    const option = document.createElement("option");
    option.value = column;
    option.textContent = column;
    elements.groupColumn.appendChild(option);
  }
  const numericColumns = columns.filter((_, index) =>
    rows.some(row => numericValue(row[index]) !== null));
  for (const column of numericColumns) {
    const option = document.createElement("option");
    option.value = column;
    option.textContent = column;
    elements.metricColumn.appendChild(option);
  }
  elements.metricColumn.disabled = numericColumns.length === 0;
}

function columnValues(index) {
  return rows.map(row => row[index]).filter(value =>
    value !== null && value !== undefined && displayValue(value) !== "");
}

function renderStats() {
  elements.stats.innerHTML = "";
  let count = 0;
  columns.forEach((column, index) => {
    const values = columnValues(index);
    const numbers = values
      .map(numericValue)
      .filter(value => value !== null);
    if (numbers.length < Math.max(1, values.length * .5)) return;
    count += 1;
    const sum = numbers.reduce((total, value) => total + value, 0);
    const average = sum / numbers.length;
    const sorted = [...numbers].sort((a, b) => a - b);
    const minimum = sorted[0];
    const maximum = sorted[sorted.length - 1];
    const card = document.createElement("div");
    card.className = "stat-card";
    card.innerHTML =
      `<strong>${escapeHtml(column)}</strong>`
      + `<span>均值 ${Number(average.toFixed(3))}</span>`
      + `<span>范围 ${Number(minimum.toFixed(3))} – ${Number(maximum.toFixed(3))}</span>`;
    elements.stats.appendChild(card);
  });
  if (!count) {
    elements.stats.innerHTML =
      '<span class="placeholder">没有可识别的数值列。</span>';
  }
}

function buildGroupSummary() {
  const groupIndex = columns.indexOf(elements.groupColumn.value);
  const metricIndex = columns.indexOf(elements.metricColumn.value);
  const aggregate = elements.aggregate.value;
  if (groupIndex < 0 || (aggregate !== "count" && metricIndex < 0)) {
    groupedRows = [];
    groupHeaders = [];
    return;
  }
  const groups = new Map();
  for (const row of filteredRows()) {
    const key = displayValue(row[groupIndex]) || "(空值)";
    if (!groups.has(key)) groups.set(key, []);
    const metric = numericValue(row[metricIndex]);
    if (aggregate === "count" || metric !== null) {
      groups.get(key).push(aggregate === "count" ? 1 : metric);
    }
  }
  const header = aggregate === "count"
    ? "计数"
    : (aggregate === "sum" ? `求和(${elements.metricColumn.value})`
      : `平均值(${elements.metricColumn.value})`);
  groupHeaders = [elements.groupColumn.value, header];
  groupedRows = [...groups.entries()]
    .map(([key, values]) => {
      const total = values.reduce((sum, value) => sum + value, 0);
      return [
        key,
        aggregate === "average" && values.length
          ? total / values.length
          : total,
      ];
    })
    .sort((left, right) => right[1] - left[1]);
}

function renderGroup() {
  buildGroupSummary();
  elements.groupResult.innerHTML = "";
  if (!groupedRows.length) {
    elements.groupResult.innerHTML =
      '<span class="placeholder">选择分组列与汇总方式后生成摘要。</span>';
    elements.insertGroup.disabled = true;
    return;
  }
  const table = document.createElement("table");
  table.innerHTML =
    `<thead><tr>${groupHeaders.map(header =>
      `<th>${escapeHtml(header)}</th>`).join("")}</tr></thead>`
    + `<tbody>${groupedRows.slice(0, 20).map(row =>
      `<tr>${row.map(value =>
        `<td>${escapeHtml(displayValue(value))}</td>`).join("")}</tr>`
    ).join("")}</tbody>`;
  elements.groupResult.appendChild(table);
  elements.insertGroup.disabled = false;
}

function chartData() {
  return groupedRows.slice(0, 20).map(([label, value]) => ({
    label: displayValue(label),
    value: Number(value) || 0,
  }));
}

function svgElement(name, attributes = {}) {
  const element = document.createElementNS(
    "http://www.w3.org/2000/svg", name);
  for (const [key, value] of Object.entries(attributes)) {
    element.setAttribute(key, String(value));
  }
  return element;
}

function renderChart() {
  elements.chart.innerHTML = "";
  chartSvg = null;
  const data = chartData();
  const actions = [
    elements.saveSvg,
    elements.savePng,
    elements.insertChart,
  ];
  if (!data.length) {
    elements.chart.innerHTML =
      '<span class="placeholder">选择分组列与数值列后生成图表。</span>';
    for (const button of actions) button.disabled = true;
    return;
  }
  const width = 520;
  const height = 310;
  const margin = { left: 52, right: 20, top: 22, bottom: 72 };
  const plotWidth = width - margin.left - margin.right;
  const plotHeight = height - margin.top - margin.bottom;
  const maximum = Math.max(...data.map(item => item.value), 1);
  const svg = svgElement("svg", {
    xmlns: "http://www.w3.org/2000/svg",
    viewBox: `0 0 ${width} ${height}`,
    width,
    height,
    role: "img",
    "aria-label": "数据图表",
  });
  svg.appendChild(svgElement("rect", {
    x: 0, y: 0, width, height, rx: 10, fill: "#f8fafc",
  }));
  const palette = [
    "#0f766e", "#0891b2", "#d97706", "#7c3aed",
    "#db2777", "#65a30d", "#dc2626", "#2563eb",
    "#ca8a04", "#4f46e5",
  ];
  if (elements.chartType.value === "pie") {
    const total = data.reduce((sum, item) => sum + Math.max(0, item.value), 0) || 1;
    let angle = -Math.PI / 2;
    const centerX = 168;
    const centerY = 150;
    const radius = 108;
    data.forEach((item, index) => {
      const share = Math.max(0, item.value) / total;
      const endAngle = angle + share * Math.PI * 2;
      const largeArc = share > .5 ? 1 : 0;
      const startX = centerX + Math.cos(angle) * radius;
      const startY = centerY + Math.sin(angle) * radius;
      const endX = centerX + Math.cos(endAngle) * radius;
      const endY = centerY + Math.sin(endAngle) * radius;
      const path = svgElement("path", {
        d: `M ${centerX} ${centerY} L ${startX} ${startY} A ${radius} ${radius} 0 ${largeArc} 1 ${endX} ${endY} Z`,
        fill: palette[index % palette.length],
        stroke: "#f8fafc",
        "stroke-width": 2,
      });
      const title = svgElement("title");
      title.textContent = `${item.label}: ${item.value}`;
      path.appendChild(title);
      svg.appendChild(path);
      angle = endAngle;
    });
    data.slice(0, 10).forEach((item, index) => {
      const y = 52 + index * 22;
      svg.appendChild(svgElement("rect", {
        x: 322, y, width: 11, height: 11, rx: 2,
        fill: palette[index % palette.length],
      }));
      const label = svgElement("text", {
        x: 340, y: y + 10, "font-size": 11, fill: "#475569",
      });
      label.textContent =
        `${item.label.slice(0, 15)} · ${Number(item.value.toFixed(2))}`;
      svg.appendChild(label);
    });
  } else {
    for (let index = 0; index <= 4; index += 1) {
      const y = margin.top + plotHeight * index / 4;
      svg.appendChild(svgElement("line", {
        x1: margin.left, y1: y,
        x2: width - margin.right, y2: y,
        stroke: "#e2e8f0",
      }));
      const label = svgElement("text", {
        x: margin.left - 7, y: y + 4,
        "text-anchor": "end", "font-size": 10, fill: "#64748b",
      });
      label.textContent = Number(
        (maximum * (4 - index) / 4).toFixed(2)).toString();
      svg.appendChild(label);
    }
    const step = plotWidth / Math.max(1, data.length);
    if (elements.chartType.value === "bar") {
      data.forEach((item, index) => {
        const barHeight = item.value / maximum * plotHeight;
        const barWidth = Math.min(30, step * .62);
        const x = margin.left + index * step + (step - barWidth) / 2;
        const rect = svgElement("rect", {
          x,
          y: margin.top + plotHeight - barHeight,
          width: barWidth,
          height: barHeight,
          rx: 4,
          fill: palette[index % palette.length],
        });
        const title = svgElement("title");
        title.textContent = `${item.label}: ${item.value}`;
        rect.appendChild(title);
        svg.appendChild(rect);
      });
    } else {
      const points = data.map((item, index) => ({
        x: margin.left + index * step + step / 2,
        y: margin.top + plotHeight - item.value / maximum * plotHeight,
      }));
      svg.appendChild(svgElement("polyline", {
        points: points.map(point => `${point.x},${point.y}`).join(" "),
        fill: "none",
        stroke: "#0f766e",
        "stroke-width": 3,
        "stroke-linejoin": "round",
      }));
      points.forEach((point, index) => {
        const circle = svgElement("circle", {
          cx: point.x, cy: point.y, r: 4,
          fill: "#0f766e", stroke: "#f8fafc", "stroke-width": 2,
        });
        const title = svgElement("title");
        title.textContent = `${data[index].label}: ${data[index].value}`;
        circle.appendChild(title);
        svg.appendChild(circle);
      });
    }
    data.forEach((item, index) => {
      const x = margin.left + index * step + step / 2;
      const label = svgElement("text", {
        x,
        y: height - margin.bottom + 18,
        "text-anchor": "end",
        "font-size": 10,
        fill: "#64748b",
        transform: `rotate(-35 ${x} ${height - margin.bottom + 18})`,
      });
      label.textContent = item.label.slice(0, 13);
      svg.appendChild(label);
    });
  }
  elements.chart.appendChild(svg);
  chartSvg = svg;
  for (const button of actions) button.disabled = false;
}

function csvCell(value) {
  const text = displayValue(value);
  return /[",\r\n]/.test(text)
    ? `"${text.replaceAll('"', '""')}"`
    : text;
}

function rowsToCsv(header, body) {
  return [
    header.map(csvCell).join(","),
    ...body.map(row => row.map(csvCell).join(",")),
  ].join("\r\n");
}

function markdownTable(header, body) {
  const escape = value =>
    displayValue(value).replaceAll("|", "\\|").replaceAll("\n", "<br>");
  return [
    `| ${header.map(escape).join(" | ")} |`,
    `| ${header.map(() => "---").join(" | ")} |`,
    ...body.slice(0, MAX_INSERT_ROWS).map(row =>
      `| ${row.map(escape).join(" | ")} |`),
  ].join("\n");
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

function svgText() {
  return new XMLSerializer().serializeToString(chartSvg);
}

async function savePng() {
  if (!chartSvg) return;
  const svgBlob = new Blob(
    [svgText()], { type: "image/svg+xml;charset=utf-8" });
  const url = URL.createObjectURL(svgBlob);
  const image = new Image();
  image.onload = () => {
    const canvas = document.createElement("canvas");
    canvas.width = 1040;
    canvas.height = 620;
    const context = canvas.getContext("2d");
    context.fillStyle = "#f8fafc";
    context.fillRect(0, 0, canvas.width, canvas.height);
    context.drawImage(image, 0, 0, canvas.width, canvas.height);
    URL.revokeObjectURL(url);
    canvas.toBlob(async blob => {
      if (!blob) return;
      const bytes = new Uint8Array(await blob.arrayBuffer());
      let binary = "";
      for (let offset = 0; offset < bytes.length; offset += 0x8000) {
        binary += String.fromCharCode(
          ...bytes.subarray(offset, offset + 0x8000));
      }
      bridge?.saveFile("data-chart.png", "image/png", btoa(binary));
      setStatus("已请求保存 PNG 图表");
    }, "image/png");
  };
  image.onerror = () => {
    URL.revokeObjectURL(url);
    setStatus("无法生成 PNG 图表", true);
  };
  image.src = url;
}

async function loadHostedDocument() {
  if (!bridge?.documentUrl || Number(bridge.documentSize) <= 0) return;
  try {
    const name = bridge.documentName || "data.csv";
    const extension = extensionOf(name);
    if (["json", "jsonl", "tsv"].includes(extension)) {
      const text = await readHostedDocumentText(bridge);
      const file = new File([text], name, { type: "text/plain" });
      await loadFile(file);
    } else if (["csv", "xlsx"].includes(extension)) {
      const bytes = await readHostedDocumentBytes(bridge);
      const mime = extension === "xlsx"
        ? "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"
        : "text/csv";
      await loadFile(new File([bytes], name, { type: mime }));
    }
  } catch (error) {
    setStatus(error.message || String(error), true);
  }
}

elements.openFile.addEventListener("click", () => elements.fileInput.click());
elements.fileInput.addEventListener("change", event => {
  const file = event.target.files?.[0];
  event.target.value = "";
  loadFile(file);
});
elements.sheets.addEventListener("change", () =>
  activateSheet(elements.sheets.value));
elements.search.addEventListener("input", () => {
  search = elements.search.value;
  renderTable();
  renderGroup();
  renderChart();
});
elements.resetSort.addEventListener("click", () => {
  sortColumn = -1;
  sortDirection = 1;
  renderTable();
});
for (const select of [
  elements.groupColumn,
  elements.metricColumn,
  elements.aggregate,
  elements.chartType,
]) {
  select.addEventListener("change", () => {
    renderGroup();
    renderChart();
  });
}
elements.exportCsv.addEventListener("click", () => {
  bridge?.saveFile(
    "data-export.csv",
    "text/csv",
    base64Utf8(rowsToCsv(columns, filteredRows())));
  setStatus("已请求导出 CSV");
});
elements.exportMarkdown.addEventListener("click", () => {
  bridge?.insertMarkdown(
    markdownTable(columns, filteredRows()));
  setStatus("已请求插入 Markdown 表格");
});
elements.insertGroup.addEventListener("click", () => {
  if (!groupedRows.length) return;
  bridge?.insertMarkdown(markdownTable(groupHeaders, groupedRows));
  setStatus("已请求插入分组摘要");
});
elements.saveSvg.addEventListener("click", () => {
  if (!chartSvg) return;
  bridge?.saveFile(
    "data-chart.svg",
    "image/svg+xml",
    base64Utf8(svgText()));
  setStatus("已请求保存 SVG 图表");
});
elements.savePng.addEventListener("click", savePng);
elements.insertChart.addEventListener("click", () => {
  if (!chartSvg) return;
  bridge?.insertMarkdown(
    `![数据图表](data:image/svg+xml;base64,${base64Utf8(svgText())})`);
  setStatus("已请求插入图表");
});
window.addEventListener("dragover", event => event.preventDefault());
window.addEventListener("drop", event => {
  event.preventDefault();
  loadFile(event.dataTransfer?.files?.[0]);
});

initializeHost(host => {
  bridge = host;
  loadHostedDocument();
});
