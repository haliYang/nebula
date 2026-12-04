import {
  initializeHost,
  readHostedDocumentBytes,
} from "../../shared/host-document.js";
import "./style.css";

const canvas = document.getElementById("canvas");
const context = canvas.getContext("2d");
const empty = document.getElementById("empty");
const status = document.getElementById("status");
const fileInput = document.getElementById("file");
const tool = document.getElementById("tool");
const color = document.getElementById("color");
const width = document.getElementById("width");
const textInput = document.getElementById("text");
const MAX_SOURCE_BYTES = 48 * 1024 * 1024;
const MAX_DIMENSION = 4096;

let bridge = null;
let image = null;
let imageName = "annotated.png";
let shapes = [];
let activeShape = null;
let scale = 1;

function setStatus(message, error = false) {
  status.textContent = message;
  status.dataset.error = error ? "true" : "false";
}

function base64FromBytes(bytes) {
  let binary = "";
  for (let offset = 0; offset < bytes.length; offset += 0x8000) {
    binary += String.fromCharCode(
      ...bytes.subarray(offset, offset + 0x8000));
  }
  return btoa(binary);
}

function resizeCanvas() {
  if (!image) return;
  const maxWidth = Math.max(320, canvas.parentElement.clientWidth - 24);
  const maxHeight = Math.max(240, canvas.parentElement.clientHeight - 24);
  scale = Math.min(
    1,
    maxWidth / image.naturalWidth,
    maxHeight / image.naturalHeight);
  canvas.width = Math.max(1, Math.round(image.naturalWidth * scale));
  canvas.height = Math.max(1, Math.round(image.naturalHeight * scale));
  canvas.style.width = `${canvas.width}px`;
  canvas.style.height = `${canvas.height}px`;
  redraw();
}

function redraw() {
  context.clearRect(0, 0, canvas.width, canvas.height);
  if (!image) return;
  context.drawImage(image, 0, 0, canvas.width, canvas.height);
  for (const shape of shapes) drawShape(shape);
  if (activeShape) drawShape(activeShape);
}

function drawArrow(shape) {
  const [start, end] = shape.points;
  context.beginPath();
  context.moveTo(start.x, start.y);
  context.lineTo(end.x, end.y);
  context.stroke();
  const angle = Math.atan2(
    end.y - start.y, end.x - start.x);
  const size = Math.max(10, shape.width * 3);
  context.beginPath();
  context.moveTo(end.x, end.y);
  context.lineTo(
    end.x - size * Math.cos(angle - Math.PI / 6),
    end.y - size * Math.sin(angle - Math.PI / 6));
  context.lineTo(
    end.x - size * Math.cos(angle + Math.PI / 6),
    end.y - size * Math.sin(angle + Math.PI / 6));
  context.closePath();
  context.fillStyle = shape.color;
  context.fill();
}

function drawShape(shape) {
  context.save();
  context.strokeStyle = shape.color;
  context.fillStyle = shape.color;
  context.lineWidth = shape.width;
  context.lineCap = "round";
  context.lineJoin = "round";
  if (shape.type === "rectangle") {
    const [start, end] = shape.points;
    context.strokeRect(
      start.x, start.y,
      end.x - start.x, end.y - start.y);
  } else if (shape.type === "arrow") {
    drawArrow(shape);
  } else if (shape.type === "pen") {
    context.beginPath();
    context.moveTo(shape.points[0].x, shape.points[0].y);
    for (const point of shape.points.slice(1)) {
      context.lineTo(point.x, point.y);
    }
    context.stroke();
  } else if (shape.type === "text") {
    context.font =
      `${Math.max(16, shape.width * 5)}px "Segoe UI", sans-serif`;
    context.fillText(shape.text, shape.points[0].x, shape.points[0].y);
  }
  context.restore();
}

function pointer(event) {
  const rect = canvas.getBoundingClientRect();
  return {
    x: (event.clientX - rect.left) * canvas.width / rect.width,
    y: (event.clientY - rect.top) * canvas.height / rect.height,
  };
}

canvas.addEventListener("pointerdown", event => {
  if (!image || event.button !== 0) return;
  canvas.setPointerCapture(event.pointerId);
  const point = pointer(event);
  const type = tool.value;
  activeShape = {
    type,
    color: color.value,
    width: Number(width.value),
    text: textInput.value || "标注",
    points: type === "pen" ? [point] : [point, point],
  };
  if (type === "text") {
    shapes.push(activeShape);
    activeShape = null;
    redraw();
  }
});
canvas.addEventListener("pointermove", event => {
  if (!activeShape) return;
  const point = pointer(event);
  if (activeShape.type === "pen") {
    activeShape.points.push(point);
  } else {
    activeShape.points[1] = point;
  }
  redraw();
});
canvas.addEventListener("pointerup", event => {
  if (!activeShape) return;
  canvas.releasePointerCapture(event.pointerId);
  activeShape.points[activeShape.points.length - 1] = pointer(event);
  shapes.push(activeShape);
  activeShape = null;
  redraw();
});
canvas.addEventListener("pointercancel", () => {
  activeShape = null;
  redraw();
});

function openImageFromBlob(blob, name) {
  const url = URL.createObjectURL(blob);
  const loaded = new Image();
  loaded.onload = () => {
    image = loaded;
    imageName = (name || "image").replace(/\.[^.]+$/, "") + "-annotated.png";
    shapes = [];
    empty.classList.add("hidden");
    resizeCanvas();
    setStatus(`已加载 ${name || "图片"}`);
  };
  loaded.onerror = () => {
    URL.revokeObjectURL(url);
    setStatus("无法解析图片", true);
  };
  loaded.src = url;
}

async function loadHostedImage() {
  if (!bridge?.documentUrl || Number(bridge.documentSize) <= 0) return;
  try {
    const bytes = await readHostedDocumentBytes(bridge);
    if (bytes.length > MAX_SOURCE_BYTES) {
      throw new Error("图片超过 48 MB");
    }
    const blob = new Blob([bytes]);
    openImageFromBlob(blob, bridge.documentName || "image");
  } catch (error) {
    setStatus(error.message || String(error), true);
  }
}

function exportBytes(type = "image/png", quality) {
  return new Promise(resolve => {
    canvas.toBlob(
      blob => {
        if (!blob) {
          resolve(null);
          return;
        }
        blob.arrayBuffer().then(buffer =>
          resolve(new Uint8Array(buffer)));
      },
      type,
      quality);
  });
}

document.getElementById("undo").addEventListener("click", () => {
  shapes.pop();
  redraw();
});
document.getElementById("clear").addEventListener("click", () => {
  shapes = [];
  redraw();
});
document.getElementById("open")
  .addEventListener("click", () => fileInput.click());
fileInput.addEventListener("change", event => {
  const file = event.target.files?.[0];
  event.target.value = "";
  if (file) openImageFromBlob(file, file.name);
});
document.getElementById("save").addEventListener("click", async () => {
  if (!bridge || !image) return;
  const bytes = await exportBytes("image/png");
  if (bytes) {
    bridge.saveFile(
      imageName, "image/png", base64FromBytes(bytes));
    setStatus("已请求保存 PNG");
  }
});
document.getElementById("insert").addEventListener("click", async () => {
  if (!bridge || !image) return;
  const bytes = await exportBytes("image/jpeg", 0.85);
  if (!bytes || bytes.length > 1.8 * 1024 * 1024) {
    setStatus("标注图片过大，请先保存 PNG", true);
    return;
  }
  bridge.insertMarkdown(
    `![图片标注](data:image/jpeg;base64,${base64FromBytes(bytes)})`);
  setStatus("已请求插入 Markdown");
});
window.addEventListener("resize", resizeCanvas);

initializeHost(host => {
  bridge = host;
  loadHostedImage();
});
