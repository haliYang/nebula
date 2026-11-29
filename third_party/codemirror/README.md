# CodeMirror 6 Live Preview

`nebula-live-preview.js` is the local browser bundle used by the Markdown
Editor's fourth layout. It is generated from `live-preview.js`; no CDN or
network connection is required at runtime.

Bundle versions:

- `codemirror` 6.0.2
- `@codemirror/commands` 6.11.2
- `@codemirror/lang-markdown` 6.5.3
- `@codemirror/language` 6.13.1
- `@codemirror/search` 6.7.3
- `@codemirror/state` 6.7.6
- `@codemirror/view` 6.44.2
- `@lezer/highlight` 1.2.5
- `@lezer/markdown` 1.8.2
- `esbuild` 0.28.2

To rebuild the bundle, install the packages in a temporary directory and run
esbuild with that directory on `NODE_PATH`:

```powershell
$env:NODE_PATH = (Resolve-Path "path\to\node_modules").Path
& "path\to\node_modules\.bin\esbuild.cmd" `
    "third_party\codemirror\live-preview.js" `
    --bundle --format=iife --global-name=NebulaCodeMirror --minify `
    --outfile="third_party\codemirror\nebula-live-preview.js"
```

See `NOTICE` for the bundled dependency licenses.
