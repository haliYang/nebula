import { copyFile, mkdir } from "node:fs/promises";
import { resolve } from "node:path";

const output = resolve("dist");
await mkdir(output, { recursive: true });
for (const [source, destination] of [
  ["node_modules/yaml/LICENSE", "YAML-LICENSE.txt"],
  ["node_modules/smol-toml/LICENSE", "SMOL-TOML-LICENSE.txt"],
]) {
  try {
    await copyFile(resolve(source), resolve(output, destination));
  } catch {
    // Ignore missing optional license files.
  }
}
