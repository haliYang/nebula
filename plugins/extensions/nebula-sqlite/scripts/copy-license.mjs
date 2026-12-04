import { copyFile, mkdir } from "node:fs/promises";
import { resolve } from "node:path";

const output = resolve("dist");
await mkdir(output, { recursive: true });
try {
  await copyFile(
    resolve("node_modules/sql.js/LICENSE"),
    resolve(output, "SQLJS-LICENSE.txt"));
} catch {
  // The package license remains available in package-lock.json.
}
