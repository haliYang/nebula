# Nebula Skill Market

UI-independent static Skill catalog client.

The catalog is a JSON file with `schemaVersion: 1` and a `skills` array.
Each entry provides `id`, `name`, `version`, `downloadUrl`, and a SHA-256
digest. Downloads are JSON bundles containing Base64-encoded files, then pass
through `Nebula::SkillRuntime` for size, path, manifest, ID, and instruction
validation.

HTTPS is supported for remote catalogs. Plain HTTP is only accepted for
localhost, and explicit local files are supported for enterprise or development
markets. The market never executes downloaded content.
