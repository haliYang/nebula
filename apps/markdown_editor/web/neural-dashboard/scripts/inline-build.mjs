import {readFile, writeFile} from "node:fs/promises";
import {dirname, join} from "node:path";
import {fileURLToPath} from "node:url";

const root = dirname(dirname(fileURLToPath(import.meta.url)));
const output = join(root, "..", "..", "resources", "neural-dashboard");
const indexPath = join(output, "index.html");
const jsPath = join(output, "app.js");
const cssPath = join(output, "app.css");

const [html, javascript, css] = await Promise.all([
  readFile(indexPath, "utf8"),
  readFile(jsPath, "utf8"),
  readFile(cssPath, "utf8").catch(() => "")
]);
const safeJavascript = javascript
  .replace(
    /<\/(script|body|html|head|style)/gi,
    "\\x3c/$1"
  )
  .replace(/<script/gi, "\\x3cscript");

const inlined = html
  .replace(
    /\s*<script type="module"[^>]*src="\.\/app\.js"><\/script>/,
    ""
  )
  .replace(
    /\s*<link rel="stylesheet"[^>]*href="\.\/app\.css">/,
    ""
  )
  .replace(
    "</head>",
    () => [
      css ? `<style>${css}</style>` : "",
      "<script>",
      "window.addEventListener('error',event=>{",
      "document.body.innerHTML='<pre style=\"padding:24px;color:#fff;background:#111;white-space:pre-wrap\">'+String(event.filename||'')+':'+String(event.lineno||'')+':'+String(event.colno||'')+'\\n'+String((event.error&&event.error.stack)||event.message||event.error)+'</pre>';",
      "});",
      "window.addEventListener('unhandledrejection',event=>{",
      "document.body.innerHTML='<pre style=\"padding:24px;color:#fff;background:#111;white-space:pre-wrap\">'+String((event.reason&&event.reason.stack)||event.reason)+'</pre>';",
      "});",
      "</script>",
      "</head>"
    ].join("")
  )
  .replace(
    "</body>",
    () => `<script>${safeJavascript}</script></body>`
  );

await writeFile(indexPath, inlined, "utf8");
