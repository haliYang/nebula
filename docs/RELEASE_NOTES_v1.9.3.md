# Nebula v1.9.3

Nebula v1.9.3 refines Markdown Editor theme rendering and completes the
application update flow from verified download through unattended installation
and restart.

## Markdown Editor

- Removed blur from theme image backgrounds. Background images now render at
  their original sharpness while fit mode, opacity, and theme selection remain
  unchanged.
- Starting an update download now confirms the complete install flow. After
  the archive passes size and SHA-256 verification, the editor saves open
  documents and session state, launches the standalone updater, and exits
  without asking for a second restart confirmation.
- Persisted verified update packages for upgrades and rollbacks. If the
  updater fails and restarts the previous version, the editor restores the
  ready-to-install state so the user can retry without downloading again.
- Preserved verified download caches and clear status messages when saving is
  cancelled or installation is interrupted.
- Updated update and version-management prompts to explain the automatic
  save, exit, install, and restart sequence.

## Updater

- Copied the active Qt Core runtime library beside the isolated updater in
  AppData so updates no longer depend on Qt being available through the
  developer `PATH`.
- Added standard Windows PowerShell and PowerShell 7 installation paths as
  fallbacks for archive extraction when executable lookup fails.
- Added restart failure logging and explicit guidance when the application
  cannot be reopened automatically.
- Extended updater smoke coverage to run from an isolated runtime with a
  restricted `PATH` and verify that a process is actually restarted after
  files are installed.

## Validation

- Release builds of the Markdown Editor and standalone updater completed with
  Qt 5.15.2 and MSVC.
- Update service and version manager tests passed, including prepared-update
  restoration and isolated runtime staging.
- Updater smoke tests passed for extraction, per-file verification, managed
  file replacement, stale-file cleanup, rollback, restricted-`PATH` startup,
  and post-install restart.
- Update UI smoke testing passed.

## Runtime

- Platform: Windows x64
- Qt: 5.15.2
- Package: `Nebula-1.9.3-Windows-x64.zip`
- SDK package: `Nebula-SDK-1.9.3-Windows-x64.zip`
- Current version: `1.9.3`

The package includes the desktop applications, Markdown editor, runtime
libraries, official extensions, theme packs, renderer plugins, translation
support, MCP/Skill support, relationship graph assets, third-party notices,
and the standalone updater.

If the currently installed build predates the updater fixes in this release,
install v1.9.3 manually once. Subsequent updates can use the completed
automatic download, install, and restart workflow.
