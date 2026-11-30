# Nebula v1.3.0

This release turns the Markdown Editor into a more extensible document
workspace with Skills, MCP tools, relationship graphs, richer diagram support,
and a substantially refined browser-style interface.

## Highlights

- Added a reusable Skill runtime with built-in and user-installed Skills,
  `references/` and `assets/` resources, enablement persistence, import,
  update, and rollback support.
- Added a Skill market with verified bundles and a dedicated AI Extensions page.
- Added a local stdio MCP runtime, tool discovery, tool invocation, persistent
  tool policies, and host-side approval for model-requested tool calls.
- Added document-scoped Skill actions and a right-side Polish dock with
  selection/full-document scopes, streamed results, rendered/source/original/
  diff views, stale-edit protection, and safe write-back.
- Added a relationship graph module and editor tab backed by notebook link
  analysis.
- Added safe HTML rendering, `==highlight==`, PlantUML, Mindmap, Graphviz,
  Flowchart, Mermaid, and ECharts support in WebEngine Markdown previews.
- Added browser-style tabs, a fixed new-tab action, four-tab overflow menu,
  first-run README content, and a zero-tab workspace placeholder.
- Added Save As and export actions to the tab context menu and reorganized
  notebook, document, outline, and developer-tool controls.
- Refined window corners, dock separators, status-bar mode icons, editor
  chrome, settings layout, WebEngine preview spacing, and transient overlays.

## Runtime

- Platform: Windows x64
- Qt: 5.15.2
- Package: `Nebula-1.3.0-Windows-x64.zip`
- SDK package: `Nebula-SDK-1.3.0-Windows-x64.zip`

The application package includes the desktop editor, widget and QML frontends,
Qt runtime dependencies, theme packs, renderer plugins, MCP/Skill support, and
third-party license notices.
