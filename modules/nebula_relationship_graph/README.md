# Nebula Relationship Graph

Reusable Markdown relationship indexing and graph visualization module.

## Responsibilities

- Recursively scan Markdown roots.
- Parse and resolve `[[wiki links]]`, aliases, relative paths, and heading
  fragments while ignoring links inside inline and fenced code.
- Convert wiki links into editor-preview links and model them as two-way
  neighborhood edges for backlink discovery.
- Allow graph nodes to be dragged independently while keeping edge lines in
  sync. Opening a note requires a double-click or the node context menu, so
  single-click remains a selection action.
- Pan the graph canvas by dragging empty space with the left button or dragging
  anywhere with the middle button, at every zoom level.
- Build a bounded undirected neighborhood around the current note.
- Render the resulting graph with Qt Widgets.

The module does not depend on the Markdown editor application. Consumers
provide notebook root directories and handle `noteActivated` according to their
own tab or document workflow.
