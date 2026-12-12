// What the Arcade's WebAssembly module is built from, for npm run wasm and for the check before
// npm run dev: the emsdk that builds it, and a hash over the content of every file it compiles or
// generates code from. The hash takes the files Git tracks or would track in the folders the build
// reads, so the files the build generates and its build folder stay out of it. A checkout resets
// the files' times, so the hash compares content.
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import { existsSync, readFileSync } from "node:fs";
import { homedir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const here = dirname(fileURLToPath(import.meta.url));
export const root = join(here, "..", "..", "..");
export const sim = join(root, "firmware", "sim");
export const out = join(here, "..", "src", "wasm");
// The hash of the inputs the module in out was built from, which npm run wasm writes beside it.
export const stamp = join(out, "simulator.inputs");

// The folders and files the module's build reads, from the repository's root. firmware/sim/fakes
// takes the computer tests' fakes, and the generators in firmware/tools and tools/fonts.py write
// code the module compiles.
const INPUTS = [
  "firmware/sim",
  "firmware/src",
  "firmware/include",
  "firmware/fonts",
  "firmware/tools",
  "firmware/tests/fakes",
  "tools/fonts.py",
  "tools/arcade/scripts/build-wasm.mjs",
  "tools/arcade/scripts/wasm-inputs.mjs",
];

// Gets the hash over the module's inputs, or null where Git cannot list them.
export function inputsHash() {
  let listed;
  try {
    listed = execFileSync("git", ["ls-files", "-z", "--cached", "--others", "--exclude-standard", "--", ...INPUTS], {
      cwd: root,
      maxBuffer: 16 * 1024 * 1024,
      stdio: ["ignore", "pipe", "ignore"],
    }).toString();
  } catch {
    return null;
  }
  const files = [...new Set(listed.split("\0").filter(Boolean))].sort();
  const hash = createHash("sha256");
  for (const file of files) {
    hash.update(file + "\0");
    // A tracked file deleted from the working tree counts as empty.
    const path = join(root, file);
    if (existsSync(path)) hash.update(readFileSync(path));
    hash.update("\0");
  }
  return hash.digest("hex");
}

// Gets the hash the module in src/wasm was built from, or null where none is recorded.
export function builtHash() {
  return existsSync(stamp) ? readFileSync(stamp, "utf8").trim() : null;
}

// Finds the emsdk at the version firmware/sim/emsdk-version names. Gets { emsdk, emscripten,
// version } or { missing }, the text naming what is missing.
export function findEmsdk() {
  const wanted = readFileSync(join(sim, "emsdk-version"), "utf8").trim();
  const candidates = [process.env.EMSDK, process.env.LOCALAPPDATA && join(process.env.LOCALAPPDATA, "emsdk"), join(homedir(), "emsdk")];
  const emsdk = candidates.find((d) => d && existsSync(join(d, "upstream", "emscripten")));
  if (!emsdk) {
    return {
      missing: `no emsdk found. Install Emscripten ${wanted}: git clone https://github.com/emscripten-core/emsdk, then emsdk install ${wanted} and emsdk activate ${wanted}`,
    };
  }
  const emscripten = join(emsdk, "upstream", "emscripten");
  const version = readFileSync(join(emscripten, "emscripten-version.txt"), "utf8").trim().replace(/"/g, "");
  if (version !== wanted) {
    return {
      missing: `the emsdk in ${emsdk} holds Emscripten ${version}, firmware/sim/emsdk-version names ${wanted}: emsdk install ${wanted} and emsdk activate ${wanted}`,
    };
  }
  return { emsdk, emscripten, version };
}
