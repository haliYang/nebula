import { mkdir, writeFile } from "node:fs/promises";
import { resolve } from "node:path";
import initSqlJs from "sql.js";

const SQL = await initSqlJs({
  locateFile: file => resolve("node_modules/sql.js/dist", file),
});
const database = new SQL.Database();
database.run(`
  CREATE TABLE projects (
    id INTEGER PRIMARY KEY,
    name TEXT NOT NULL,
    status TEXT NOT NULL
  );
  INSERT INTO projects (name, status)
  VALUES ('Nebula', 'active'), ('Excalidraw', 'integrated');
`);
const output = resolve("../../..", "tests", "fixtures", "office");
await mkdir(output, { recursive: true });
await writeFile(
  resolve(output, "sample.sqlite"),
  Buffer.from(database.export()));
database.close();
