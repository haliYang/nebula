# Nebula v1.9.1

Nebula v1.9.1 fixes frameless-window corners and shadows in the Markdown
Editor on Windows 10 and Windows 11.

## Window Frame Fixes

- Reused the shared DWM non-client frame path so frameless Markdown Editor
  windows request native Windows shadows consistently.
- Removed the custom window-region fallback on Windows 11 so DWM retains
  native rounded corners, border rendering, and shadows.
- Added a Windows 10 fallback that combines a rounded window region with a
  click-through application-drawn shadow layer.
- Synchronized native frame and shadow geometry during move, resize, show,
  maximize, restore, minimize, and theme changes.
- Kept the existing eight-direction resize hit testing and custom title bar.

## Runtime

- Platform: Windows x64
- Qt: 5.15.2
- Package: `Nebula-1.9.1-Windows-x64.zip`
- SDK package: `Nebula-SDK-1.9.1-Windows-x64.zip`
- Current version: `1.9.1`

The package includes the desktop applications, Markdown editor, runtime
libraries, official extensions, theme packs, renderer plugins, translation
support, MCP/Skill support, relationship graph assets, third-party notices,
and the standalone updater.
