# Nebula Skill Runtime

UI-independent local Skill discovery, installation, enablement and context
generation.

The runtime intentionally does not execute Skill scripts. A Skill initially
consists of a `manifest.json` and `SKILL.md`, with optional templates or static
resources. Executable tools belong to a later authorization and sandbox layer.

## Package layout

```text
my-skill/
  manifest.json
  SKILL.md
```

`manifest.json` must contain `id`, `name`, and `version`. The ID uses lowercase
letters, digits, dots, underscores, and hyphens. `publisher`, `description`,
`minEditorVersion`, `permissions`, and `files` are optional metadata.

Discovery sources, from lowest to highest priority, are built-in resources,
the user's application-data Skill directory, and each notebook's
`.nebula/skills` directory. Duplicate IDs are resolved by that priority.

Imports reject symlinked directories and files, oversized packages, and
destination paths outside the user Skill directory. Enabled IDs are stored in
the JSON state file supplied to the runtime.

`installFromBundle()` accepts the market JSON bundle format after the market
client has verified its SHA-256. The bundle is staged in a temporary directory,
validated as a normal Skill, and then installed through the same copy path as a
local folder import.

`updateFromBundle()` only updates an existing user-installed Skill when the new
version is higher. It preserves enabled state, moves the previous directory to
an internal backup, and restores that backup if copying the replacement fails.

Skills may declare `editor.actions` in the manifest. Each action contains an ID,
label, supported scopes (`selection` and/or `document`), an output type, and an
explicit write flag. Hosts remain responsible for collecting document context,
obtaining confirmation, and applying output.

Resources below `references/`, `assets/`, and `scripts/` are indexed with safe
relative paths, size, SHA-256, and text/binary classification. Text resources
can be read on demand through `readResource()`, while
`instructionsWithReferences()` provides a bounded document-task context.
Scripts are never executed.
