# Third-Party Notices

## Neural Creator Dashboard

The experimental WebEngine neural-network graph scene and its orb/jellyfish
media are derived from `luoluo-121/neural-creator-dashboard`.

Required Notice: Copyright (c) 2026 luoluo-121 and
neural-creator-dashboard contributors

Licensed under PolyForm Noncommercial 1.0.0. The full upstream license and
notice are retained under `third_party/neural-creator-dashboard/`.

## md4c v0.6.0

- Project: <https://github.com/mity/md4c>
- Pinned commit: `7fc1815a5eeba2af7d6120a76202bf59f3b6e6e4`
- License: MIT
- Vendored files: `modules/nebula_markdown_core/vendor/md4c/`

md4c is used to parse Markdown into HTML. NebulaChat implements its own Qt
rendering, styling and link policy on top of the renderer output.

The complete upstream MIT license is available at
[`md4c/LICENSE.md`](modules/nebula_markdown_core/vendor/md4c/LICENSE.md).

## highlight.js 11.12.0

- Project: <https://github.com/highlightjs/highlight.js>
- License: BSD-3-Clause
- Vendored file: `third_party/highlight/highlight.min.js`

highlight.js performs client-side syntax highlighting inside the WebEngine
Markdown renderer. The bundled browser build is used as-is; NebulaChat supplies
its own theme-aware token colors.

The complete upstream BSD-3-Clause license is available at
[`third_party/highlight/LICENSE`](third_party/highlight/LICENSE).

## CodeMirror 6 and Lezer

- Project: <https://github.com/codemirror/dev>
- License: MIT
- Vendored files: `third_party/codemirror/`

CodeMirror 6, its language and search extensions, and the Lezer Markdown
grammar power the Markdown Editor's Live Preview mode. The application embeds
a locally built browser bundle and does not load CodeMirror from a CDN.

The complete upstream MIT notice is available at
[`third_party/codemirror/NOTICE`](third_party/codemirror/NOTICE).

## Fluent UI System Icons

- Project: <https://github.com/microsoft/fluentui-system-icons>
- Version: 1.1.328
- License: MIT
- Vendored files: `modules/nebula_icons/resources/`

The bundled Regular icon font and name-to-codepoint catalog are renamed
derivatives of Microsoft Fluent UI System Icons. `Nebula::Icons` adds a
Widgets-independent Qt catalog, optical-size resolver and `QIcon`/`QPixmap`
rendering helpers based on the MIT-licensed Fluent-Qt icon implementation.

The complete licenses and notices are available at
[`modules/nebula_icons/LICENSE-FluentUISystemIcons.txt`](modules/nebula_icons/LICENSE-FluentUISystemIcons.txt),
[`modules/nebula_icons/NOTICE-FluentUISystemIcons.txt`](modules/nebula_icons/NOTICE-FluentUISystemIcons.txt)
and
[`modules/nebula_icons/LICENSE-FluentQt.txt`](modules/nebula_icons/LICENSE-FluentQt.txt).

## KaTeX 0.19.1

- Project: <https://github.com/KaTeX/KaTeX>
- License: MIT
- Vendored files: `third_party/katex/`

KaTeX renders inline and display math generated from `$...$`, `$$...$$`,
`\(...\)` and `\[...\]` delimiters in the WebEngine Markdown renderer. The
required WOFF2 fonts are embedded in the application resource bundle.

The complete upstream MIT license is available at
[`third_party/katex/LICENSE`](third_party/katex/LICENSE).

## Mermaid 10.9.1

- Project: <https://github.com/mermaid-js/mermaid>
- License: MIT
- Vendored file: `third_party/mermaid/mermaid.min.js`

Mermaid renders fenced `mermaid` diagrams in the WebEngine Markdown preview.
The bundled browser build is used offline with strict security settings and
theme variables derived from the active Nebula theme.

The complete upstream MIT license is available at
[`third_party/mermaid/LICENSE`](third_party/mermaid/LICENSE).

## Apache ECharts 5.5.1

- Project: <https://github.com/apache/echarts>
- License: Apache-2.0
- Vendored files: `third_party/echarts/`

ECharts renders JSON chart options from fenced `echarts` blocks in the
WebEngine Markdown preview. The browser build is bundled in the application
resource system and loaded locally without a CDN dependency.

The complete upstream Apache-2.0 license is available at
[`third_party/echarts/LICENSE`](third_party/echarts/LICENSE).

## Qt and Qt WebEngine

The application uses Qt 5/6 Core, Gui, Network, Widgets, Sql, Multimedia and
WebEngineWidgets. Qt and Qt WebEngine are distributed under the terms supplied
with the selected Qt kit. Packaged builds copy the Qt license texts to
`licenses/qt/`.

Qt WebEngine embeds Chromium and additional third-party components. Their
license notices and Chromium attribution files are part of the Qt WebEngine
distribution and are deployed by `windeployqt`.

