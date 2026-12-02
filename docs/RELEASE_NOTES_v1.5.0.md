# Nebula v1.5.0

Nebula v1.5.0 focuses on Markdown Editor startup performance, optional runtime
components, and maintainability.

## Highlights

- Added the optional `webengine-suite` runtime plugin for WebEngine Markdown,
  HTML and PDF preview, CodeMirror Live Editor, and HTML/PDF export.
- The full Markdown Editor no longer imports QtWebEngine directly. WebEngine is
  loaded only when its features are first used.
- Added the `NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW=ON` build profile. The lite
  application does not link QtWebEngine, QML, Quick, or Multimedia.
- Added `--startup-trace` diagnostics with task-level startup timings.
- Deferred AI conversation, knowledge-base, Skill, and MCP initialization until
  the first window frame is visible.
- Knowledge-tree filesystem scanning now runs in a worker thread.
- Reduced MarkdownEditorWindow.cpp from approximately 5,800 lines to under
  3,500 lines through reusable modules and focused implementation units.
- Fixed WebEngine preview theme synchronization after plugin loading and live
  theme changes.
- Fixed tab scroll restoration, `Ctrl+W`/`Ctrl+Tab`, dock background colors,
  inactive tab borders, dock separators, and title-bar sizing.

## Runtime

- Platform: Windows x64
- Qt: 5.15.2
- Package: `Nebula-1.5.0-Windows-x64.zip`
- SDK package: `Nebula-SDK-1.5.0-Windows-x64.zip`
- Lite build option: `NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW=ON`

The application package includes the desktop editor, widget and QML frontends,
Qt runtime dependencies, theme packs, renderer plugins, the optional
WebEngine suite, MCP/Skill support, relationship-graph assets, and
third-party notices.
