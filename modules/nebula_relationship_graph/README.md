# Nebula Relationship Graph

Reusable Markdown relationship indexing and graph visualization module.

## Responsibilities

- Recursively scan Markdown roots.
- Resolve `[[wiki links]]` and relative Markdown links.
- Build a bounded undirected neighborhood around the current note.
- Render the resulting graph with Qt Widgets.

The module does not depend on the Markdown editor application. Consumers
provide notebook root directories and handle `noteActivated` according to their
own tab or document workflow.
