// The firmware's loader and the interpreter's check as a WebAssembly module, which read a game's files
// as the machine reads a game of the card: every mistake with its file, its line and its column, and
// the rules the files hold. The lamps a game names are those of the machine config.
import type { GameEntry } from "../model/games";
import { loadSimulator } from "./lights";

// a mistake of a game's files or of its check, its place counted from 1, or 0 for the whole file
export interface GameProblem {
  file: string;
  line: number;
  column: number;
  text: string;
}

// where an entry stands in the game's files
export interface RulePlace {
  file: string;
  line: number;
  column: number;
}

// an object of the rules, with the fields its kind takes
export interface RuleObject {
  kind: "timer" | "counter" | "accrual" | "sequence" | "shot" | "group" | "awards" | "hurry" | "combo" | "choice";
  name: string;
  ms: number; // a timer's or a choice's time, a sequence's or a combo's window, a hurry-up's span
  tickMs: number;
  from: number; // a hurry-up's start value
  to: number; // a hurry-up's end value
  target: number; // a counter's target, the awards of a list
  line: string | null; // a counter's target or a hurry-up's start value as an expression
  msLine: string | null; // a timer's time or a hurry-up's span as an expression
  toLine: string | null; // a hurry-up's end value as an expression
  repeat: boolean;
  flag: boolean; // a sequence's or a combo's order, a shot that stays lit
  event: string | null; // the event that hits a shot, a choice's default option
  lamp: string | null;
  order: "listed" | "shuffled" | "weighted";
  weights: number[];
  texts: string[]; // the events counted, collected or followed, shots, a choice's options
  conditions: (string | null)[]; // the condition of each option of a choice or award of a list
  breaks: string[]; // the events that break a sequence's run
  at: RulePlace;
}

export interface RuleHandler {
  event: string;
  take: boolean;
  afterMs: number;
  actions: string[];
}

export interface RuleMode {
  name: string;
  priority: number;
  runsPlay: boolean;
  once: boolean;
  bonus: boolean;
  group: string | null;
  timeoutMs: number;
  timeoutLine: string | null; // the time limit as an expression, read at the mode's start
  doneWhen: string | null;
  slide: string | null;
  lights: string | null;
  startOn: string[];
  stopOn: string[];
  at: RulePlace;
  lamps: {
    lamp: string;
    color: string;
    when: string | null;
    effect: "steady" | "blink" | "pulse";
    with: string | null; // the second color of a blink or a pulse
    periodMs: number; // 0 for the firmware's default
  }[];
  objects: RuleObject[];
  handlers: RuleHandler[];
}

export interface RuleVariable {
  name: string;
  start: number;
  starts: number[]; // each entry's start value, empty where every entry starts at start
  scope: "player" | "ball" | "game" | "machine";
  size: number;
  times: string | null;
  per: number; // the multiplier's value that multiplies by 1
  champion: string | null;
  title: string | null; // a machine variable's title on the page of the game's statistics
}

// a setting the operator sets, a number from min to max or one of its options
export interface RuleSetting {
  name: string;
  label: string;
  start: number; // the default, an option's number where it has options
  min: number;
  max: number;
  options: string[];
}

export interface RulePhase {
  actions: string[];
  doneWhen: string | null;
}

// a line of the rule card: a feature in capitals, a sentence on it, the shots or groups whose
// badges it places and the mode whose steps explain it
export interface RuleCardLine {
  title: string | null;
  text: string | null;
  shots: string[];
  explore: string | null;
  at: RulePlace;
}

// a game's rules as the firmware reads them
export interface GameRules {
  players: number;
  balls: number;
  variables: RuleVariable[];
  settings: RuleSetting[];
  card: RuleCardLine[];
  intro: RulePhase;
  postGame: RulePhase;
  objects: RuleObject[]; // the objects no mode holds, the shots and their groups
  modes: RuleMode[];
}

// what the firmware makes of a game's files; rules is null where a file could not be read
export interface GameCheck {
  title: string;
  problems: GameProblem[];
  rules: GameRules | null;
}

export interface GameCheckModule {
  setUp(configYml: string): boolean;
  checkGame(id: string, files: Record<string, string>): GameCheck;
  firmwareRules(id: string): GameRules | null;
}

// the module, loaded and set up with the machine config once
let loaded: Promise<GameCheckModule | null> | null = null;

// Loads the module and sets its lamps up from the machine config, or gets null where "npm run wasm"
// has not built it or it fails to load, which a later call tries again.
export function loadGameCheck(configYml: string): Promise<GameCheckModule | null> {
  loaded ??= loadSimulator<GameCheckModule>()
    .then((m) => {
      if (m) m.setUp(configYml);
      return m;
    })
    .catch(() => {
      loaded = null;
      return null;
    });
  return loaded;
}

// Reads a game as the machine reads it: a game of the card or the repository from its files, a game
// of the firmware from the rules it carries.
export function checkGame(m: GameCheckModule, game: GameEntry): GameCheck {
  if (game.source === "firmware") return { title: game.title, problems: [], rules: m.firmwareRules(game.id) };
  return m.checkGame(game.id, game.files ?? { "game.yml": game.text });
}

// A problem as a line: "modes/base.yml:3:1: text", without the place where it has none.
export function problemLine(p: GameProblem): string {
  return p.line > 0 ? `${p.file}:${p.line}:${p.column}: ${p.text}` : `${p.file}: ${p.text}`;
}
