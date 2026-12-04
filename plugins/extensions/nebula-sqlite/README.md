# SQLite Viewer

Official read-only SQLite browser for Nebula.

- Opens `.sqlite`, `.sqlite3` and `.db` files from the notebook or file picker.
- Browses tables and views with pagination.
- Runs read-only `SELECT`, `WITH`, `PRAGMA` and `EXPLAIN` queries.
- Exports result sets as CSV or Markdown tables.
- Saves recent query state through `plugin.storage`.

The database is loaded into an isolated in-memory copy and never written back.
