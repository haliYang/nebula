import { cp, copyFile, mkdir } from "node:fs/promises";
import { resolve } from "node:path";

const outputDirectory = resolve("dist");
await mkdir(outputDirectory, { recursive: true });
await copyFile(
  resolve("legal/EXCALIDRAW-LICENSE.txt"),
  resolve(outputDirectory, "EXCALIDRAW-LICENSE.txt"));
await copyFile(
  resolve("legal/THIRD_PARTY_NOTICES.md"),
  resolve(outputDirectory, "THIRD_PARTY_NOTICES.md"));
await cp(
  resolve("node_modules/@excalidraw/excalidraw/dist/prod/fonts"),
  resolve(outputDirectory, "fonts"),
  { recursive: true });
