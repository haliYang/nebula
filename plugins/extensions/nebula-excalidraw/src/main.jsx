import React, { useEffect, useMemo, useRef, useState } from "react";
import { createRoot } from "react-dom/client";
import {
  Excalidraw,
  exportToBlob,
  exportToSvg,
  restoreElements,
  serializeAsJSON,
} from "@excalidraw/excalidraw";
import {
  initializeHost,
  readHostedDocumentText,
} from "../../shared/host-document.js";
import "@excalidraw/excalidraw/index.css";
import "./style.css";

const STORAGE_KEY = "nebula-excalidraw-scene-v1";
const APP_NAME = "Nebula Excalidraw";

function bytesToBase64(bytes) {
  let binary = "";
  const chunk = 0x8000;
  for (let offset = 0; offset < bytes.length; offset += chunk) {
    binary += String.fromCharCode(...bytes.subarray(offset, offset + chunk));
  }
  return btoa(binary);
}

function textToBase64(text) {
  return bytesToBase64(new TextEncoder().encode(text));
}

function blobToDataUrl(blob) {
  return new Promise((resolve, reject) => {
    const reader = new FileReader();
    reader.onload = () => resolve(String(reader.result || ""));
    reader.onerror = () => reject(reader.error);
    reader.readAsDataURL(blob);
  });
}

function loadStoredScene() {
  try {
    const raw = window.localStorage.getItem(STORAGE_KEY);
    if (!raw) return null;
    const value = JSON.parse(raw);
    if (!Array.isArray(value.elements)) return null;
    return {
      elements: restoreElements(value.elements, null, null),
      appState: value.appState || {},
      files: value.files || {},
      scrollToContent: true,
    };
  } catch {
    return null;
  }
}

function App() {
  const apiRef = useRef(null);
  const saveTimer = useRef(0);
  const fileInput = useRef(null);
  const sceneRef = useRef(loadStoredScene());
  const pendingHostedScene = useRef(null);
  const hostedDocument = useRef(false);
  const [status, setStatus] = useState("官方 Excalidraw · 本地沙箱");
  const [theme, setTheme] = useState(
    window.matchMedia("(prefers-color-scheme: dark)").matches
      ? "dark"
      : "light");

  useEffect(() => {
    const media = window.matchMedia("(prefers-color-scheme: dark)");
    const update = () => setTheme(media.matches ? "dark" : "light");
    media.addEventListener?.("change", update);
    return () => media.removeEventListener?.("change", update);
  }, []);

  useEffect(() => {
    initializeHost(host => {
      window.nebula = host;
      loadHostedScene(host);
    });
    return () => window.clearTimeout(saveTimer.current);
  }, []);

  const initialData = useMemo(() => sceneRef.current || {
    elements: [],
    appState: {
      viewBackgroundColor: theme === "dark" ? "#11151d" : "#ffffff",
    },
    files: {},
  }, [theme]);

  function currentScene() {
    const elements = apiRef.current?.getSceneElements?.() || [];
    const appState = apiRef.current?.getAppState?.() || {};
    const files = apiRef.current?.getFiles?.() || {};
    return { elements, appState, files };
  }

  function persistScene(elements, appState, files) {
    if (hostedDocument.current) return;
    const scene = {
      elements,
      appState: {
        viewBackgroundColor: appState.viewBackgroundColor,
        gridSize: appState.gridSize,
        gridModeEnabled: appState.gridModeEnabled,
        currentItemStrokeColor: appState.currentItemStrokeColor,
        currentItemBackgroundColor: appState.currentItemBackgroundColor,
        currentItemStrokeWidth: appState.currentItemStrokeWidth,
      },
      files: Object.fromEntries(
        Object.entries(files || {}).map(([key, file]) => [
          key,
          {
            id: file.id,
            mimeType: file.mimeType,
            dataURL: file.dataURL,
            created: file.created,
          },
        ])),
    };
    try {
      window.localStorage.setItem(STORAGE_KEY, JSON.stringify(scene));
    } catch {
      setStatus("场景较大，自动保存失败，请保存 .excalidraw 文件");
    }
  }

  function applySceneValue(value, name) {
    if (!Array.isArray(value.elements)) {
      throw new Error("不是有效的 Excalidraw 场景");
    }
    const scene = {
      elements: restoreElements(value.elements, null, null),
      appState: value.appState || {},
      files: value.files || {},
    };
    pendingHostedScene.current = {
      scene,
      name: name || "drawing.excalidraw",
    };
    applyPendingHostedScene();
  }

  function applyPendingHostedScene() {
    const pending = pendingHostedScene.current;
    const api = apiRef.current;
    if (!pending || !api) return;
    pendingHostedScene.current = null;
    api.updateScene(pending.scene);
    try {
      api.scrollToContent?.(pending.scene.elements, {
        fitToContent: true,
      });
    } catch {
      // A scene can still be displayed if fit-to-content is unavailable.
    }
    setStatus(`已打开 ${pending.name}`);
  }

  async function loadHostedScene(host) {
    if (!host?.documentUrl || Number(host.documentSize || 0) <= 0) {
      return;
    }
    hostedDocument.current = true;
    setStatus("正在打开 Excalidraw 场景…");
    try {
      const text = await readHostedDocumentText(host);
      applySceneValue(JSON.parse(text || "{}"), host.documentName);
    } catch (error) {
      setStatus(`打开失败：${error?.message || error}`);
    }
  }

  function handleChange(elements, appState, files) {
    window.clearTimeout(saveTimer.current);
    saveTimer.current = window.setTimeout(
      () => persistScene(elements, appState, files),
      500);
  }

  function requireBridge() {
    if (!window.nebula) {
      setStatus("宿主桥接尚未就绪");
      return false;
    }
    return true;
  }

  function saveScene() {
    if (!requireBridge()) return;
    const scene = currentScene();
    const serialized = serializeAsJSON(
      scene.elements, scene.appState, scene.files, "local");
    const documentName = window.nebula.documentName
      || "drawing.excalidraw";
    window.nebula.saveFile(
      documentName.replace(/\.excalidraw$/i, "") + ".excalidraw",
      "application/json",
      textToBase64(serialized));
    setStatus("已请求保存 .excalidraw");
  }

  async function exportPng() {
    if (!requireBridge()) return;
    try {
      const scene = currentScene();
      const blob = await exportToBlob({
        elements: scene.elements,
        appState: {
          ...scene.appState,
          exportWithDarkMode: theme === "dark",
        },
        files: scene.files,
        mimeType: "image/png",
      });
      const bytes = new Uint8Array(await blob.arrayBuffer());
      window.nebula.saveFile(
        "drawing.png", "image/png", bytesToBase64(bytes));
      setStatus("已请求导出 PNG");
    } catch (error) {
      setStatus(`PNG 导出失败：${error?.message || error}`);
    }
  }

  async function insertSvg() {
    if (!requireBridge()) return;
    try {
      const scene = currentScene();
      const svg = await exportToSvg({
        elements: scene.elements,
        appState: {
          ...scene.appState,
          exportWithDarkMode: theme === "dark",
        },
        files: scene.files,
      });
      const markup = new XMLSerializer().serializeToString(svg);
      window.nebula.insertMarkdown(
        `![Excalidraw](data:image/svg+xml;base64,${textToBase64(markup)})`);
      setStatus("已请求插入当前 Markdown");
    } catch (error) {
      setStatus(`SVG 生成失败：${error?.message || error}`);
    }
  }

  async function copyPng() {
    if (!requireBridge()) return;
    try {
      const scene = currentScene();
      const blob = await exportToBlob({
        elements: scene.elements,
        appState: scene.appState,
        files: scene.files,
        mimeType: "image/png",
      });
      const dataUrl = await blobToDataUrl(blob);
      const link = document.createElement("a");
      link.href = dataUrl;
      link.download = "drawing.png";
      window.nebula.copyText(dataUrl);
      setStatus("PNG Data URL 已复制");
    } catch (error) {
      setStatus(`复制失败：${error?.message || error}`);
    }
  }

  function openScene(event) {
    const file = event.target.files?.[0];
    event.target.value = "";
    if (!file) return;
    const reader = new FileReader();
    reader.onload = () => {
      try {
        const value = JSON.parse(String(reader.result || "{}"));
        if (!Array.isArray(value.elements)) {
          throw new Error("不是有效的 Excalidraw 场景");
        }
        const elements = restoreElements(value.elements, null, null);
        apiRef.current?.updateScene({
          elements,
          appState: value.appState || {},
          files: value.files || {},
        });
        setStatus(`已打开 ${file.name}`);
      } catch (error) {
        setStatus(`打开失败：${error?.message || error}`);
      }
    };
    reader.readAsText(file);
  }

  return (
    <main className="shell">
      <header className="toolbar">
        <strong>{APP_NAME}</strong>
        <span className="status">{status}</span>
        <span className="spacer" />
        <input
          ref={fileInput}
          className="hidden-input"
          type="file"
          accept=".excalidraw,application/json"
          onChange={openScene}
        />
        <button onClick={() => fileInput.current?.click()}>打开</button>
        <button onClick={saveScene}>保存场景</button>
        <button onClick={exportPng}>导出 PNG</button>
        <button onClick={copyPng}>复制 PNG</button>
        <button className="primary" onClick={insertSvg}>
          插入 Markdown
        </button>
      </header>
      <section className="canvas">
        <Excalidraw
          initialData={initialData}
          theme={theme}
          onChange={handleChange}
          excalidrawAPI={api => {
            apiRef.current = api;
            applyPendingHostedScene();
          }}
        />
      </section>
    </main>
  );
}

createRoot(document.getElementById("root")).render(<App />);
