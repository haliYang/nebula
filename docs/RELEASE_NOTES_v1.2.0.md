# Nebula v1.2.0

This release expands the Markdown Editor into a multi-format document
workspace and adds a direct-editing Live Preview mode.

## Highlights

- Added a fourth CodeMirror 6 Live Preview layout with local offline assets,
  per-tab undo and selection state, Markdown decorations, fold gutters,
  tables, KaTeX math, Mermaid diagrams, and clickable task items.
- Fixed mouse hit testing in Live Preview after layout and editor-mode
  changes by isolating editor surfaces and keeping decorated spacing inside
  CodeMirror's measured layout.
- Added editable JSON and XML notes with syntax validation, formatted
  WebEngine previews, richer syntax colors, code folding, and clean copy
  behavior.
- Added read-only PDF documents through the WebEngine PDF viewer while
  reusing the existing address bar, history, reload controls, and session
  handling.
- Added read-only image viewing with zoom, pan, rotation, fit-to-window,
  actual-size mode, and animated GIF support.
- Added read-only video playback with seeking, volume, playback speed,
  looping, fullscreen, and automatic pause when leaving the video tab.
- Expanded Markdown Editor source highlighting and fenced-code colors, and
  moved fold controls into a separate gutter so copied code stays clean.

## Validation

- Release build completed successfully.
- `ctest --test-dir build -C Release`: 11 of 11 test suites passed.
- Live Preview was exercised with real pointer clicks in body text, fenced
  code, headings near block widgets, editor-mode round trips, and changed
  pane widths.

## Package

The Windows Release package includes the Widget frontend, standalone QML
frontend, Markdown Editor, Qt runtime, theme packs, renderer plugins,
CodeMirror assets and notices, and the reusable Nebula SDK.
