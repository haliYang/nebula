import { defineConfig } from "vite";

export default defineConfig({
  base: "./",
  build: {
    target: "es2017",
    outDir: "../../resources/neural-dashboard",
    emptyOutDir: true,
    rollupOptions: {
      output: {
        format: "iife",
        inlineDynamicImports: true,
        name: "NebulaNeuralDashboard",
        entryFileNames: "app.js",
        chunkFileNames: "assets/[name].js",
        assetFileNames: assetInfo =>
          assetInfo.name?.endsWith(".css")
            ? "app.css"
            : "assets/[name][extname]"
      }
    }
  }
});
