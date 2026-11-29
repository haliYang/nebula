# Changelog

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
