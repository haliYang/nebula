import React, {useMemo} from "react";
import {Icon} from "./icons";
import {KINDS, neighbors, latent} from "./graph";

function Chip({graph, id, onGo}) {
  const node = graph.index.get(id);
  if (!node) return null;
  return <button
    className="chip"
    style={{"--kc": KINDS[node.kind]?.color || KINDS.note.color}}
    onClick={() => onGo(id)}
  >
    {node.short || node.title}
  </button>;
}

export function Analysis({graph, node, module, onGo, onAction, onClose}) {
  const nb = useMemo(() => neighbors(graph, node.id), [graph, node.id]);
  const latentItems = useMemo(
    () => latent(graph, node.id).slice(0, 6),
    [graph, node.id]
  );
  const groups = [
    ["双向", "Mutual", "⇄", nb.mutual],
    ["出链", "Outgoing", "→", nb.out],
    ["反链", "Backlinks", "←", nb.back],
    ["二度关联", "Latent", "⋯", latentItems]
  ].filter(group => group[3].length);

  return <div
    className="analysis glass"
    style={{"--kc": KINDS.note.color}}
    role="region"
    aria-label={`${node.title} 的分析`}
  >
    <p className="an-float">关系概览 <em>Relationship overview</em> · {module?.title}</p>
    <div className="an-scroll">
      <header className="an-head">
        <span className="an-cat">
          <span className="an-cat-icon">
            <Icon name={module?.icon || "file"} size={15}/>
          </span>
          {module?.title}<em>{module?.en}</em>
        </span>
        <button className="icon-btn" onClick={onClose} aria-label="关闭分析">
          <Icon name="close" size={15}/>
        </button>
      </header>
      <div className="an-title-row">
        <div>
          <h2>{node.short || node.title}</h2>
          {node.short !== node.title && <p className="an-full">{node.title}</p>}
        </div>
      </div>
      <div className="an-status">
        <span className="badge">笔记 <em>Note</em></span>
        <p>{node.path}</p>
        <div className="an-actions">
          <button
            className="an-explore"
            onClick={() => onAction({type: "open", path: node.path})}
          >
            打开笔记 <em>Open note</em><Icon name="chevron" size={13}/>
          </button>
        </div>
      </div>
      <section className="an-section">
        <h3>连接结构 <em>Connections</em></h3>
        <div className="an-all">
          <div><span>出链<em>Outgoing</em></span><b>{nb.out.length}</b></div>
          <div><span>反链<em>Backlinks</em></span><b>{nb.back.length}</b></div>
          <div><span>双向<em>Mutual</em></span><b>{nb.mutual.length}</b></div>
          <div><span>总连接<em>Degree</em></span><b>{node.deg || 0}</b></div>
        </div>
      </section>
      {groups.map(([zh, en, arrow, list]) => <section className="an-section" key={zh}>
        <div className="link-group">
          <p><i>{arrow}</i>{zh} <em>{en}</em><b>{list.length}</b></p>
          <div className="chip-row">
            {list.slice(0, 12).map(item =>
              <Chip key={item.id} graph={graph} id={item.id} onGo={onGo}/>)}
          </div>
        </div>
      </section>)}
    </div>
  </div>;
}
