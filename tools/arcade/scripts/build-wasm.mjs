// Builds the Arcade's WebAssembly module from firmware/sim with Emscripten, CMake and Ninja, and
// copies it to src/wasm/, simulator.mjs and the simulator.wasm it loads, where the app and the tests
// take it. tools/fonts.py first converts the host screens' fonts where they are not current.
//
// Emscripten comes from the emsdk in EMSDK, else in %LOCALAPPDATA%\emsdk or ~/emsdk, at the version
// firmware/sim/emsdk-version names. CMake and Ninja come from the PATH or from Python's cmake and
// ninja packages.
import { execFileSync } from "node:child_process";
import { copyFileSync, existsSync, mkdirSync, readFileSync } from "node:fs";
import { homedir } from "node:os";
import { delimiter, dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const here = dirname(fileURLToPath(import.meta.url));
const sim = join(here, "..", "..", "..", "firmware", "sim");
const build = join(sim, "build");
const out = join(here, "..", "src", "wasm");
const exe = process.platform === "win32" ? ".exe" : "";

function fail(message) {
  console.error(`npm run wasm: ${message}`);
  process.exit(1);
}

const wanted = readFileSync(join(sim, "emsdk-version"), "utf8").trim();
const candidates = [process.env.EMSDK, process.env.LOCALAPPDATA && join(process.env.LOCALAPPDATA, "emsdk"), join(homedir(), "emsdk")];
const emsdk = candidates.find((d) => d && existsSync(join(d, "upstream", "emscripten")));
if (!emsdk) {
  fail(`no emsdk found. Install Emscripten ${wanted}: git clone https://github.com/emscripten-core/emsdk, then emsdk install ${wanted} and emsdk activate ${wanted}`);
}
const emscripten = join(emsdk, "upstream", "emscripten");
const version = readFileSync(join(emscripten, "emscripten-version.txt"), "utf8").trim().replace(/"/g, "");
if (version !== wanted) {
  fail(`the emsdk in ${emsdk} holds Emscripten ${version}, firmware/sim/emsdk-version names ${wanted}: emsdk install ${wanted} and emsdk activate ${wanted}`);
}

// CMake and Ninja from Python's packages, where the PATH lacks them
const paths = [];
for (const [module, attribute] of [["cmake", "CMAKE_BIN_DIR"], ["ninja", "BIN_DIR"]]) {
  try {
    paths.push(execFileSync("python", ["-c", `import ${module}; print(${module}.${attribute})`]).toString().trim());
  } catch {
    // the PATH has to hold it then
  }
}
const env = { ...process.env, PATH: [...paths, process.env.PATH].join(delimiter) };
const run = (file, args) => execFileSync(file, args, { stdio: "inherit", env, cwd: sim });

// The host's views take the fonts tools/fonts.py converts, which it skips while they are current.
try {
  execFileSync("python", [join(sim, "..", "..", "tools", "fonts.py")], { stdio: "inherit" });
} catch {
  fail("tools/fonts.py could not convert the host screens' fonts, see above");
}
// The config check takes config-keys.h, which firmware/tools/config-schema.py generates from the
// config's schema, as the firmware's build does before it compiles.
const configSchema = join(sim, "..", "tools", "config-schema.py");
try {
  execFileSync("python", ["-c", `import runpy; runpy.run_path(r"${configSchema}")["generate"]()`], { stdio: "inherit" });
} catch {
  fail("firmware/tools/config-schema.py could not generate config-keys.h, see above");
}
if (!existsSync(join(build, "build.ninja"))) {
  run(join(emscripten, `emcmake${exe}`), ["cmake", "-G", "Ninja", "-S", ".", "-B", "build"]);
}
run("cmake", ["--build", "build"]);
mkdirSync(out, { recursive: true });
for (const file of ["simulator.mjs", "simulator.wasm"]) copyFileSync(join(build, file), join(out, file));
console.log(`npm run wasm: src/wasm/simulator.mjs and simulator.wasm from Emscripten ${version}`);
