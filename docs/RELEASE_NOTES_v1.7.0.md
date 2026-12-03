# Nebula v1.7.0

Nebula v1.7.0 expands the Markdown Editor with complete backlink/outlink
exploration, a redesigned central toolbar, browser-style tab history, and a
faster incremental relationship index.

## Backlinks and Outlinks

- Added docked backlink and outlink panels for the current Markdown document.
- Added note-level drawer groups that expand into every concrete link occurrence.
- Added list and animated topology views with per-note grouping, collapsible
  occurrence groups, unresolved-target states, and occurrence counts.
- Added topology wheel zoom, canvas panning, an overflow minimap, and
  expand-all/collapse-all background actions.
- Added editor, preview, split, and Live Editor-aware positioning for outlinks.
- Backlink clicks remain non-destructive; double-click and context menus provide
  file opening and reveal-in-Explorer actions.

## Navigation and Toolbar

- Added a central document toolbar above the editing surface.
- Added icon-only previous/next navigation using real tab visit history instead
  of adjacent tab indices.
- Added the active document name beside the navigation controls.
- Moved view mode, renderer mode, developer tools, and the more-options menu into
  the central toolbar.
- Added rename and destructive delete-file actions to tab context menus and the
  more-options menu.
- Refined toolbar, title-bar, content, drawer, and topology styling.

## Relationship Performance

- Added a persistent in-memory relationship index.
- Unchanged files are reused without reading or parsing again.
- Current unsaved editor content is parsed independently so new outlinks appear
  immediately after the debounce interval.
- Backlinks are generated from a reverse index without reopening source files.
- Line numbers are calculated from a single newline index per file.
- Stale scans can now cancel when newer requests arrive.
- A background prewarm builds the index after startup without blocking the UI.
- Development cache, VCS, dependency, and virtual-environment directories are
  excluded from discovery.

## Validation

- Release build completed successfully.
- Complete regression suite: 20 of 20 test suites passed.
- Incremental index tests verify unchanged-file reuse, selective reparsing after
  edits, unsaved-content updates, and cancellation.
- Relationship panel tests cover backlink behavior, grouped topology interaction,
  zoom, minimap panning, and background context actions.
- UI smoke checks verified the central toolbar, tab history controls, current
  document name, and packaged backlink dock.

## Runtime

- Platform: Windows x64
- Qt: 5.15.2
- Package: `Nebula-1.7.0-Windows-x64.zip`
- SDK package: `Nebula-SDK-1.7.0-Windows-x64.zip`
- Current version: `1.7.0`

The application package includes the desktop editor, widget and QML frontends,
Qt runtime dependencies, OpenSSL runtime, theme packs, renderer plugins, the
optional WebEngine suite, MCP/Skill support, relationship-graph assets,
third-party notices, and the standalone updater.
