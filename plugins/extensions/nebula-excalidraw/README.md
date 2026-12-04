# Nebula Excalidraw Adapter

This extension embeds the official
`@excalidraw/excalidraw` React component, pinned to version `0.18.1`
(MIT license), in Nebula's sandboxed web extension host.

The adapter is maintained by Nebula. It is not the Obsidian Excalidraw plugin.

## Features

- Open local `.excalidraw` scene files.
- Persist the current scene locally between tab sessions.
- Save the editable `.excalidraw` scene.
- Export PNG files through the host save dialog.
- Copy a PNG Data URL.
- Insert the scene into the linked Markdown document as an SVG image.

## Build

```powershell
npm ci
npm run build
```

The distributable plugin is written to `dist/`. The packaged dependency
license is copied to `dist/EXCALIDRAW-LICENSE.txt`.
