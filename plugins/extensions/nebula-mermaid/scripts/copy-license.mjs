import { copyFile, mkdir } from "node:fs/promises";
import { resolve } from "node:path";

const output = resolve("dist");
await mkdir(output, { recursive: true });
for (const source of [
  "node_modules/mermaid/LICENSE",
  "node_modules/mermaid/LICENSE.md",
]) {
  try {
    await copyFile(
      resolve(source), resolve(output, "MERMAID-LICENSE.txt"));
    break;
  } catch {
    // Try the next known license filename.
  }
}
