import {T} from "./theme";

export const KINDS = {
  core: {label: "知识库", en: "Knowledge base", color: T.kinds.core},
  folder: {label: "模块", en: "Module", color: T.kinds.folder},
  note: {label: "笔记", en: "Note", color: T.kinds.note},
  ghost: {label: "未创建", en: "Unresolved", color: T.kinds.ghost}
};
export const LINK_KINDS = {
  contain: "模块归属",
  wiki: "单向链接",
  mutual: "双向链接"
};
export const LINK_EN = {
  contain: "Contains",
  wiki: "One-way",
  mutual: "Mutual"
};
export const CONTENT = new Set(["note"]);

export const MODULES = [
  {id: "out", title: "出链", en: "Outgoing", kind: "note", angle: 180, icon: "works"},
  {id: "in", title: "入链", en: "Incoming", kind: "note", angle: 0, icon: "back"},
  {id: "deep", title: "二度关联", en: "Two-hop", kind: "note", angle: -90, icon: "link"},
  {id: "loose", title: "未连接", en: "Isolated", kind: "note", angle: 145, icon: "file"},
  {id: "all", title: "全部笔记", en: "All notes", kind: "note", angle: 35, icon: "methods"}
];

export const moduleOf = node =>
  MODULES.find(m => node?.modules?.includes(m.id)) || null;

export function moduleItems(graph, moduleId, limit = 14) {
  return graph.nodes
    .filter(n => n.kind === "note" && n.modules?.includes(moduleId))
    .sort((a, b) => a.title.localeCompare(b.title, "zh-CN"))
    .slice(0, limit);
}

const noteId = value => "note:" + value;

function readableTitle(value, path) {
  let title = String(value || "")
    .replace(/!\[[^\]]*\]\([^)]*\)/g, "")
    .replace(/\[([^\]]*)\]\([^)]*\)/g, "$1")
    .replace(/<[^>]+>/g, " ")
    .replace(/[`*_~]/g, "")
    .replace(/\s+/g, " ")
    .trim();
  if (!title || title.length > 96) {
    const segments = String(path || "").replace(/\\/g, "/").split("/").filter(Boolean);
    const file = segments.pop() || "未命名笔记";
    title = segments.pop() || file;
  }
  return title.length > 96 ? title.slice(0, 93) + "..." : title;
}

export function buildGraphFromPayload(payload = {}) {
  const sourceNodes = payload.nodes || [];
  const sourceEdges = payload.edges || [];
  const current =
    sourceNodes.find(n => n.current) || sourceNodes[0];
  const sourceMap = new Map(sourceNodes.map(n => [n.id, n]));
  const outgoing = new Set();
  const incoming = new Set();
  sourceEdges.forEach(edge => {
    if (current && edge.from === current.id) outgoing.add(edge.to);
    if (current && edge.to === current.id) incoming.add(edge.from);
  });
  const direct = new Set([...outgoing, ...incoming]);
  const deep = new Set();
  sourceEdges.forEach(edge => {
    if (direct.has(edge.from) && edge.to !== current?.id) deep.add(edge.to);
    if (direct.has(edge.to) && edge.from !== current?.id) deep.add(edge.from);
  });
  direct.forEach(id => deep.delete(id));
  deep.delete(current?.id);
  const moduleSets = {
    out: outgoing,
    in: incoming,
    deep,
    loose: new Set(
      sourceNodes
        .filter(n => n !== current && !Number(n.degree || 0))
        .map(n => n.id)),
    all: new Set(
      sourceNodes.filter(n => n !== current).map(n => n.id))
  };

  const nodes = [{
    id: "core",
    kind: "core",
    title: current?.title || "当前知识库",
    short: current?.title || "当前知识库",
    path: current?.path || "",
    text: "",
    modules: []
  }];
  MODULES.forEach(module => {
    nodes.push({
      id: "module:" + module.id,
      kind: "folder",
      title: module.title,
      short: module.title,
      path: "/" + module.en,
      module: module.id,
      modules: [],
      angle: module.angle,
      text: ""
    });
  });

  const noteNodes = sourceNodes
    .filter(node => node !== current)
    .map(node => {
      const modules = MODULES
        .filter(module => moduleSets[module.id].has(node.id))
        .map(module => module.id);
      const title = readableTitle(node.title, node.path);
      return {
        id: noteId(node.id),
        sourceId: node.id,
        kind: "note",
        title,
        short: title,
        path: node.path,
        text: title,
        body: "",
        depth: node.depth || 0,
        modules
      };
    });
  nodes.push(...noteNodes);
  const index = new Map(nodes.map(node => [node.id, node]));

  const links = [];
  MODULES.forEach(module => {
    const moduleNode = index.get("module:" + module.id);
    links.push({
      a: "core",
      b: moduleNode.id,
      kind: "contain",
      s: "core",
      t: moduleNode.id,
      both: false,
      w: 1
    });
    nodes
      .filter(node => node.kind === "note" && node.modules.includes(module.id))
      .forEach(node => links.push({
        a: moduleNode.id,
        b: node.id,
        kind: "contain",
        s: moduleNode.id,
        t: node.id,
        both: false,
        w: 1
      }));
  });

  const directed = new Map();
  sourceEdges.forEach(edge => {
    if (!sourceMap.has(edge.from) || !sourceMap.has(edge.to)) return;
    const a = noteId(edge.from);
    const b = noteId(edge.to);
    if (!index.has(a) || !index.has(b) || a === b) return;
    const key = [a, b].sort().join("|");
    const entry = directed.get(key) || {a, b, ab: 0, ba: 0};
    if (a === key.split("|")[0]) entry.ab++;
    else entry.ba++;
    directed.set(key, entry);
  });
  directed.forEach(edge => {
    const both = edge.ab > 0 && edge.ba > 0;
    links.push({
      a: edge.a,
      b: edge.b,
      kind: both ? "mutual" : "wiki",
      s: both || edge.ab ? edge.a : edge.b,
      t: both || edge.ab ? edge.b : edge.a,
      both,
      w: both ? 2 : 1
    });
  });

  for (const node of nodes) {
    node.out = 0;
    node.in = 0;
    node.deg = 0;
    node.mutual = 0;
    node.shared = [];
  }
  links.forEach(link => {
    if (link.kind === "contain") return;
    const a = index.get(link.a);
    const b = index.get(link.b);
    a.deg++;
    b.deg++;
    if (link.both) {
      a.out++;
      a.in++;
      b.out++;
      b.in++;
      a.mutual++;
      b.mutual++;
    } else {
      index.get(link.s).out++;
      index.get(link.t).in++;
    }
  });
  return {nodes, links, index, sourceCurrent: current || null};
}

export function stats(graph) {
  const notes = graph.nodes.filter(n => n.kind === "note");
  const real = graph.links.filter(l => l.kind !== "contain");
  return {
    content: notes.length,
    links: real.length,
    mutual: real.filter(l => l.both).length,
    wiki: real.filter(l => !l.both).length
  };
}

export function neighbors(graph, id) {
  const result = {out: [], back: [], mutual: []};
  graph.links.forEach(link => {
    if (link.kind === "contain") return;
    if (link.a !== id && link.b !== id) return;
    const other = link.a === id ? link.b : link.a;
    const type = link.both
      ? "mutual"
      : link.s === id ? "out" : "back";
    result[type].push({id: other, link});
  });
  return result;
}

export function latent(graph, id) {
  const neighborIds = new Set();
  graph.links.forEach(link => {
    if (link.kind === "contain") return;
    if (link.a === id) neighborIds.add(link.b);
    if (link.b === id) neighborIds.add(link.a);
  });
  return graph.nodes
    .filter(node => node.kind === "note" && node.id !== id)
    .filter(node => !neighborIds.has(node.id))
    .sort((a, b) => b.deg - a.deg)
    .slice(0, 8)
    .map(node => ({id: node.id, via: ["连接度"]}));
}

export function askGraph(graph, question) {
  const q = question.trim().toLowerCase();
  const hits = graph.nodes
    .filter(node => node.kind === "note")
    .filter(node =>
      (node.title + " " + node.path).toLowerCase().includes(q))
    .slice(0, 8);
  return [{
    tone: hits.length ? "info" : "warn",
    title: "本地图谱搜索",
    en: "Local graph search",
    text: hits.length
      ? `找到 ${hits.length} 条匹配笔记。`
      : "没有找到匹配笔记。",
    items: hits.map(node => node.id)
  }];
}

export function forceLayout(graph) {
  const positions = {core: [0, 0]};
  const moduleNodes = graph.nodes.filter(n => n.kind === "folder");
  moduleNodes.forEach((node, index) => {
    const angle = (node.angle ?? index * 72) * Math.PI / 180;
    positions[node.id] = [Math.cos(angle) * 270, Math.sin(angle) * 210];
  });
  const notes = graph.nodes.filter(n => n.kind === "note");
  notes.forEach((node, index) => {
    const module = MODULES.find(m => node.modules.includes(m.id)) || MODULES[0];
    const angle = module.angle * Math.PI / 180;
    const ring = 360 + (node.depth || (index % 3)) * 115;
    const spread = (index % 17 - 8) * .035;
    positions[node.id] = [
      Math.cos(angle + spread) * ring,
      Math.sin(angle + spread) * ring * .82
    ];
  });
  return positions;
}
