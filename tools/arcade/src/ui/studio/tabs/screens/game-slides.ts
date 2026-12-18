// The slides of the game the Rules tab edits, in the Screens tab. Each file slides/<name>.yml of the
// working copy stands under the name "<id>/<name>", as a slide the firmware carries does. The module
// reads them with the firmware's loader, which reads the slides the modes name, and its scene
// game-slide shows one with the values the game starts with.
import { parse } from "yaml";
import type { GameCheck } from "../../../../sim/game-check";
import type { LayoutProblem } from "../../../../sim/layouts";

// the scene of the module that shows a slide of a game outside the firmware
export const GAME_SLIDE_SCENE = "game-slide";

// the functions of the module a game's slide needs, as firmware/sim binds them
export interface GameSlideModule {
  setUp(configYml: string): boolean;
  checkGame(id: string, files: Record<string, string>): GameCheck;
  layoutSlide(name: string, values: Record<string, number | string>): void;
}

export function hasGameSlides(module: unknown): module is GameSlideModule {
  const m = module as Record<string, unknown> | null;
  return !!m && ["setUp", "checkGame", "layoutSlide"].every((name) => typeof m[name] === "function");
}

const SLIDES = "slides/";
const YML = ".yml";

// Gets the name of a slide file, "comet-run/jackpot" for slides/jackpot.yml of comet-run, or null for
// a file outside slides/.
export function slideNameOf(id: string, path: string): string | null {
  if (!path.startsWith(SLIDES) || !path.endsWith(YML) || path.slice(SLIDES.length).includes("/")) return null;
  return `${id}/${path.slice(SLIDES.length, -YML.length)}`;
}

// Gets the file of a slide's name, slides/jackpot.yml for "comet-run/jackpot".
export const slidePathOf = (name: string) => `${SLIDES}${name.slice(name.indexOf("/") + 1)}${YML}`;

// Gets the slides of a game's files by their names.
export function slidesOf(id: string, files: Record<string, string>): Record<string, string> {
  const out: Record<string, string> = {};
  for (const [path, text] of Object.entries(files)) {
    const name = slideNameOf(id, path);
    if (name) out[name] = text;
  }
  return out;
}

const read = (text: string | undefined): unknown => {
  try {
    return text === undefined ? null : parse(text);
  } catch {
    return null;
  }
};
const isObject = (v: unknown): v is Record<string, unknown> => typeof v === "object" && v !== null && !Array.isArray(v);
// a duration such as "7s" or "500ms" in seconds, null for none
const seconds = (v: unknown): number | null => {
  const m = /^(\d+(?:\.\d+)?)\s*(ms|s)?$/.exec(String(v ?? "").trim());
  if (!m) return null;
  return m[2] === "ms" ? Number(m[1]) / 1000 : Number(m[1]);
};

// Gets the slide a mode's file names, without .yml, null where it names none.
export function slideOfMode(modeText: string | undefined): string | null {
  const mode = read(modeText);
  const slide = isObject(mode) ? mode.slide : undefined;
  return typeof slide === "string" && slide.endsWith(YML) ? slide.slice(0, -YML.length) : null;
}

// Gets the values a slide shows in braces as the game starts: a variable's start value from
// game.yml, a hurry-up's from value, a mode's timer as its timeout in whole seconds, and 0 for a name
// the files give no start to.
export function startValues(files: Record<string, string>, slide: string): Record<string, number | string> {
  const known = new Map<string, number | string>();
  const game = read(files["game.yml"]);
  const variables = isObject(game) && isObject(game.variables) ? game.variables : {};
  for (const [name, v] of Object.entries(variables)) {
    const start = isObject(v) ? v.value : v;
    if (typeof start === "number" || typeof start === "string") known.set(name, start);
  }
  for (const [path, text] of Object.entries(files)) {
    const m = /^modes\/([^/]+)\.yml$/.exec(path);
    if (!m) continue;
    const mode = read(text);
    if (!isObject(mode)) continue;
    const timeout = seconds(mode.timeout);
    if (timeout !== null) known.set(`timer.${m[1]}`, Math.ceil(timeout));
    if (isObject(mode.hurry)) {
      for (const [name, h] of Object.entries(mode.hurry)) {
        if (isObject(h) && typeof h.from === "number") known.set(name, h.from);
      }
    }
  }
  // The names stand in braces inside the texts of the widgets, which the parse tells from YAML's braces.
  const texts: string[] = [];
  const walk = (v: unknown): void => {
    if (typeof v === "string") texts.push(v);
    else if (Array.isArray(v)) v.forEach(walk);
    else if (isObject(v)) Object.values(v).forEach(walk);
  };
  walk(read(slide));
  const out: Record<string, number | string> = {};
  for (const m of texts.join("\n").matchAll(/\{([^{}]+)\}/g)) {
    const name = m[1]!.trim();
    out[name] = known.get(name) ?? 0;
  }
  return out;
}

// the modules set up with the machine config
const setUpOnce = new WeakSet<object>();

// Reads a game's slides into the module with the loader and has the scene game-slide show one with
// the values the game starts with. Returns the mistakes of the slide's file, with the file as the
// slides of the firmware name theirs, such as "comet-run/jackpot.yml".
export function readGameSlide(module: GameSlideModule, configYml: string, id: string, files: Record<string, string>, name: string): LayoutProblem[] {
  if (!setUpOnce.has(module)) {
    module.setUp(configYml);
    setUpOnce.add(module);
  }
  const path = slidePathOf(name);
  const check = module.checkGame(id, files);
  module.layoutSlide(name, startValues(files, files[path] ?? ""));
  return check.problems
    .filter((p) => p.file === path)
    .map((p) => ({ file: `${name}${YML}`, line: p.line, column: p.column, text: p.text }));
}
