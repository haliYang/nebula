# Nebula Extension Market

Static catalog client for Nebula web extensions.

The catalog is a JSON document with `schemaVersion: 1` and an `extensions`
array. Each entry supplies an ID, version, download URL, and SHA-256 digest.
Downloaded JSON bundles are decoded and installed by
`Nebula::ExtensionRuntime`; the market itself never executes extension code.

HTTPS is supported for remote markets. Plain HTTP is limited to localhost.
Local files and qrc catalogs are supported for development and bundled demos.
