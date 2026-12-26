# Changelog

## v1.9.7 - 2026-12-26

### Markdown Editor

- Added Obsidian/Notepad++-style split editing with independently draggable left
  and right editor panes, separate title-bar tab regions, and a title-bar divider
  that follows the split and dock boundaries.
- Tabs can now be moved between views from a single-level “Move to other view”
  action. The right view supports the same custom tab styling, close and dirty
  indicators, reordering, overflow menu, context actions, and blank-area window
  dragging as the left view.
- Added independent left and right command bars with their own view-mode controls,
  More menus, preview surfaces, developer tools, selection translation, save and
  export behavior.
- Outline, backlinks, outlinks, document statistics, and More-menu actions now
  follow the active view and active tab. Dock visibility changes refresh the
  title-bar divider and right tab placement.
- Persisted split-tab ownership, tab order, active tabs, active view, per-view
  modes, and divider sizes so the complete split layout is restored on restart.
- Moved navigation, application, open-document, outline, backlink, and outlink
  controls to the bottom status bar while retaining a single application icon at
  the left of the title bar.
- Kept Web preview and Live Editor scrollbar dimensions visually constant while
  zooming.

## v1.9.6 - 2026-12-26

### Markdown Editor

- Added Word `.docx` export through an isolated, packaged Python worker.
  Exports include editable headings, paragraphs, lists, tables, images, page
  layout, native Word equations, and print-quality diagrams, with progress,
  cancellation, and explicit fallback warnings.
- Expanded the QML Markdown renderer with native flowcharts, mind maps,
  bar/line/pie charts, vector equations, rich tables, task interaction, and
  source-applied checkbox updates while retaining WebEngine as the full
  rendering backend.
- Added toolbar, wheel/keyboard, drag, and pinch controls to image previews in
  both the QML viewer and Web preview, with bounded panning and zoom limits.
- Added runtime staging for the offline DOCX worker and expanded component,
  renderer, controller, and export regression coverage.

## v1.9.5 - 2026-12-22

### Markdown Editor

- Replaced the view-mode dropdown with a four-button, icon-only segmented
  control for editing, preview, split, and live editing, with a raised
  accent-colored active state.
- Moved rendering-mode selection and WebEngine developer tools into the More
  menu while preserving shortcuts, checked state, and document availability
  rules.
- Centered the formatting toolbar in the document toolbar and removed the
  duplicate source-pane header row. The toolbar stays hidden in preview-only
  mode and folds trailing actions when space is limited.
- Reduced the main title bar height and matched the tab and title-bar button
  sizes while retaining the new-document shortcut button.
- Added Ctrl+mouse-wheel zooming to the source editor, including document-font
  updates, line-number and tab-stop resizing, 10 percent steps, a 50-300
  percent range, and zoom preservation across tabs and theme changes.
- Replaced transient status-bar painting with a dedicated label to the right
  of the settings and theme controls so notifications never cover buttons.

## v1.9.4 - 2026-12-20

### Markdown Editor

- Moved the backlinks, outlinks, and outline toggles from the title bar to the
  document toolbar immediately after the WebEngine developer tools button.
- Matched the moved toggles to the document toolbar sizing and selected-state
  styling while keeping the open-documents toggle and window controls in the
  title bar.
- Updated the editor documentation and component style coverage for the new
  toolbar arrangement.

## v1.9.3 - 2026-12-20

### Markdown Editor

- Removed theme background-image blur in the Markdown Editor so image
  backgrounds render at their original sharpness while preserving fit,
  opacity, and theme selection controls.
- Changed application updates to continue automatically after download
  verification: documents and sessions are saved, the updater is launched,
  and the editor closes for installation without a second confirmation.
- Persisted verified prepared updates for upgrades and rollbacks so a failed
  updater run can resume installation after the previous version restarts.
- Kept verified download caches available when saving or installation is
  interrupted.

### Updater

- Staged the independent updater with its loaded Qt Core runtime library so it
  no longer depends on a developer Qt installation being present on `PATH`.
- Added standard Windows PowerShell and PowerShell 7 fallback paths for update
  archive extraction when executable lookup through `PATH` fails.
- Added explicit logging and user guidance when the application cannot be
  restarted after an update or rollback attempt.

## v1.9.2 - 2026-12-20

### Markdown Editor

- Refined the title bar with graph and theme controls placed beside their
  related navigation and settings actions.
- Added crisp animated showing and hiding for left and right dock panels,
  including interruption-safe reversal and tab-stack switching.
- Added a dedicated editor settings experience with improved appearance,
  provider, skill, MCP, and version-management controls.
- Improved the live Markdown editor toolbar, commands, history behavior, and
  selection translation workflow.

### Relationship Graph

- Moved graph scanning, Markdown reading, link parsing, and graph construction
  to a cancellable background task with stale-result rejection.
- Reused cached snapshots for immediate display and refreshed them in the
  background with throttling.
- Avoided building the hidden native graphics scene while the Web graph is
  active and delayed WebEngine creation until graph data is ready.
- Pushed graph and theme updates into the loaded Canvas page without reloading
  the document, paused rendering when hidden, and limited ambient repainting
  to 30 FPS with reduced shadow work.

## v1.9.1 - 2026-12-10

### Markdown Editor

- Restored native DWM window shadows for the frameless Markdown Editor.
- Preserved native Windows 11 rounded corners by removing the custom window
  region on Windows 11.
- Added a Windows 10 rounded-corner fallback with a click-through application
  shadow layer that follows the main window while moving and resizing.
- Kept custom window-frame behavior synchronized across show, resize, move,
  maximize, restore, minimize, and theme changes.

## v1.9.0 - 2026-12-05

### Markdown Editor

- Added an interface language preference with Follow System, Simplified
  Chinese, and English options.
- Added Qt translation loading, shared-setting persistence, and localized
  English resources for settings, navigation, menus, tabs, toolbars, and common
  editor status messages.
- Localized the settings module through Qt's translation system and added
  regression coverage for language selection, normalization, persistence, and
  translation loading.
- Packaged the compiled translation catalog with the editor and documented the
  language workflow.

## v1.8.0 - 2026-12-04

### Markdown Editor

- Added a sandboxed Web extension platform with manifests, permissions,
  persistent plugin storage, guarded document replacement, custom file types,
  commands, and contextual menu contributions.
- Added an extension market and bundled official plugins for Excalidraw,
  Office documents, Mermaid, Markdown tables, Markmap, Kanban, SQLite,
  Marp Slides, image annotation, calendars, structured data, data exploration,
  and read-only Git history.
- Added optional selection translation for English text in source and preview
  surfaces, with configurable translation service settings.
- Added safe Base64 image Data URL rendering for PNG, JPEG, GIF, WebP, BMP,
  ICO, and SVG images in all Markdown preview backends.
- Added image-only clipboard paste support. Saved documents use sidecar asset
  files, unsaved documents use bounded inline images or the application cache,
  and rich text clipboard content continues to paste as text.
- Added better theme-background visibility controls, content transparency,
  preview zoom defaults, and narrower centered Markdown content.
- Added `.excalidraw` document opening through the official Excalidraw plugin.
- Added Base64 image rendering and clipboard image regression coverage.
- Removed the preview find bar and its shortcuts after profiling showed that
  its WebEngine marker updates caused noticeable resize and navigation lag.

## v1.7.0 - 2026-12-03

### Markdown Editor

- Added docked backlink and outlink exploration with collapsible note groups,
  occurrence drawers, list and animated topology views, and unresolved targets.
- Added editor/preview-aware link navigation, double-click file opening, and
  context menus for locating, opening, and revealing source files.
- Added topology grouping, per-group expansion, animated connections, wheel
  zoom, canvas panning, an overflow minimap, and background expand/collapse
  actions.
- Added icon-only backlink and outlink controls and a centered document toolbar
  with browser-style tab history, current document name, view/render controls,
  developer tools, and a shared tab action menu.
- Added rename and red destructive delete-file actions to tab context menus and
  the more-options menu.
- Added an asynchronous incremental relationship index that reparses only
  changed files, builds backlinks from a reverse index, cancels stale scans, and
  prewarms after startup.
- Refined tab history navigation, central-window layout, toolbar backgrounds,
  drawer row styling, and title/content boundaries.
- Added tests for relationship parsing, incremental index reuse, cancellation,
  topology interaction, zoom/minimap navigation, menu actions, and tab history.

## v1.6.0 - 2026-12-03

### Markdown Editor

- Updated the status bar document statistics to show UTF-8 file size together
  with character and line counts.
- Added automatic GitHub Release checks with a daily cache and manual refresh.
- Added an update button with available, downloading, ready, and error states,
  including download progress and cancellation.
- Added SHA-256 verification for downloaded packages and file-level validation
  through the packaged installation manifest.
- Added a standalone updater that waits for the editor to exit, preserves user
  data and custom `app.qss`, backs up replaced files, and rolls back failures.
- Added a version manager that lists stable Windows x64 releases and supports
  upgrades, reinstallations, and rollback to a selected older version.
- Added compatibility manifest generation for legacy release packages that
  predate the manifest format.
- Added automatic cleanup for old update runtimes, downloads, and backups.
- Packaged OpenSSL runtime libraries explicitly so update checks and downloads
  work from the deployed application, not only from the developer build tree.

## v1.5.0 - 2026-12-02

### Markdown Editor

- Split the main window implementation into focused workspace, document,
  preview, and window-event units.
- Added lazy WebEngine preview creation and async knowledge-tree scanning.
- Added optional `webengine-suite` plugin for Markdown/HTML/PDF preview,
  CodeMirror Live Editor, and HTML/PDF export.
- Added `NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW=ON` builds without QtWebEngine,
  QML, Quick, or Multimedia dependencies.
- Added post-first-frame initialization for AI conversations, notebooks,
  Skills, and MCP.
- Added startup tracing through `--startup-trace`.
- Fixed WebEngine preview colors after plugin loading and live theme changes.
- Fixed tab scroll restoration, tab shortcuts, dock backgrounds, inactive tab
  borders, title-bar height, and hover-only dock separators.
- Added reusable editor/preview theme modules, transcript generation, document
  limits, and dropped-file filtering.

## v1.4.0 - 2026-12-01

### Markdown Editor

- Added clickable wiki-link navigation across editor previews, aliases,
  relative targets, heading fragments, Ctrl+click source navigation,
  missing-note creation, and code-aware link parsing shared with the graph.
- Added standard Markdown document-link navigation for relative paths and
  heading fragments in previews and source editors.
- Added independently draggable relationship-graph nodes with live edge
  updates, double-click opening, and an open-note context menu.
- Added canvas panning from empty space or with the middle mouse button.
- Added an experimental local WebEngine Canvas graph preview with animated
  starfield, glowing nodes, flowing links, camera pan/zoom, and node dragging,
  switchable from the native relationship graph.
- Replaced the lightweight graph animation with a React/Vite
  `neural-creator-dashboard` derivation, retaining its orb, jellyfish,
  spring-driven scene transitions, neural canvas, detail analysis, and note
  navigation.
- Added runtime switching between native Qt, Canvas, and React neural graph
  views; capped large fan-out lists so tentacle connections stay visible.
- Added knowledge-base file and folder imports with multi-file selection,
  recursive folder copying, conflict-safe naming, and content preservation.
- Added persistent knowledge-tree expansion state, compact expand/collapse
  controls, double-click expansion, and theme-aware branch indicators.
- Replaced the fixed four-tab strip with width-aware tab allocation while
  keeping title-bar actions fixed and moving overflow tabs into a menu.
- Removed the title-bar visibility toggle and restored the title bar after
  legacy hidden-state sessions.
- Fixed title-bar layout loss and mouse-position drift while restoring a
  maximized window by drag or double-click.

## v1.3.0 - 2026-11-30

### Markdown Editor

- Added a modular relationship graph tab that scans notebook Markdown links
  and wiki links, highlights nearby notes, and opens graph nodes in the editor.
- Added offline PlantUML, Mindmap, Graphviz, Flowchart, and Apache ECharts
  rendering for Markdown fenced blocks, including theme-aware styling.
- Added Markdown `==highlight==` support and safe HTML rendering.
- Added a browser-style document tab strip with dynamic alignment to the
  editor pane, tight tabs, a fixed new-tab action, and a four-tab overflow menu.
- Added a first-run README workspace and a zero-tab placeholder with actions to
  create or open documents instead of automatically creating an untitled tab.
- Added tab context actions for Save As, HTML export, and PDF export.
- Moved notebook actions into an icon toolbar above the notebook tree, moved
  open-document controls into the title bar, and moved renderer developer tools
  into the status bar.
- Refined title-bar, activity-bar, selected-button, splitter, window-corner, and
  WebEngine preview styling, including removal of the WebEngine viewport HUD.
- Made the desktop editor single-instance. Files opened later from Explorer,
  file associations, or additional command-line launches are forwarded to the
  existing window and opened as tabs instead of spawning duplicate processes.
- Added a unified AI Extensions tab backed by an independent Skill runtime.
  Built-in and local Skills can be discovered, enabled, disabled, imported,
  removed, and injected into AI prompts.
- Added a low-intrusion local stdio MCP runtime with explicit user-confirmed
  process startup, `initialize` and `tools/list` discovery, persistent Server
  configuration, and manually parameterized `tools/call` execution.
- Added OpenAI-compatible tool-call streaming, persistent tool messages, and a
  host-approved MCP bridge so connected tools can be requested from AI chat
  without granting the model direct process execution.
- Added persistent per-tool MCP authorization policies with ask, allow, and
  deny modes, including an explicit permission editor for discovered tools.
- Added a static Skill market with configurable HTTPS/local catalog sources,
  SHA-256-verified JSON bundles, and installation through the existing Skill
  runtime.
- Added explicit user-installed Skill updates with semantic version comparison,
  backed-up replacement, rollback on copy failure, and preserved enablement.
- Added document-scoped Skill actions with selection/full-document scopes,
  streaming results, line diffs, stale-edit guards, and undo-preserving writes.
- Added document Skill processing in a right-side "Polish" dock with edit-mode
  visibility, selection/full-document scopes, diffs, and guarded writes.
- Added selectable rendered, source, original, and diff views to the Polish
  dock, with WebEngine rendering as the default result view.
- Increased top and side spacing in all WebEngine Markdown previews and
  narrowed the centered content column.
- Moved the outline toggle to the custom title bar beside the window controls
  and placed the outline dock in the right dock group.
- Added indexed Skill references/assets and an on-demand read-only
  `nebula_skill_read` tool with path, symlink, size, and text-type validation.

## v1.2.0 - 2026-11-29

### Markdown Editor

- Added a fourth CodeMirror 6 Live Preview layout for Markdown with local
  WebEngine assets, per-tab editor states, source synchronization, and inline
  heading, emphasis, quote, list, code, link, and image decorations.
- Fixed Live Preview mouse hit testing after layout changes by isolating source
  and WebEngine editor pages in a stacked surface and keeping decorated line
  spacing inside CodeMirror's measured height map.
- Added CodeMirror fold gutters plus rendered GFM table, display math, and
  Mermaid block widgets that temporarily reveal their Markdown source while
  the cursor edits the block.
- Added read-only PDF documents opened through the WebEngine PDF viewer.
- Reused the existing browser address bar, history, reload controls, tab
  tracking, drag-and-drop, and session restore for PDF files without loading
  binary data into the source editor.
- Added read-only PNG, JPEG, GIF, WebP, BMP, and SVG documents with a QML image
  viewer supporting fit-to-window, actual size, wheel zoom, pan, rotation, and
  animated GIF playback.
- Added read-only MP4, M4V, MOV, WebM, AVI, MKV, and WMV documents through a
  Qt Multimedia player with seeking, volume, playback speed, looping, keyboard
  shortcuts, fullscreen, and automatic pause when leaving the video tab.
- Added editable JSON and XML note types with dedicated source highlighting,
  syntax validation, formatted previews, line numbers, copy controls, and new
  note creation support.
- Rebalanced code-preview syntax colors across tags, attributes, strings,
  numbers, literals, and comments, and added per-code-block folding with a
  collapsed line-count summary.
- Moved line-level fold controls into a dedicated gutter between line numbers
  and code so toggle glyphs never enter code text or copied source.

## v1.1.0 - 2026-11-29

### QML Markdown

- Added a shared semantic Markdown renderer for the standalone QML frontend and
  the Widget/QML mixed conversation view.
- Added headings, nested and task lists, GitHub Alerts, aligned tables, local
  image blocks, math fallback rendering, code language labels, copy controls,
  and selectable content.
- Added theme-aware syntax highlighting for common programming and markup
  languages without loading highlight.js.

### Markdown Editor

- Added Markdown, HTML, and plain-text document types with type-aware file
  extensions, source highlighting, opening, drag-and-drop, and session restore.
- Added richer Markdown source highlighting with heading levels, tables,
  quotes, task states, links, formulas, footnotes, and fenced-code token
  highlighting.
- Added HTML source highlighting and direct WebEngine HTML rendering with
  relative resources, scripts, interactive buttons, address bar, history,
  reload, and return-to-source controls.
- Added plain-text rendering through an escaped `<pre>` document so Markdown
  and HTML syntax remains literal.
- Reused the shared QML Markdown content components in the editor's QML preview.

### Build and SDK

- Added installable CMake package support for `Nebula::QmlMarkdown`.
- Added test coverage for QML blocks, editor document types, rich syntax
  highlighting, interactive HTML buttons, HTML page navigation, and HTTP page
  loading.
