// Checks a game's folder as the machine reads it from the card, with the firmware's loader and the
// interpreter's check in the Arcade's WebAssembly module, which "npm run wasm" builds. A game without
// a mistake goes through the rule analysis as well. It prints every mistake as
// "file:line:column: text", then every warning as "file:line:column: warning: text", and exits with
// 1 where it finds a mistake, or a warning with --strict. --play <runs> plays the game that many
// times with random events as well, from the seed --seed gives or 1, once for every combination of
// its options' choices, and prints each warning of a run with the seed and the setup that repeat
// it. For each setup it prints how often the goal held and the middle of the times to it, then the
// score each mode paid. --choose plays one setup, such as play=challenge,difficulty=hard, whose
// names are options or settings.
//
//   npm run check-game -- <folder> [--config <config.yml>] [--strict] [--play <runs>] [--seed <n>]
//                          [--choose <name=value,...>]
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
const strictAt = args.indexOf("--strict");
const strict = strictAt >= 0;
if (strict) args.splice(strictAt, 1);
const option = (flag) => {
  const i = args.indexOf(flag);
  return i >= 0 ? args.splice(i, 2)[1] : undefined;
};
const runs = Number(option("--play") ?? 0);
const seed = Number(option("--seed") ?? 1);
const chosen = option("--choose");
if (!Number.isInteger(runs) || runs < 0) fail("--play takes a number of runs");
if (!Number.isInteger(seed) || seed < 0) fail("--seed takes a whole number");
// The setup --choose names, as {name: value}.
const pick = {};
for (const part of (chosen ?? "").split(",").filter((p) => p !== "")) {
  const [name, value, ...rest] = part.split("=");
  if (!name || value === undefined || rest.length > 0) fail("--choose takes name=value pairs, such as play=challenge,difficulty=hard");
  pick[name] = value;
}
const at = args.indexOf("--config");
const config = at >= 0 ? args.splice(at, 2)[1] : join(here, "..", "..", "..", "firmware", "src", "resources", "config.yml");
if (args.length !== 1) fail("name one game folder, such as firmware/tests/test_game-loader/star-hunt");
const folder = resolve(args[0]);
if (!existsSync(join(folder, "game.yml"))) fail(`${folder} holds no game.yml`);
if (!config || !existsSync(config)) fail(`no machine config at ${config}`);
if (!existsSync(join(wasm, "simulator.mjs"))) fail("the WebAssembly module is missing, run npm run wasm first");

// The game's files by their paths inside its folder, with forward slashes. A file that holds no
// text, such as a picture or a sound, is handed over empty, so the analysis sees that it exists.
const TEXT = /\.(yml|lights)$/;
const files = {};
const read = (dir) => {
  for (const name of readdirSync(dir)) {
    const path = join(dir, name);
    if (statSync(path).isDirectory()) read(path);
    else files[relative(folder, path).split("\\").join("/")] = TEXT.test(name) ? readFileSync(path, "utf8") : "";
  }
};
read(folder);

const { default: createSimulator } = await import(pathToFileURL(join(wasm, "simulator.mjs")).href);
// The module's debug lines stay out of the report.
const simulator = await createSimulator({ wasmBinary: readFileSync(join(wasm, "simulator.wasm")), print: () => {}, printErr: () => {} });
if (!simulator.setUp(readFileSync(config, "utf8"))) fail(`the machine config ${config} sets up no lamps`);
const { title, problems, rules } = simulator.checkGame(basename(folder), files);
const count = (n, what) => (n === 0 ? `no ${what}s` : `${n} ${what}${n === 1 ? "" : "s"}`);
// A time to the goal as the slides show it: minutes, seconds and tenths.
const clock = (ms) => `${Math.floor(ms / 60000)}:${String(Math.floor((ms % 60000) / 1000)).padStart(2, "0")}.${Math.floor((ms % 1000) / 100)}`;
// Every combination of the options' choices, or the one --choose names.
const setups = (options) =>
  options.reduce((list, o) => list.flatMap((s) => o.choices.map((c) => ({ ...s, [o.name]: c.name }))), [{}]);
const named = (setup) => Object.entries(setup).map(([k, v]) => `${k}=${v}`).join(",");
const report = [];
let played = 0;
let setupCount = 0;
if (runs > 0 && !problems.some((p) => p.severity === "mistake")) {
  const list = chosen !== undefined ? [pick] : setups(rules?.options ?? []);
  // A finding of the coverage, such as a handler that never ran, holds for the game only where
  // every setup made it.
  const coverage = new Map();
  for (const setup of list) {
    const result = simulator.playSetup(basename(folder), files, runs, seed, setup);
    if (result.runs === 0) {
      problems.push(...result.problems);
      break;
    }
    played += result.runs;
    setupCount += 1;
    const label = named(setup);
    for (const p of result.problems) {
      if (p.seed === null && p.entry !== "goal") {
        const key = `${p.file}:${p.line}:${p.column}:${p.text}`;
        coverage.set(key, { p, times: (coverage.get(key)?.times ?? 0) + 1 });
      } else {
        problems.push({ ...p, setup: label });
      }
    }
    const lines = [];
    if (result.goal) {
      const { games, reached, medianMs } = result.goal;
      lines.push(`goal held in ${reached} of ${count(games, "game")}${medianMs === null ? "" : `, ${clock(medianMs)} in the middle`}`);
    }
    for (const s of result.spread.filter((s) => s.runs > 0)) {
      lines.push(`score of ${s.mode}: ${Math.round(s.mean)} on average, ${s.low} to ${s.high}, in ${count(s.runs, "run")}`);
    }
    report.push(...(label === "" ? lines : [`${label}:`, ...lines.map((l) => `  ${l}`)]));
  }
  for (const { p, times } of coverage.values()) if (times === setupCount) problems.push(p);
}
const line = (p) => {
  const where = p.line > 0 ? `${p.file}:${p.line}:${p.column}` : p.file;
  const setup = p.setup ? `${p.seed === null || p.seed === undefined ? "" : " "}with ${p.setup}` : "";
  const seed = p.seed === null || p.seed === undefined ? "" : `seed ${p.seed}`;
  const why = seed || setup ? ` (${seed}${setup})` : "";
  return `${where}: ${p.severity === "warning" ? "warning: " : ""}${p.text}${why}`;
};
const mistakes = problems.filter((p) => p.severity !== "warning");
const warnings = problems.filter((p) => p.severity === "warning");
for (const p of [...mistakes, ...warnings]) console.log(line(p));
const name = title || basename(folder);
for (const l of report) console.log(l);
const setupText = setupCount > 1 ? ` in ${setupCount} setups` : "";
const playedText = played > 0 ? `, ${count(played, "run")} played${setupText}` : "";
console.log(`${name}: ${count(mistakes.length, "mistake")}, ${count(warnings.length, "warning")}${playedText}`);
process.exit(mistakes.length > 0 || (strict && warnings.length > 0) ? 1 : 0);
