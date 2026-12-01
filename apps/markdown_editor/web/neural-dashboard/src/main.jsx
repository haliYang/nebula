import React, {useEffect, useMemo, useState} from "react";
import {createRoot} from "react-dom/client";
import {Home} from "./Home";
import {buildGraphFromPayload, forceLayout} from "./graph";
import "./neural.css";

const emptyPayload = {nodes: [], edges: [], scannedNotes: 0};
const defaultTheme = {
  dark: true,
  background: "#08090a",
  surface: "#17191b",
  text: "#f2f3f1",
  muted: "#919897",
  border: "#3b4240",
  accent: "#d9d3c1",
  accentSecondary: "#c6a866"
};

function setThemeVariables(theme) {
  const root = document.documentElement;
  root.style.setProperty("--bg", theme.background || defaultTheme.background);
  root.style.setProperty("--surface", theme.surface || defaultTheme.surface);
  root.style.setProperty("--text", theme.text || defaultTheme.text);
  root.style.setProperty("--text-2", theme.muted || defaultTheme.muted);
  root.style.setProperty("--muted", theme.muted || defaultTheme.muted);
  root.style.setProperty("--line", theme.border || defaultTheme.border);
  root.style.setProperty("--accent", theme.accent || defaultTheme.accent);
  root.style.setProperty("--accent-2", theme.accentSecondary || defaultTheme.accentSecondary);
}

function App() {
  const [payload, setPayload] = useState(emptyPayload);
  const [theme, setTheme] = useState(defaultTheme);
  const [focus, setFocus] = useState({mod: null, sel: null});
  const graph = useMemo(() => buildGraphFromPayload(payload), [payload]);
  const layout = useMemo(() => forceLayout(graph), [graph]);
  const reduced = useMemo(
    () => window.matchMedia?.("(prefers-reduced-motion: reduce)").matches || false,
    []
  );
  const themeStyle = {
    "--bg": theme.background || defaultTheme.background,
    "--bg-2": theme.surface || defaultTheme.surface,
    "--glass": "rgba(34,36,36,.52)",
    "--glass-strong": "rgba(15,17,18,.9)",
    "--line": theme.border || defaultTheme.border,
    "--line-2": theme.accent || defaultTheme.accent,
    "--text": theme.text || defaultTheme.text,
    "--text-2": theme.muted || defaultTheme.muted,
    "--muted": theme.muted || defaultTheme.muted,
    "--gold": theme.accent || defaultTheme.accent,
    "--rose": theme.accentSecondary || defaultTheme.accentSecondary,
    "--mint": theme.accent || defaultTheme.accent,
    "--lav": theme.accentSecondary || defaultTheme.accentSecondary,
    "--cyan": theme.accentSecondary || defaultTheme.accentSecondary
  };

  useEffect(() => setThemeVariables(theme), [theme]);
  useEffect(() => {
    window.NebulaGraph = {
      setData(nextPayload, nextTheme) {
        setPayload(nextPayload || emptyPayload);
        if (nextTheme) setTheme({...defaultTheme, ...nextTheme});
        setFocus({mod: null, sel: null});
      },
      setTheme(nextTheme) {
        setTheme({...defaultTheme, ...(nextTheme || {})});
      }
    };
    window.__NEBULA_NEURAL_READY__ = true;
    return () => {
      delete window.NebulaGraph;
      delete window.__NEBULA_NEURAL_READY__;
    };
  }, []);

  const onAction = action => {
    if (action?.type === "open" && action.path) {
      window.location.href =
        "nebula-graph-open:" + encodeURIComponent(action.path);
    }
  };

  return <div className="neural page-home neural-embedded" style={themeStyle}>
    <Home
      graph={graph}
      layout={layout}
      focus={focus}
      setFocus={setFocus}
      onAction={onAction}
      onAbout={() => {}}
      reduced={reduced}
    />
  </div>;
}

createRoot(document.getElementById("root")).render(<App/>);
