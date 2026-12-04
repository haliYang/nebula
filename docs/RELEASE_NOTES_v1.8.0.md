# Nebula v1.8.0

Nebula v1.8.0 turns the Markdown Editor into an extensible document workspace
with a sandboxed plugin platform, official editing tools, translation support,
and improved image workflows.

## Extension Platform

- Added a sandboxed Web extension runtime with manifest validation, per-plugin
  persistent storage, permission checks, guarded document replacement, custom
  file types, commands, and contextual menu contributions.
- Added the extension market for importing, installing, enabling, disabling,
  updating, and removing extensions.
- Added official Excalidraw, Office Preview, Mermaid Studio, Markdown Table
  Editor, Markmap Mind Map, Kanban, SQLite Viewer, Marp Slides, Image
  Annotation, Calendar, Structured Data Editor, Data Explorer, and Git History
  plugins.
- Integrated document-aware plugin actions into the central toolbar and preview
  context actions.

## Translation

- Added an optional selection translation popup for English text in the source
  editor and preview.
- Translation uses the configured OpenAI-compatible provider and remains
  disabled until explicitly enabled.

## Images and Documents

- Markdown previews now render safe Base64 image Data URLs for PNG, JPEG, GIF,
  WebP, BMP, ICO, and SVG.
- Image-only clipboard content can be pasted directly into Markdown. Saved
  documents use a sidecar `.assets` directory; unsaved documents use bounded
  inline data or the application cache.
- Rich text clipboard content still follows the normal text paste path.
- Added `.excalidraw` document opening through the bundled official plugin.
- Improved themed background visibility, content transparency, preview zoom,
  and centered content sizing.

## Performance

- Removed the preview find bar and its Ctrl+F/F3 handling after profiling showed
  that its WebEngine marker synchronization caused noticeable preview and resize
  lag.
- Added regression coverage for Base64 images, clipboard image detection, and
  extension runtime behavior.

## Validation

- Release build completed successfully.
- Complete regression suite: 23 of 23 test suites passed.
- Verified Base64 Markdown image rendering in the packaged editor.

## Runtime

- Platform: Windows x64
- Qt: 5.15.2
- Package: `Nebula-1.8.0-Windows-x64.zip`
- SDK package: `Nebula-SDK-1.8.0-Windows-x64.zip`
- Current version: `1.8.0`

The application package includes the desktop editor, Widget and QML frontends,
runtime libraries, official Web extensions, theme packs, renderer plugins,
translation support, MCP/Skill support, relationship graph assets, third-party
notices, and the standalone updater.
