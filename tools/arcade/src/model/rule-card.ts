// A game's rule card as the rules explorer shows it: the lines of `card` in game.yml, or the modes by name
// for a game without one, each with a color and the shots whose badges it places on the playfield in it.
// The firmware's loader reads the definition, and the words a player reads stay in the game's files:
// a shot's title, its place, its flipper and its path, and a mode's title, its sentence and its steps.
import { parse } from "yaml";
import type { GameRules, RuleMode, RuleObject } from "../sim/game-check";
import { drawingLampId, type MachineShot } from "./config";
import { fillBraces } from "./rule-steps";
import type { Playfield, Point } from "./playfield";

// the playfield's inner walls are 230 mm apart, so its middle lies at 115 mm
const MIDDLE = 115;

export type Flipper = "left" | "right";

// what game.yml says of a shot for a player
export interface ShotWords {
  title?: string;
  place?: string; // a placement of the drawing, such as "sea-lion"
  from?: Flipper;
  path: string[]; // the placements the ball passes on its way
}

// a step of a mode, as its file lists it
export interface StepWords {
  text: string;
  shots: string[];
  object?: string;
}

// what a mode's file says of the mode for a player
export interface ModeWords {
  title?: string;
  about?: string;
  steps: StepWords[];
}

export interface GameWords {
  shots: Map<string, ShotWords>;
  modes: Map<string, ModeWords>;
}

type Yaml = Record<string, unknown>;

const list = (v: unknown): string[] => (Array.isArray(v) ? v.map(String) : typeof v === "string" ? [v] : []);
const text = (v: unknown): string | undefined => (typeof v === "string" ? v : undefined);
const flipper = (v: unknown): Flipper | undefined => (v === "left" || v === "right" ? v : undefined);

function yamlOf(source: string | undefined): Yaml {
  if (!source) return {};
  try {
    const y = parse(source) as unknown;
    return y && typeof y === "object" ? (y as Yaml) : {};
  } catch {
    // the firmware's loader reports a file that does not read
    return {};
  }
}

// Reads the words of the shots from the machine config and game.yml, where an entry of a machine shot
// overrides the keys it names, and of the modes from modes/, by the files' paths inside the game's
// folder. A game the firmware carries has no files and no words.
export function wordsOf(files: Record<string, string> | undefined, machine: MachineShot[]): GameWords {
  const words: GameWords = { shots: new Map(), modes: new Map() };
  if (!files) return words;
  for (const s of machine) {
    words.shots.set(s.name, { title: s.title, place: s.place ?? undefined, from: s.from ?? undefined, path: s.path });
  }
  const shots = (yamlOf(files["game.yml"]).shots ?? {}) as Yaml;
  for (const [name, raw] of Object.entries(shots)) {
    const s = (raw && typeof raw === "object" ? raw : {}) as Yaml;
    const was = words.shots.get(name);
    words.shots.set(name, {
      title: text(s.title) ?? was?.title,
      place: text(s.place) ?? was?.place,
      from: flipper(s.from) ?? was?.from,
      path: s.path === undefined ? (was?.path ?? []) : list(s.path),
    });
  }
  for (const [path, source] of Object.entries(files)) {
    const m = /^modes\/(.+)\.yml$/.exec(path);
    if (!m) continue;
    const y = yamlOf(source);
    const steps = (Array.isArray(y.steps) ? y.steps : []).map((raw) => {
      const s = (raw && typeof raw === "object" ? raw : {}) as Yaml;
      return { text: text(s.text) ?? "", shots: list(s.shots), object: text(s.object) };
    });
    words.modes.set(m[1]!, { title: text(y.title), about: text(y.about), steps });
  }
  return words;
}

// a shot on the playfield: where its badge stands and where its arrow starts
export interface CardShot {
  name: string;
  title: string;
  id: string | null; // the drawing's placement or lamp the badge stands on, null for none
  at: Point | null;
  from: Flipper;
  path: string[];
}

export interface CardLine {
  number: number; // which line, from 1, which the card does not show
  color: string;
  title: string; // the feature in capitals
  text: string;
  shots: CardShot[];
  explore: string | null; // the mode whose steps explain the feature
}

export interface RuleCard {
  title: string;
  balls: number;
  players: number;
  lines: CardLine[];
}

// the shots and groups no mode holds, by their names
function shared(rules: GameRules, kind: RuleObject["kind"]): Map<string, RuleObject> {
  return new Map(rules.objects.filter((o) => o.kind === kind).map((o) => [o.name, o]));
}

// The shots a name stands for: the shot itself, or every shot of a group.
export function shotNames(rules: GameRules, name: string): string[] {
  const group = shared(rules, "group").get(name);
  return group ? group.texts : shared(rules, "shot").has(name) ? [name] : [];
}

// Where a shot's badge stands: at the placement its place names, or at its lamp.
export function shotOf(rules: GameRules, words: GameWords, pf: Playfield, name: string): CardShot {
  const w = words.shots.get(name);
  const shot = shared(rules, "shot").get(name);
  const ids = [w?.place, shot?.lamp ? drawingLampId(shot.lamp) : undefined].filter((id): id is string => !!id);
  const id = ids.find((i) => pf.items.has(i)) ?? null;
  const item = id ? pf.items.get(id) : undefined;
  const at = item && "point" in item ? item.point : null;
  // a shot is made from the flipper on the far side, unless it names one
  const from = w?.from ?? (at && at[0] < MIDDLE ? "right" : "left");
  return { name, title: w?.title ?? name, id, at, from, path: w?.path ?? [] };
}

// the shots of a list of shot and group names, each once
function shotsOf(rules: GameRules, words: GameWords, pf: Playfield, names: string[]): CardShot[] {
  const seen = new Set<string>();
  return names
    .flatMap((n) => shotNames(rules, n))
    .filter((n) => !seen.has(n) && !!seen.add(n))
    .map((n) => shotOf(rules, words, pf, n));
}

const modeTitle = (m: RuleMode, words: GameWords) => (words.modes.get(m.name)?.title ?? m.name).toUpperCase();

// The colors of the card's lines, one after another, which mark a line and its badges without suggesting an
// order the way numbers would. They stand apart from each other and from the playfield's yellow.
export const LINE_COLORS = ["#d62f2f", "#2f6fe0", "#22a04a", "#8a4fd8", "#f07c12", "#e0509a", "#129c9c", "#8a5a2b"];
const lineColor = (i: number) => LINE_COLORS[i % LINE_COLORS.length]!;

// The card a player reads: the lines of `card`, or the modes by name for a game without one.
export function ruleCard(title: string, rules: GameRules, words: GameWords, pf: Playfield): RuleCard {
  const explorable = (name: string | null) =>
    name && rules.modes.some((m) => m.name === name) && (words.modes.get(name)?.steps.length ?? 0) > 0 ? name : null;
  const lines =
    rules.card.length > 0
      ? rules.card.map((l, i) => ({
          number: i + 1,
          color: lineColor(i),
          title: l.title ?? "",
          text: fillBraces(rules, rules.modes.find((m) => m.name === l.explore) ?? null, l.text ?? ""),
          shots: shotsOf(rules, words, pf, l.shots),
          explore: explorable(l.explore),
        }))
      : rules.modes.map((m, i) => ({
          number: i + 1,
          color: lineColor(i),
          title: modeTitle(m, words),
          text: words.modes.get(m.name)?.about ?? "",
          shots: [],
          explore: explorable(m.name),
        }));
  return { title, balls: rules.balls, players: rules.players, lines };
}

// a badge on the playfield: a disc in its line's color on the rule card, a numbered disc for a step
export interface Badge {
  number: number;
  id: string;
  at: Point;
  color?: string; // the card line's color, where the disc shows no number
  note?: string; // a step's count and time beside the number
}

// The badges of the card's lines, one for each shot with a place.
export function badgesOf(card: RuleCard): Badge[] {
  return card.lines.flatMap((l) =>
    l.shots.filter((s) => s.id && s.at).map((s) => ({ number: l.number, color: l.color, id: s.id!, at: s.at! })),
  );
}

// The heading under the card's title, such as "3 balls per player · 1 to 4 players".
export function cardHeading(card: RuleCard): string {
  const balls = `${card.balls} ${card.balls === 1 ? "ball" : "balls"} per player`;
  const players = card.players > 1 ? `1 to ${card.players} players` : "1 player";
  return `${balls} · ${players}`;
}
