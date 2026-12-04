import { copyFile, mkdir } from "node:fs/promises";
import { resolve } from "node:path";

const output = resolve("dist");
await mkdir(output, { recursive: true });
for (const [source, destination] of [
  ["node_modules/markmap-lib/LICENSE", "MARKMAP-LIB-LICENSE.txt"],
  ["node_modules/markmap-view/LICENSE", "MARKMAP-VIEW-LICENSE.txt"],
]) {
  try {
    await copyFile(resolve(source), resolve(output, destination));
  } catch {
    // Ignore packages that only expose license metadata.
  }
}
