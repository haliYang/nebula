import { initializeHost } from "../../shared/host-document.js";
import "./style.css";

const days = document.getElementById("days");
const monthTitle = document.getElementById("monthTitle");
const selectedDate = document.getElementById("selectedDate");
const note = document.getElementById("note");
const noteStatus = document.getElementById("noteStatus");
const status = document.getElementById("status");
const STORAGE_FILE = "calendar.json";

let bridge = null;
let viewDate = new Date();
let selectedKey = localDateKey(new Date());
let entries = {};

function localDateKey(date) {
  const year = date.getFullYear();
  const month = String(date.getMonth() + 1).padStart(2, "0");
  const day = String(date.getDate()).padStart(2, "0");
  return `${year}-${month}-${day}`;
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

function saveEntries() {
  if (!bridge) return;
  bridge.writeStorage(
    STORAGE_FILE,
    base64Utf8(JSON.stringify({ entries })));
}

function restoreEntries() {
  if (!bridge) return;
  const requestId = `calendar-${Date.now()}`;
  const handler = (id, base64, error) => {
    if (id !== requestId) return;
    bridge.storageReadFinished.disconnect(handler);
    if (error || !base64) return;
    try {
      const value = JSON.parse(utf8Base64(base64));
      if (value.entries && typeof value.entries === "object") {
        entries = value.entries;
        renderMonth();
        selectDate(selectedKey);
      }
    } catch {
      // Ignore invalid storage.
    }
  };
  bridge.storageReadFinished.connect(handler);
  bridge.readStorage(requestId, STORAGE_FILE);
}

function setStatus(message, error = false) {
  status.textContent = message;
  status.dataset.error = error ? "true" : "false";
}

function renderMonth() {
  const year = viewDate.getFullYear();
  const month = viewDate.getMonth();
  monthTitle.textContent =
    `${year} 年 ${month + 1} 月`;
  days.innerHTML = "";
  const first = new Date(year, month, 1);
  const mondayOffset = (first.getDay() + 6) % 7;
  const firstCell = new Date(year, month, 1 - mondayOffset);
  for (let index = 0; index < 42; index += 1) {
    const date = new Date(
      firstCell.getFullYear(),
      firstCell.getMonth(),
      firstCell.getDate() + index);
    const key = localDateKey(date);
    const button = document.createElement("button");
    button.className = "day";
    button.dataset.date = key;
    button.classList.toggle("outside", date.getMonth() !== month);
    button.classList.toggle("today", key === localDateKey(new Date()));
    button.classList.toggle("selected", key === selectedKey);
    const text = document.createElement("span");
    text.textContent = String(date.getDate());
    const dot = document.createElement("i");
    dot.classList.toggle(
      "has-note", Boolean(entries[key]?.trim()));
    button.append(text, dot);
    button.addEventListener("click", () => selectDate(key));
    days.appendChild(button);
  }
}

function selectDate(key) {
  selectedKey = key;
  selectedDate.textContent = key;
  note.value = entries[key] || "";
  noteStatus.textContent =
    note.value.trim() ? "已有笔记" : "空白";
  renderMonth();
}

note.addEventListener("input", () => {
  entries[selectedKey] = note.value;
  noteStatus.textContent = "已保存";
  saveEntries();
  renderMonth();
});

document.getElementById("previous").addEventListener("click", () => {
  viewDate = new Date(
    viewDate.getFullYear(), viewDate.getMonth() - 1, 1);
  renderMonth();
});
document.getElementById("next").addEventListener("click", () => {
  viewDate = new Date(
    viewDate.getFullYear(), viewDate.getMonth() + 1, 1);
  renderMonth();
});
document.getElementById("today").addEventListener("click", () => {
  const today = new Date();
  viewDate = today;
  selectDate(localDateKey(today));
});
document.getElementById("insert").addEventListener("click", () => {
  if (!bridge) return;
  const content = note.value.trim();
  if (!content) {
    setStatus("当前日期没有笔记", true);
    return;
  }
  bridge.insertMarkdown(
    `## ${selectedKey} 日记\n\n${content}\n`);
  setStatus("已请求插入当前笔记");
});

initializeHost(host => {
  bridge = host;
  restoreEntries();
});
renderMonth();
selectDate(selectedKey);
