// The names of a game's events in words, such as "Red ramp collected" for shot.red.collected, and its
// action lines in words, such as "Adds to Score" for score += 1000. A shot and a mode take their title
// from the game's files, a part of the machine its name on the drawing, and any other name its words,
// as "ball_drained" gives "Ball drained".
import type { GameRules } from "../../../../sim/game-check";
import { SELF } from "./matrix";
import { machineShots } from "./shot-parts";
import { valueOf } from "./yaml-edit";

export interface EventTitles {
  shot: (name: string) => string;
  mode: (name: string) => string;
}

// Gets a name's words with the first capitalized, as "top_lanes" gives "Top lanes".
export const wordsOf = (name: string) => {
  const w = name.replace(/[_.]+/g, " ").trim();
  return w.charAt(0).toUpperCase() + w.slice(1);
};

// the verbs the machine's events end in, which follow a part's name
const VERBS = ["passed", "hit", "pressed", "released"];

// Gets the titles of a game's shots and modes: what the game's files name, else the machine's part
// for the event a shot takes, else the name's words.
export function titlesOf(rules: GameRules | null, files: Record<string, string> | null): EventTitles {
  const machine = machineShots();
  const shotEvent = new Map((rules?.objects ?? []).filter((o) => o.kind === "shot").map((o) => [o.name, o.event]));
  const text = (v: unknown) => (typeof v === "string" && v.trim() ? v.trim() : null);
  // the game's file is read once for all its shots
  const game = files?.["game.yml"] ? valueOf(files["game.yml"], ["shots"]) : undefined;
  const shots = (game && typeof game === "object" ? game : {}) as Record<string, { title?: unknown } | undefined>;
  const modes = new Map<string, string>();
  return {
    shot: (name) => text(shots[name]?.title) ?? machine.find((s) => s.event === shotEvent.get(name))?.title ?? wordsOf(name),
    mode: (name) => {
      if (!modes.has(name)) {
        const file = files?.[`modes/${name}.yml`];
        modes.set(name, text(file ? valueOf(file, ["title"]) : undefined) ?? wordsOf(name));
      }
      return modes.get(name)!;
    },
  };
}

// Gets an event of the matrix in words. A mode's event of itself reads "Mode started".
export function eventTitle(event: string, t: EventTitles): string {
  const [name = "", source] = event.split(":");
  const parts = name.split(".");
  if (parts.length === 3) {
    const [kind, owner, what] = parts as [string, string, string];
    if (kind === "shot") return `${t.shot(owner)} ${what}`;
    if (kind === "mode") return owner === SELF ? `Mode ${what}` : `${t.mode(owner)} ${what}`;
    if (kind === "group") return `${wordsOf(owner)} ${what}`;
    return `${wordsOf(owner)} ${kind} ${what}`;
  }
  const part = machineShots().find((s) => s.event === event);
  if (part) {
    const verb = VERBS.find((v) => name.endsWith(`_${v}`));
    return verb ? `${part.title} ${verb}` : part.title;
  }
  const words = wordsOf(name);
  return source ? `${words} ${source}` : words;
}

// what each command of an action line does, with the kind of name it takes
const DOES: Record<string, [string, "mode" | "shot" | "event" | "name" | null]> = {
  start: ["Starts", "mode"],
  stop: ["Stops", "mode"],
  complete: ["Completes", null],
  sound: ["Plays", "name"],
  music: ["Plays music", "name"],
  lamp: ["Lights lamp", "name"],
  light: ["Lights", "shot"],
  unlight: ["Unlights", "shot"],
  light_random: ["Lights a random", "shot"],
  rove: ["Roves", "shot"],
  "timer.start": ["Starts timer", "name"],
  "timer.stop": ["Stops timer", "name"],
  "timer.pause": ["Pauses timer", "name"],
  "timer.resume": ["Resumes timer", "name"],
  "timer.restart": ["Restarts timer", "name"],
  "timer.add": ["Adds time to", "name"],
  award: ["Awards", "name"],
  "award.skip": ["Skips award", "name"],
  advance: ["Advances", "name"],
  reset: ["Resets", "name"],
  "hurry.start": ["Starts hurry-up", "name"],
  "hurry.stop": ["Stops hurry-up", "name"],
  "player.add": ["Adds a player", null],
  "ball.end": ["Ends the ball", null],
  extra_ball: ["Extra ball", null],
  "ball.add": ["Adds a ball", null],
  "scoop.eject": ["Ejects the scoop", null],
  raise: ["Raises", "event"],
};

// what an assignment does to its variable
const ASSIGNS: Record<string, string> = { "+=": "Adds to", "-=": "Takes from", "*=": "Multiplies", "/=": "Divides", "=": "Sets" };

// Gets an action line in words: a command with the name it takes, or an assignment with its variable.
export function actionWords(action: string, t: EventTitles): string {
  const line = action.trim();
  const set = /^([a-z_]\w*)(?:\[[^\]]*\])?\s*(\+=|-=|\*=|\/=|=)(?!=)/.exec(line);
  if (set) return `${ASSIGNS[set[2]!]} ${wordsOf(set[1]!)}`;
  const [command = "", arg] = line.split(/\s+/);
  const does = DOES[command];
  if (!does) return wordsOf(command);
  const [verb, takes] = does;
  const name = arg && /^[a-z_][\w.:]*$/.test(arg) ? arg : null;
  if (!takes || !name) return verb;
  if (takes === "mode") return `${verb} ${t.mode(name)}`;
  if (takes === "shot") return `${verb} ${t.shot(name)}`;
  if (takes === "event") return `${verb} ${eventTitle(name, t)}`;
  return `${verb} ${wordsOf(name)}`;
}
