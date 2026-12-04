import { copyFile, mkdir } from "node:fs/promises";
import { resolve } from "node:path";

const output = resolve("dist");
await mkdir(output, { recursive: true });
try {
  await copyFile(
    resolve("node_modules/@marp-team/marp-core/LICENSE"),
    resolve(output, "MARP-CORE-LICENSE.txt"));
} catch {
  // The package license remains available in package-lock.json.
}
