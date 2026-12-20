# Nebula v1.9.2

Nebula v1.9.2 improves Markdown Editor responsiveness and workflow polish,
with a faster, asynchronous relationship graph and smoother dock-panel
transitions.

## Relationship Graph

- Moved Markdown scanning, link parsing, and graph construction to a
  cancellable background task.
- Rejected stale results when switching notes quickly and added cached
  snapshots for instant repeat visits.
- Revalidated recent snapshots in the background without blocking the UI.
- Stopped building the hidden native graphics scene while the Web graph is
  active and delayed WebEngine creation until data is ready.
- Added incremental data and theme updates through the Canvas bridge so the
  document no longer reloads for every refresh.
- Paused rendering while hidden, limited ambient painting to 30 FPS, and
  removed unnecessary shadow work.

## Markdown Editor

- Added crisp, interruptible show and hide animations for the left and right
  dock panels.
- Kept tab-stack changes immediate so switching pages does not collapse and
  reopen the whole side panel.
- Refined title-bar controls: the relationship graph button sits to the right
  of AI Conversation, while Theme sits beside Settings.
- Added the dedicated editor settings workspace and improved appearance,
  provider, skill, MCP, and version-management controls.
- Improved live Markdown formatting, history state, selection translation,
  and document workflow behavior.

## Validation

- Release build completed successfully with Qt 5.15.2 and MSVC.
- Relationship graph tests, asynchronous refresh tests, incremental Web graph
  update tests, dock animation tests, and editor component tests passed.
- Verified that Web graph data and theme updates preserve the loaded page.

## Runtime

- Platform: Windows x64
- Qt: 5.15.2
- Package: `Nebula-1.9.2-Windows-x64.zip`
- SDK package: `Nebula-SDK-1.9.2-Windows-x64.zip`
- Current version: `1.9.2`

The package includes the desktop applications, Markdown editor, runtime
libraries, official extensions, theme packs, renderer plugins, translation
support, MCP/Skill support, relationship graph assets, third-party notices,
and the standalone updater.
