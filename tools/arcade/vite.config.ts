import { execSync } from "node:child_process";
import { join } from "node:path";
import { fileURLToPath } from "node:url";
import { defineConfig } from "vitest/config";
import preact from "@preact/preset-vite";
import { gameFiles } from "./server/game-files.ts";
import { layoutFiles } from "./server/layout-files.ts";
import { ledPlaces } from "./server/led-places.ts";
import { lightFiles } from "./server/light-files.ts";
import { machineConfig } from "./server/machine-config.ts";
import { teensyRelay } from "./server/teensy-relay.ts";

// The app reads the drawing, the feature texts and the README from the repository, two folders up.
const repoRoot = fileURLToPath(new URL("../..", import.meta.url));

function commit(): string {
  try {
    return execSync("git rev-parse --short HEAD", { cwd: repoRoot }).toString().trim();
  } catch {
    return "unknown";
  }
}

export default defineConfig({
  plugins: [preact(), teensyRelay(), layoutFiles(join(repoRoot, "firmware/src/resources")), lightFiles(join(repoRoot, "tools/arcade/lights")), machineConfig(join(repoRoot, "firmware/src/resources/config.yml")), ledPlaces(join(repoRoot, "tools/arcade/config/led-places.json")), gameFiles(join(repoRoot, "games"))],
  define: { __COMMIT__: JSON.stringify(commit()) },
  // relative paths, so the built page opens from any folder
  base: "./",
  // the drawing is bundled into the page as text, about 0.4 MB of it
  build: { chunkSizeWarningLimit: 1500 },
  server: { port: 5173, strictPort: true, fs: { allow: [repoRoot] } },
  test: {
    include: ["tests/**/*.test.{ts,tsx}"],
    environment: "node",
    setupFiles: ["tests/setup.ts"],
  },
});
