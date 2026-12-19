// A recorded run of one game: the firmware build, the machine config, the game, its setup, its seed and every
// driver event the host took, each at its time since the game started, with the game's records among
// them. A fresh module with the same
// config, the same game and the same events at the same times shows the same lamps, screens and
// coils, so a run plays back through the event feed. A virtual game of the Simulate tab saves in this
// format, and the machine writes its replays in it. firmware/src/host/replay.schema.json defines it.
//
// The file is JSON with one entry to a line, written in the order the machine streams it: the header,
// the events, the run's length, then what virtual play adds. A file cut off while the machine wrote it
// reads up to its last whole line. A time is in µs since the game started, as the drivers stamp it, so
// a recording from the machine's clock and one from the module's clock read alike. The virtual records hold what
// the virtual mode adds to a run, such as a turn of the spinner; the firmware never sees them. The
// ball track holds where the ball of virtual play rolled, sampled from its physics, so a playback shows
// it; a run recorded on the machine has no track and shows no ball.
import { DRIVER_EVENT_TYPES, type DriverEventType } from "./feed";

export const RUN_FORMAT = "pinball-run";
export const RUN_VERSION = 1;
export const RUN_EXTENSION = ".run.json";

// a driver event of a run, at its time in µs since the game started
export interface RunEvent {
  at: number;
  type: DriverEventType;
  source: number;
  payload: number;
}

// What the game's host notes in a run, at the time of the pass it notes it in: the game's phase, a
// player's score when it changed, a lost ball, the game's time limit, a mode's outcome and the ball a
// player plays. A record takes the time of its pass, so it may stand after a driver event stamped later.
// A driver event keeps its place in the host's order as well, so one driver's event may follow a later
// stamp of another.
export const RUN_RECORDS = ["phase", "score", "lost", "limit", "mode", "ball"] as const;
export type RunRecordKind = (typeof RUN_RECORDS)[number];
export const GAME_PHASES = ["intro", "play", "post_game", "stopped"] as const;
export const MODE_OUTCOMES = ["started", "completed", "failed"] as const;
export type GameRecord =
  | { at: number; record: "phase"; phase: (typeof GAME_PHASES)[number] }
  | { at: number; record: "score"; player: number; score: number }
  | { at: number; record: "lost"; count: number }
  | { at: number; record: "limit" }
  | { at: number; record: "mode"; mode: string; outcome: (typeof MODE_OUTCOMES)[number] }
  | { at: number; record: "ball"; player: number; ball: number };

// an entry of a run's events: a driver event or a record of the game
export type RunEntry = RunEvent | GameRecord;
export const isDriverEvent = (e: RunEntry): e is RunEvent => "type" in e;

// what the virtual mode adds to a run at a time in µs since the game started: the feature and its value
export interface VirtualRecord {
  at: number;
  feature: VirtualFeature;
  value: number;
}

// The ball and the flippers at one moment: the ball's center in the drawing, x and y down the board and z
// over the board, mm, and each bat's turn in radians as the drawing shows it, clockwise positive.
export interface BallPlace {
  x: number;
  y: number;
  z: number;
  left: number;
  right: number;
}

// A sample of the ball track at a time in µs since the game started. A sample without a place has no
// ball on the table from its time on.
export type BallSample = { at: number } & Partial<BallPlace>;
const PLACE_KEYS = ["x", "y", "z", "left", "right"] as const;

// the features of the virtual mode, which the machine cannot have
export const VIRTUAL_FEATURES = ["spinner"] as const;
export type VirtualFeature = (typeof VIRTUAL_FEATURES)[number];

// The setup a game played with: the picked choice of each option and the value of each setting, an
// option's name for a setting with options and a whole number for any other, each under its name.
export interface RunSetup {
  options: Record<string, string>;
  settings: Record<string, string | number>;
}

// Gets whether a value reads as a setup.
export function isSetup(v: unknown): v is RunSetup {
  const s = v as Partial<RunSetup> | null;
  const map = (m: unknown, ok: (x: unknown) => boolean) =>
    !!m && typeof m === "object" && !Array.isArray(m) && Object.values(m).every(ok);
  return (
    !!s &&
    typeof s === "object" &&
    map(s.options, (x) => typeof x === "string") &&
    map(s.settings, (x) => typeof x === "string" || Number.isInteger(x))
  );
}

// Reads the setup the module gives as JSON, undefined for none or for text that reads as none.
export function readSetup(text: string): RunSetup | undefined {
  if (!text) return undefined;
  try {
    const setup: unknown = JSON.parse(text);
    return isSetup(setup) ? setup : undefined;
  } catch {
    return undefined;
  }
}

// Writes a setup as the game's settings file, /games/<id>/settings.yml, which the host reads at the
// game's start: each setting as "name: value", then the picked choices under "options:".
export function settingsText(setup: RunSetup): string {
  const lines = Object.entries(setup.settings).map(([name, value]) => `${name}: ${value}`);
  const options = Object.entries(setup.options);
  if (options.length) lines.push("options:", ...options.map(([name, choice]) => `  ${name}: ${choice}`));
  return lines.length ? `${lines.join("\n")}\n` : "";
}

export interface Recording {
  format: typeof RUN_FORMAT;
  version: typeof RUN_VERSION;
  firmware: string; // the firmware's version, build and commit the run ran on, such as "0.1.0 release f1ac42a"
  config: string; // the machine config's text
  game: string; // the game's id, such as "free-play"
  setup?: RunSetup; // the setup the game played with; a run without one plays the settings the card holds
  seed: number; // the seed of the game's generator, a 32-bit unsigned number
  events: RunEntry[]; // in the order the host took them
  lengthUs: number; // how long the run lasted after the game started
  virtual: VirtualRecord[]; // oldest first, empty for a run on the machine
  ball?: BallSample[]; // the ball track of virtual play, oldest first; a run on the machine has none
  cut?: true; // the file ended inside its events, and lengthUs is the time of its last whole entry
}

// the header's fields in the order the file holds them
const HEAD_KEYS = ["format", "version", "firmware", "config", "game", "setup", "seed"] as const;

// Draws a seed for a new run.
export function drawSeed(): number {
  const word = new Uint32Array(1);
  crypto.getRandomValues(word);
  return word[0];
}

const isCount = (v: unknown, max = 2 ** 32 - 1): v is number => typeof v === "number" && Number.isInteger(v) && v >= 0 && v <= max;

// Reads the whole lines of a file that ends inside its events, as a file the machine was still writing
// when its power went or when it was fetched. Gets the run with lengthUs at its last entry, or null
// for a file cut elsewhere.
function readCut(text: string): Partial<Recording> | null {
  const open = text.match(/\n\s*"events": \[\n/);
  if (!open || open.index === undefined) return null;
  let head: Record<string, unknown>;
  try {
    head = JSON.parse(`${text.slice(0, open.index).trimEnd().replace(/,$/, "")}\n}`);
  } catch {
    return null;
  }
  const events: unknown[] = [];
  for (const line of text.slice(open.index + open[0].length).split("\n")) {
    try {
      events.push(JSON.parse(line.trim().replace(/,$/, "")));
    } catch {
      break;
    }
  }
  const lengthUs = events.reduce<number>((t, e) => Math.max(t, (e as { at?: number })?.at ?? 0), 0);
  return { ...head, events, lengthUs, cut: true } as Partial<Recording>;
}

const RECORD_FIELDS: Record<RunRecordKind, (g: Record<string, unknown>) => boolean> = {
  phase: (g) => (GAME_PHASES as readonly unknown[]).includes(g.phase),
  score: (g) => isCount(g.player, 255) && isCount(g.score, Number.MAX_SAFE_INTEGER),
  lost: (g) => isCount(g.count),
  limit: () => true,
  mode: (g) => typeof g.mode === "string" && (MODE_OUTCOMES as readonly unknown[]).includes(g.outcome),
  ball: (g) => isCount(g.player, 255) && isCount(g.ball, 255),
};

// Reads a run from its file's text. Gets the run, or the first mistake the file holds.
export function parseRecording(text: string): { run: Recording } | { error: string } {
  let raw: unknown;
  try {
    raw = JSON.parse(text);
  } catch (e) {
    raw = readCut(text);
    if (!raw) return { error: `not JSON: ${(e as Error).message}` };
  }
  const r = raw as Partial<Recording>;
  if (!r || typeof r !== "object" || r.format !== RUN_FORMAT) return { error: `not a run: format is not "${RUN_FORMAT}"` };
  if (r.version !== RUN_VERSION) return { error: `version ${String(r.version)}, this Arcade reads version ${RUN_VERSION}` };
  for (const key of ["firmware", "config", "game"] as const)
    if (typeof r[key] !== "string") return { error: `${key} is not text` };
  if (r.setup !== undefined && !isSetup(r.setup)) return { error: "setup is not {options, settings}" };
  if (!isCount(r.seed)) return { error: "seed is not a 32-bit unsigned number" };
  if (!isCount(r.lengthUs, Number.MAX_SAFE_INTEGER)) return { error: "lengthUs is not a count" };
  if (!Array.isArray(r.events)) return { error: "events is not a list" };
  for (const [i, e] of r.events.entries()) {
    if (!e || !isCount(e.at, Number.MAX_SAFE_INTEGER)) return { error: `event ${i}: at is not a count` };
    if ("record" in e) {
      const kind = (e as { record: unknown }).record as RunRecordKind;
      if (!RUN_RECORDS.includes(kind)) return { error: `event ${i}: no game record ${String(kind)}` };
      if (!RECORD_FIELDS[kind](e as unknown as Record<string, unknown>)) return { error: `event ${i}: the ${kind} record's fields are wrong` };
      continue;
    }
    if (!DRIVER_EVENT_TYPES.includes(e.type)) return { error: `event ${i}: no driver event ${String(e.type)}` };
    if (!isCount(e.source, 255)) return { error: `event ${i}: source is not a byte` };
    if (!isCount(e.payload)) return { error: `event ${i}: payload is not 32 bits` };
  }
  const virtual = r.virtual ?? [];
  if (!Array.isArray(virtual)) return { error: "virtual is not a list" };
  for (const [i, v] of virtual.entries())
    if (!v || !isCount(v.at, Number.MAX_SAFE_INTEGER) || !VIRTUAL_FEATURES.includes(v.feature) || typeof v.value !== "number")
      return { error: `virtual record ${i} is not {at, feature, value}` };
  if (r.ball !== undefined) {
    if (!Array.isArray(r.ball)) return { error: "ball is not a list" };
    let at = 0;
    for (const [i, b] of r.ball.entries()) {
      if (!b || !isCount(b.at, Number.MAX_SAFE_INTEGER) || b.at < at) return { error: `ball sample ${i}: at is not a count after the sample before it` };
      const given = PLACE_KEYS.filter((k) => b[k] !== undefined);
      if (given.length && (given.length < PLACE_KEYS.length || given.some((k) => !Number.isFinite(b[k]))))
        return { error: `ball sample ${i} is neither {at} nor {at, ${PLACE_KEYS.join(", ")}}` };
      at = b.at;
    }
  }
  return { run: { ...(r as Recording), virtual } };
}

// Writes a run as its file's text, one entry to a line, in the order the machine streams it. The
// virtual records and the ball track follow for a run of virtual play only.
export function serializeRecording(run: Recording): string {
  const lines = (list: object[]) => (list.length ? `[\n${list.map((e) => `    ${JSON.stringify(e)}`).join(",\n")}\n  ]` : "[]");
  const field = (k: string, v: string) => `  ${JSON.stringify(k)}: ${v}`;
  const fields = HEAD_KEYS.filter((k) => run[k] !== undefined).map((k) => field(k, JSON.stringify(run[k])));
  fields.push(field("events", lines(run.events)), field("lengthUs", JSON.stringify(run.lengthUs)));
  if (run.ball || run.virtual.length) fields.push(field("virtual", lines(run.virtual)));
  if (run.ball) fields.push(field("ball", lines(run.ball)));
  return `{\n${fields.join(",\n")}\n}\n`;
}
