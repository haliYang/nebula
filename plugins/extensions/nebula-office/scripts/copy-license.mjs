import { copyFile, mkdir } from "node:fs/promises";
import { resolve } from "node:path";

const output = resolve("dist");
await mkdir(output, { recursive: true });

for (const [source, destination] of [
  [
    "node_modules/docx-preview/LICENSE",
    "DOCX-PREVIEW-LICENSE.txt",
  ],
  [
    "node_modules/read-excel-file/LICENSE",
    "READ-EXCEL-FILE-LICENSE.txt",
  ],
]) {
  try {
    await copyFile(resolve(source), resolve(output, destination));
  } catch {
    // The npm metadata remains available in package-lock.json.
  }
}
