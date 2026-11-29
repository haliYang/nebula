# Changelog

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
