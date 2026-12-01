# Nebula Neural Dashboard

This WebEngine sub-application is derived from
`luoluo-121/neural-creator-dashboard` and adapted to consume Nebula's
knowledge-graph snapshot.

## Build

```powershell
npm ci
npm run build
```

The build emits a self-contained `index.html` into
`apps/markdown_editor/resources/neural-dashboard/`. JavaScript and CSS are
inlined because Qt 5.15 WebEngine does not reliably load Vite ES modules from
`qrc:` URLs.

At runtime, C++ calls:

```js
window.NebulaGraph.setData(payload, theme)
```

Note selection opens documents through the `nebula-graph-open:` internal URL
scheme handled by `RelationshipGraphWebView`.

The scene assets and upstream licensing are retained under
`third_party/neural-creator-dashboard/`. Use is limited to the terms of
PolyForm Noncommercial 1.0.0.
