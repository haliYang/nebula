# Nebula v1.1.0

This release focuses on content rendering and the Markdown Editor.

## Highlights

- Shared QML Markdown renderer with richer blocks, code highlighting, tables,
  alerts, images, and math fallback.
- Markdown Editor supports Markdown, HTML, and plain-text notes.
- HTML notes are rendered and browsed in WebEngine with interactive scripts,
  an address bar, history navigation, reload, and return-to-source.
- Markdown source highlighting now covers structured document syntax and
  language-aware fenced code blocks.

## Validation

- `nebula_markdown_editor_components_tests`: 22 passed
- `nebula_qml_tests`: 10 passed
- `nebula_markdown_tests`: 9 passed

## Package

The Windows Release package includes the Widget frontend, standalone QML
frontend, Markdown Editor, Qt runtime, theme packs, renderer plugins, and the
reusable Nebula SDK.
