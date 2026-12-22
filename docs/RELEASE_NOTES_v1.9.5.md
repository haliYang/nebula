# Nebula v1.9.5

Nebula v1.9.5 refines the Markdown Editor's toolbar, zoom, and status-bar
workflows while keeping existing documents, settings, plugins, and update
packages compatible.

## Markdown Editor

- Replaced the view-mode dropdown with four icon-only segmented buttons for
  editing, preview, split, and live editing. The active mode uses a raised
  surface and accent-colored icon.
- Moved rendering-mode selection and WebEngine developer tools into the More
  menu while preserving F12, checked state, rendering availability rules, and
  existing shortcuts.
- Centered the formatting toolbar in the document toolbar and removed the
  duplicate source-pane header row. Formatting controls remain visible while
  editing, splitting, or using live editing, and are hidden in preview-only
  mode.
- Reduced the top title bar to 36 pixels and resized tabs and title-bar buttons
  to match, including the dedicated new-document button.
- Added Ctrl+mouse-wheel zooming to the source editor. The actual document
  font, line-number gutter, tab stops, and wrapping update together in 10
  percent steps from 50 through 300 percent, and the zoom level survives tab
  switches and theme changes.
- Replaced temporary status-bar painting with a dedicated label to the right
  of the settings and theme buttons. Theme-switch, mode-switch, save, update,
  and other notifications no longer cover status-bar controls.
- Updated editor and component documentation plus regression coverage for
  toolbar styling, zoom limits, non-modifier scrolling, document-font updates,
  and status-label styling.

## Validation

- Release builds of the desktop applications, Markdown Editor, and standalone
  updater completed with Qt 5.15.2 and MSVC.
- Markdown Editor component tests passed in the configured CTest environment.
- The packaged Markdown Editor launched with its deployed Qt runtime and was
  checked for toolbar placement, source-editor zoom, and status-message layout.

## Runtime

- Platform: Windows x64
- Qt: 5.15.2
- Package: `Nebula-1.9.5-Windows-x64.zip`
- SDK package: `Nebula-SDK-1.9.5-Windows-x64.zip`
- Current version: `1.9.5`

The package includes the desktop applications, Markdown editor, runtime
libraries, official extensions, theme packs, renderer plugins, translation
support, MCP/Skill support, relationship graph assets, third-party notices,
and the standalone updater.

To upgrade an existing installation, download `Nebula-1.9.5-Windows-x64.zip`
from the v1.9.5 GitHub Release and extract it over the previous release
folder, or use the editor's built-in update flow.
