// Checks a game's folder as the machine reads it from the card, with the firmware's loader and the
// interpreter's check in the Arcade's WebAssembly module, which "npm run wasm" builds. It prints every
// mistake as "file:line:column: text" and exits with 1 where it finds one.
//
//   npm run check-game -- <folder> [--config <config.yml>]
//
// The folder is the game's, such as firmware/tests/test_game-loader/star-hunt, and its name is the game's id. The lamps a game
// names are those of the machine config, firmware/src/resources/config.yml unless --config names
// another.
import { existsSync, readdirSync, readFileSync, statSync } from "node:fs";
import { basename, dirname, join, relative, resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";

const here = dirname(fileURLToPath(import.meta.url));
const wasm = join(here, "..", "src", "wasm");

function fail(message) {
  console.error(`npm run check-game: ${message}`);
  process.exit(2);
}

const args = process.argv.slice(2);
const at = args.indexOf("--config");
const config = at >= 0 ? args.splice(at, 2)[1] : join(here, "..", "..", "..", "firmware", "src", "resources", "config.yml");
if (args.length !== 1) fail("name one game folder, such as firmware/tests/test_game-loader/star-hunt");
const folder = resolve(args[0]);
if (!existsSync(join(folder, "game.yml"))) fail(`${folder} holds no game.yml`);
if (!config || !existsSync(config)) fail(`no machine config at ${config}`);
if (!existsSync(join(wasm, "simulator.mjs"))) fail("the WebAssembly module is missing, run npm run wasm first");

// The game's text files by their paths inside its folder, with forward slashes.
const files = {};
const read = (dir) => {
  for (const name of readdirSync(dir)) {
    const path = join(dir, name);
    if (statSync(path).isDirectory()) read(path);
    else if (/\.(yml|lights)$/.test(name)) files[relative(folder, path).split("\\").join("/")] = readFileSync(path, "utf8");
  }
};
read(folder);

const { default: createSimulator } = await import(pathToFileURL(join(wasm, "simulator.mjs")).href);
// The module's debug lines stay out of the report.
const simulator = await createSimulator({ wasmBinary: readFileSync(join(wasm, "simulator.wasm")), print: () => {}, printErr: () => {} });
if (!simulator.setUp(readFileSync(config, "utf8"))) fail(`the machine config ${config} sets up no lamps`);
const { title, problems } = simulator.checkGame(basename(folder), files);
for (const p of problems) {
  console.log(p.line > 0 ? `${p.file}:${p.line}:${p.column}: ${p.text}` : `${p.file}: ${p.text}`);
}
console.log(problems.length === 0 ? `${title || basename(folder)}: no mistakes` : `${title || basename(folder)}: ${problems.length} mistakes`);
process.exit(problems.length === 0 ? 0 : 1);
