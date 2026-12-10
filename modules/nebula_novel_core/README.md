# Nebula Novel Core

Reusable Markdown-first novel project model.

The module provides:

- A portable folder and Markdown template for novel planning and drafting.
- A rebuildable index for note metadata, Wiki links and relative Markdown links.
- Keyword search and bounded one/two-hop relationship lookup.
- Run-isolated staging for AI-generated files.
- Atomic apply with backups and path-traversal protection.
- AI-assisted creation of declarative novel Skill packages.

The project directory is the source of truth. Files under `.nebula/` contain
configuration, run state, generated indexes and backups.
