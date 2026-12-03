# Nebula v1.6.0

Nebula v1.6.0 adds complete application update handling and version rollback to
the Markdown Editor.

## Highlights

- Added a left-navigation update button with automatic daily GitHub Release
  checks and manual refresh.
- Added update states for checking, up to date, update available, downloading,
  cancelling, ready to install, and failure.
- Added progress reporting, download cancellation, and release metadata in the
  update dialog.
- Added a standalone Windows updater that runs after the editor exits, avoiding
  locked executable and Qt DLL replacement.
- Added GitHub asset SHA-256 verification, package manifest generation,
  per-file integrity checks, rollback backups, and automatic recovery after
  failed replacement.
- Added a version manager for upgrading, reinstalling, or rolling back to a
  selected stable Windows x64 release.
- Added legacy package compatibility so older releases without the modern
  manifest can still be selected for rollback.
- Preserved notes, settings, Skills, MCP configuration, unknown user files, and
  custom `app.qss` during version switches.
- Added the document file size to the status bar alongside character and line
  counts.
- Packaged OpenSSL runtime libraries so HTTPS update checks work from the
  extracted release folder.

## Update Safety

- Only stable GitHub Releases are listed; drafts, prereleases, SDK bundles, and
  releases without a Windows x64 application package are ignored.
- Release downloads must provide a valid SHA-256 digest.
- Update archives are checked again after download, then extracted and
  validated against their installation manifest.
- Managed files are replaced atomically. Existing files are backed up and
  restored if validation or replacement fails.
- Unmanaged user files are never deleted.
- Installations without write permission stop before download and show an
  actionable error.

## Validation

- Release build completed successfully.
- `nebula_update_tests`: passed.
- `nebula_version_manager_tests`: passed.
- Updater smoke tests passed for modern upgrades, legacy rollback, custom
  `app.qss` preservation, unmanaged-file preservation, and managed-file cleanup.
- Update UI smoke tests passed for a locally hosted release response.
- The packaged application successfully loaded the real GitHub version list.

## Runtime

- Platform: Windows x64
- Qt: 5.15.2
- Package: `Nebula-1.6.0-Windows-x64.zip`
- SDK package: `Nebula-SDK-1.6.0-Windows-x64.zip`
- Current version: `1.6.0`

The application package includes the desktop editor, widget and QML frontends,
Qt runtime dependencies, OpenSSL runtime, theme packs, renderer plugins, the
optional WebEngine suite, MCP/Skill support, relationship-graph assets,
third-party notices, and the standalone updater.
