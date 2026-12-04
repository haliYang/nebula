import { copyFile, mkdir } from "node:fs/promises";
import { resolve } from "node:path";

await mkdir(resolve("dist"), { recursive: true });
try {
  await copyFile(
    resolve("node_modules/read-excel-file/LICENSE"),
    resolve("dist", "READ-EXCEL-FILE-LICENSE.txt"));
} catch {
  // Package metadata and lock file retain the dependency license reference.
}
