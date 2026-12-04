# Nebula Office Preview

Official read-only Office document plugin for Nebula.

- Word `.docx`: rendered with `docx-preview`.
- Excel `.xlsx`: parsed with `read-excel-file` and displayed in a read-only,
  capped spreadsheet table.
- CSV: parsed locally without executing formulas or macros.

The plugin runs in the Nebula WebEngine sandbox and does not upload documents.
Opening from a notebook uses a short-lived `nebula-extension://` document token
so the original file stays read-only.

## Build

```powershell
npm ci
npm run build
```
