# Nebula Extension Runtime

Secure discovery and installation for Nebula web extensions.

An extension is a directory containing `manifest.json` and a local HTML entry
file. The runtime validates IDs, API versions, entry paths, file counts, size
limits, symlinks, and package traversal before installation. User extensions
are installed into application data and can be enabled, updated, or removed.

The runtime never loads native libraries or executes files from an extension
package. UI hosting and permission enforcement belong to the desktop host.
