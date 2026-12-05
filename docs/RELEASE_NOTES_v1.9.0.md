# Nebula v1.9.0

Nebula v1.9.0 adds configurable interface languages to the Markdown Editor and
introduces reusable Qt localization infrastructure for the desktop UI.

## Interface Languages

- Added an Interface Language selector under Settings > Appearance &
  Background.
- Added Follow System, Simplified Chinese, and English options.
- Persisted the language preference through the shared Nebula settings file.
- Applied the selected language before the main window is constructed, with a
  restart notice when the setting changes.
- Added a `--language` startup override for diagnostics and automated visual
  checks.

## Localization

- Added a Qt Linguist translation catalog compiled by CMake and bundled beside
  the executable.
- Localized all SettingsDialog labels and messages, the Markdown Editor's main
  menus, navigation, tabs, toolbars, window controls, and common status and
  error messages.
- Preserved source-language fallback for text that does not yet have an English
  translation.
- Added tests for language normalization, settings persistence, translation
  loading, and language selector values.

## Validation

- Release build completed successfully with Qt 5.15.2 and MSVC 2019.
- `nebula_settings_tests` passed.
- Verified the English settings workspace and translation catalog in the
  packaged application.

## Runtime

- Platform: Windows x64
- Qt: 5.15.2
- Package: `Nebula-1.9.0-Windows-x64.zip`
- SDK package: `Nebula-SDK-1.9.0-Windows-x64.zip`
- Current version: `1.9.0`

The application package includes the Widget and QML frontends, Markdown Editor,
runtime libraries, bundled extensions and themes, renderer plugins, localization
resources, and the standalone updater.
