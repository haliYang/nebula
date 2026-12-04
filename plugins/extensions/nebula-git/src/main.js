import { initializeHost } from "../../shared/host-document.js";
import "./style.css";

const commitsElement = document.getElementById("commits");
const commitCount = document.getElementById("commitCount");
const fileLabel = document.getElementById("fileLabel");
const status = document.getElementById("status");
const commitTitle = document.getElementById("commitTitle");
const diffElement = document.getElementById("diff");
const restoreButton = document.getElementById("restore");
const workingButton = document.getElementById("working");
const refreshButton = document.getElementById("refresh");

let bridge = null;
let commits = [];
let selectedCommit = null;
let selectedMode = "none";
let requestSequence = 0;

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

function requestGit(operation, argumentsObject = {}) {
  if (!bridge) {
    return Promise.reject(new Error("Git 宿主桥接不可用"));
  }
  const requestId = `git-${Date.now()}-${requestSequence++}`;
  return new Promise((resolve, reject) => {
    const handler = (id, resultJson, error) => {
      if (id !== requestId) return;
      bridge.gitOperationFinished.disconnect(handler);
      if (error) {
        reject(new Error(error));
        return;
      }
      try {
        resolve(JSON.parse(resultJson || "{}"));
      } catch (parseError) {
        reject(new Error(`Git 返回数据无效：${parseError.message}`));
      }
    };
    bridge.gitOperationFinished.connect(handler);
    bridge.requestGitOperation(
      requestId,
      operation,
      JSON.stringify(argumentsObject));
  });
}

function parseHistory(content) {
  return String(content || "")
    .split(/\r?\n/)
    .filter(Boolean)
    .map(line => {
      const [sha, shortSha, author, date, subject] =
        line.split("\u001f");
      return { sha, shortSha, author, date, subject };
    })
    .filter(item => item.sha);
}

function formatDate(value) {
  const date = new Date(value);
  if (Number.isNaN(date.getTime())) return value || "";
  return new Intl.DateTimeFormat("zh-CN", {
    year: "numeric",
    month: "2-digit",
    day: "2-digit",
    hour: "2-digit",
    minute: "2-digit",
  }).format(date);
}

function renderCommits() {
  commitsElement.innerHTML = "";
  commitCount.textContent = `${commits.length} 条`;
  if (!commits.length) {
    const empty = document.createElement("div");
    empty.className = "list-empty";
    empty.textContent = "当前文档还没有提交记录";
    commitsElement.appendChild(empty);
    return;
  }
  for (const commit of commits) {
    const button = document.createElement("button");
    button.type = "button";
    button.className = "commit";
    button.dataset.sha = commit.sha;
    const title = document.createElement("span");
    title.className = "subject";
    title.textContent = commit.subject || "(无提交说明)";
    const meta = document.createElement("span");
    meta.className = "meta";
    meta.textContent =
      `${commit.shortSha} · ${commit.author || "未知作者"} · ${formatDate(commit.date)}`;
    button.append(title, meta);
    button.addEventListener("click", () => selectCommit(commit));
    commitsElement.appendChild(button);
  }
  highlightSelection();
}

function highlightSelection() {
  for (const button of commitsElement.querySelectorAll(".commit")) {
    button.classList.toggle(
      "selected",
      selectedMode === "commit"
        && button.dataset.sha === selectedCommit?.sha);
  }
  workingButton.classList.toggle(
    "selected", selectedMode === "working");
}

function renderDiff(text, emptyMessage) {
  const content = String(text || "");
  if (!content.trim()) {
    diffElement.className = "diff empty-diff";
    diffElement.innerHTML = "";
    const empty = document.createElement("div");
    empty.className = "empty-state";
    empty.textContent = emptyMessage;
    diffElement.appendChild(empty);
    return;
  }
  diffElement.className = "diff";
  diffElement.innerHTML = "";
  const lines = content.replace(/\r\n?/g, "\n").split("\n");
  const fragment = document.createDocumentFragment();
  for (const line of lines) {
    const row = document.createElement("div");
    row.className = "diff-line";
    if (line.startsWith("+") && !line.startsWith("+++")) {
      row.classList.add("addition");
    } else if (line.startsWith("-") && !line.startsWith("---")) {
      row.classList.add("deletion");
    } else if (line.startsWith("@@")) {
      row.classList.add("hunk");
    } else if (line.startsWith("diff ") || line.startsWith("index ")) {
      row.classList.add("metadata");
    }
    row.textContent = line || " ";
    fragment.appendChild(row);
  }
  diffElement.appendChild(fragment);
}

async function selectCommit(commit) {
  selectedCommit = commit;
  selectedMode = "commit";
  restoreButton.disabled = false;
  commitTitle.textContent =
    `${commit.shortSha} · ${commit.subject || "(无提交说明)"}`;
  setStatus("正在读取版本差异…");
  highlightSelection();
  try {
    const result = await requestGit("diff", { sha: commit.sha });
    renderDiff(
      result.content,
      "该提交没有修改当前文档，或差异为空。");
    setStatus(`已载入 ${commit.shortSha}`);
  } catch (error) {
    renderDiff("", error.message);
    setStatus(error.message, true);
  }
}

async function showWorkingDiff() {
  selectedCommit = null;
  selectedMode = "working";
  restoreButton.disabled = true;
  commitTitle.textContent = "未提交改动";
  highlightSelection();
  setStatus("正在读取未提交改动…");
  try {
    const result = await requestGit("working-diff");
    renderDiff(
      result.content,
      "当前文档没有未提交改动。");
    setStatus("已载入工作区差异");
  } catch (error) {
    renderDiff("", error.message);
    setStatus(error.message, true);
  }
}

async function loadHistory() {
  if (!bridge) return;
  fileLabel.textContent = bridge.documentName || "";
  refreshButton.disabled = true;
  setStatus("正在读取 Git 历史…");
  try {
    const result = await requestGit("history", { limit: 100 });
    commits = parseHistory(result.content);
    renderCommits();
    setStatus(
      commits.length
        ? `仓库：${result.repository}`
        : "当前文档没有提交记录",
      false);
    if (commits.length) {
      await selectCommit(commits[0]);
    }
  } catch (error) {
    commits = [];
    renderCommits();
    commitTitle.textContent = "无法读取 Git 历史";
    renderDiff("", error.message);
    setStatus(error.message, true);
  } finally {
    refreshButton.disabled = false;
  }
}

async function restoreSelectedVersion() {
  if (!selectedCommit) return;
  restoreButton.disabled = true;
  setStatus("正在读取历史版本…");
  try {
    const result = await requestGit(
      "version", { sha: selectedCommit.sha });
    const name = bridge.documentName || "document.md";
    const extensionMatch = name.match(/(\.[^.]+)$/);
    const extension = extensionMatch?.[1] || "";
    const stem = extension ? name.slice(0, -extension.length) : name;
    bridge.saveFile(
      `${stem}.${selectedCommit.shortSha}${extension}`,
      "text/plain",
      base64Utf8(result.content));
    setStatus(`已请求另存 ${selectedCommit.shortSha} 版本`);
  } catch (error) {
    setStatus(error.message, true);
  } finally {
    restoreButton.disabled = !selectedCommit;
  }
}

refreshButton.addEventListener("click", loadHistory);
workingButton.addEventListener("click", showWorkingDiff);
restoreButton.addEventListener("click", restoreSelectedVersion);

initializeHost(host => {
  bridge = host;
  loadHistory();
});
