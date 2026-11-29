import path from "node:path";
import { defineConfig } from "vitest/config";

export default defineConfig({
  root: path.resolve(import.meta.dirname),
  resolve: { alias: { "@": path.resolve(import.meta.dirname, "client", "src") } },
  test: { environment: "node", include: ["client/src/**/*.test.ts"] },
});
