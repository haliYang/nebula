# Nebula v1.9.4

Nebula v1.9.4 streamlines the Markdown Editor toolbars by grouping the
backlinks, outlinks, and outline toggles with the document controls.

## Markdown Editor

- Moved the backlinks, outlinks, and outline toggles from the right side of the
  title bar to the document toolbar immediately after the WebEngine developer
  tools button.
- Matched the moved buttons to the document toolbar's 28x26 icon-button sizing,
  hover feedback, and selected-state highlight. The outline toggle now uses
  the same highlighted checked state as the surrounding document toolbar
  toggles instead of the title bar's transparent checked state.
- Kept document tabs, the open-documents toggle, the right-dock toggle, and the
  window controls in the title bar, removing the three moved controls from the
  title bar's fixed-width alignment calculation.
- Preserved the existing object names and command-line entry points used to
  open the backlinks and outlinks panels.
- Updated the editor README, the backlinks and outlinks guide, and the
  component stylesheet checks to describe and cover the new toolbar layout.

## Validation

- Release builds of the desktop applications, Markdown Editor, standalone
  updater, renderer plugins, and relationship graph assets completed with
  Qt 5.15.2 and MSVC.
- Markdown Editor component tests passed, including the selection-state
  stylesheet coverage for the relocated outline toggle.
- The packaged Markdown Editor launched successfully with its deployed Qt
  runtime, displayed the relocated toolbar controls in the expected order, and
  opened the backlinks panel from the new toolbar button location.

## Runtime

- Platform: Windows x64
- Qt: 5.15.2
- Package: `Nebula-1.9.4-Windows-x64.zip`
- SDK package: `Nebula-SDK-1.9.4-Windows-x64.zip`
- Current version: `1.9.4`

The package includes the desktop applications, Markdown editor, runtime
libraries, official extensions, theme packs, renderer plugins, translation
support, MCP/Skill support, relationship graph assets, third-party notices,
and the standalone updater.

To upgrade an existing installation, download `Nebula-1.9.4-Windows-x64.zip`
from the v1.9.4 GitHub Release and extract it over the previous release
folder, or use the editor's built-in update flow.
