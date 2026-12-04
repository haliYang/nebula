import {
  initializeHost,
  readHostedDocumentText,
} from "../../shared/host-document.js";
import "./style.css";

const board = document.getElementById("board");
const status = document.getElementById("status");
const STORAGE_FILE = "kanban.json";
const COLUMN_DEFINITIONS = [
  { id: "todo", title: "待处理", heading: "待处理" },
  { id: "doing", title: "进行中", heading: "进行中" },
  { id: "done", title: "已完成", heading: "已完成" },
];

let bridge = null;
let hostDocument = null;
let columns = {
  todo: [{ text: "设计插件 API", done: false }],
  doing: [{ text: "实现 Markdown 工具", done: false }],
  done: [{ text: "实现扩展中心", done: true }],
};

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

function saveBoard() {
  if (!bridge) return;
  bridge.writeStorage(
    STORAGE_FILE,
    base64Utf8(JSON.stringify({ columns })));
}

function restoreBoard() {
  if (!bridge) return;
  const requestId = `kanban-draft-${Date.now()}`;
  const handler = (id, base64, error) => {
    if (id !== requestId) return;
    bridge.storageReadFinished.disconnect(handler);
    if (error || !base64 || hostDocument) return;
    try {
      const value = JSON.parse(utf8Base64(base64));
      if (value.columns) {
        columns = {
          todo: Array.isArray(value.columns.todo)
            ? value.columns.todo : [],
          doing: Array.isArray(value.columns.doing)
            ? value.columns.doing : [],
          done: Array.isArray(value.columns.done)
            ? value.columns.done : [],
        };
        render();
      }
    } catch {
      // Ignore invalid drafts.
    }
  };
  bridge.storageReadFinished.connect(handler);
  bridge.readStorage(requestId, STORAGE_FILE);
}

function normalizeHeading(text) {
  return text
    .replace(/^#+\s*/, "")
    .trim()
    .toLowerCase();
}

function columnForHeading(heading) {
  if (/done|完成|已完成/.test(heading)) return "done";
  if (/doing|progress|进行|处理中/.test(heading)) return "doing";
  return "todo";
}

function parseTasks(markdown) {
  const parsed = { todo: [], doing: [], done: [] };
  let activeColumn = "todo";
  for (const line of markdown.split("\n")) {
    if (/^\s*#{1,6}\s+/.test(line)) {
      activeColumn = columnForHeading(normalizeHeading(line));
      continue;
    }
    const match = /^\s*[-*+]\s+\[([ xX>~])\]\s+(.+?)\s*$/.exec(line);
    if (!match) continue;
    const marker = match[1].toLowerCase();
    const target = marker === "x"
      ? "done"
      : (marker === ">" || marker === "~" ? "doing" : activeColumn);
    parsed[target].push({
      text: match[2],
      done: target === "done",
    });
  }
  return parsed;
}

function render() {
  board.innerHTML = "";
  for (const definition of COLUMN_DEFINITIONS) {
    const column = document.createElement("section");
    column.className = "column";
    column.dataset.column = definition.id;
    column.addEventListener("dragover", event => {
      event.preventDefault();
      column.classList.add("drag-over");
    });
    column.addEventListener("dragleave", () => {
      column.classList.remove("drag-over");
    });
    column.addEventListener("drop", event => {
      event.preventDefault();
      column.classList.remove("drag-over");
      moveCard(
        event.dataTransfer.getData("text/plain"),
        definition.id);
    });

    const heading = document.createElement("header");
    const title = document.createElement("strong");
    title.textContent = definition.title;
    const count = document.createElement("span");
    count.textContent = String(columns[definition.id].length);
    heading.append(title, count);
    column.appendChild(heading);

    const list = document.createElement("div");
    list.className = "cards";
    columns[definition.id].forEach((card, index) => {
      list.appendChild(renderCard(definition.id, index, card));
    });
    column.appendChild(list);

    const addForm = document.createElement("form");
    addForm.className = "add-card";
    const input = document.createElement("input");
    input.placeholder = "添加任务后回车";
    const add = document.createElement("button");
    add.textContent = "+";
    add.type = "submit";
    addForm.append(input, add);
    addForm.addEventListener("submit", event => {
      event.preventDefault();
      const text = input.value.trim();
      if (!text) return;
      columns[definition.id].push({
        text,
        done: definition.id === "done",
      });
      input.value = "";
      render();
      saveBoard();
    });
    column.appendChild(addForm);
    board.appendChild(column);
  }
}

function renderCard(columnId, index, card) {
  const element = document.createElement("article");
  element.className = "card";
  element.draggable = true;
  element.dataset.id = `${columnId}:${index}`;
  element.addEventListener("dragstart", event => {
    event.dataTransfer.setData("text/plain", element.dataset.id);
  });

  const checkbox = document.createElement("input");
  checkbox.type = "checkbox";
  checkbox.checked = Boolean(card.done);
  checkbox.addEventListener("change", () => {
    card.done = checkbox.checked;
    if (checkbox.checked && columnId !== "done") {
      columns[columnId].splice(index, 1);
      columns.done.push({ text: card.text, done: true });
    } else if (!checkbox.checked && columnId === "done") {
      columns.done.splice(index, 1);
      columns.todo.push({ text: card.text, done: false });
    }
    render();
    saveBoard();
  });

  const text = document.createElement("span");
  text.textContent = card.text;
  text.contentEditable = "true";
  text.addEventListener("blur", () => {
    const value = text.textContent.trim();
    if (value) card.text = value;
    saveBoard();
  });

  const remove = document.createElement("button");
  remove.type = "button";
  remove.textContent = "×";
  remove.title = "删除任务";
  remove.addEventListener("click", () => {
    columns[columnId].splice(index, 1);
    render();
    saveBoard();
  });
  element.append(checkbox, text, remove);
  return element;
}

function moveCard(id, targetColumn) {
  const [sourceColumn, indexText] = id.split(":");
  const index = Number(indexText);
  if (!columns[sourceColumn] || !columns[targetColumn]
      || !columns[sourceColumn][index]) {
    return;
  }
  const [card] = columns[sourceColumn].splice(index, 1);
  card.done = targetColumn === "done";
  columns[targetColumn].push(card);
  render();
  saveBoard();
}

function markdownTasks() {
  return COLUMN_DEFINITIONS.map(definition => {
    const tasks = columns[definition.id].map(card =>
      `- [${card.done ? "x" : " "}] ${card.text}`);
    return `## ${definition.heading}\n${tasks.join("\n")}`;
  }).join("\n\n") + "\n";
}

async function loadHostedDocument() {
  if (!bridge?.documentUrl || Number(bridge.documentSize) <= 0) {
    return;
  }
  try {
    hostDocument = await readHostedDocumentText(bridge);
    const parsed = parseTasks(hostDocument || "");
    if (Object.values(parsed).some(list => list.length)) {
      columns = parsed;
      render();
      saveBoard();
      setStatus("已从当前 Markdown 载入任务");
    }
  } catch (error) {
    setStatus(error.message || String(error), true);
  }
}

document.getElementById("insert").addEventListener("click", () => {
  if (!bridge) return;
  bridge.insertMarkdown(markdownTasks());
  setStatus("已请求插入 Markdown 任务");
});
document.getElementById("clearDone").addEventListener("click", () => {
  columns.done = [];
  render();
  saveBoard();
});

initializeHost(host => {
  bridge = host;
  restoreBoard();
  loadHostedDocument();
});
render();
