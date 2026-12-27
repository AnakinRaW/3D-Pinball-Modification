// The names a game's files can use at a place in the text, which the editor completes: the events a
// handler, a start or a counter takes, the commands of an action line with their arguments, and the
// files, lamps, modes and shots a key names. The names come from the firmware's tables, mirrored
// here, from the rules the loader read and from the machine config's lamps.
import { hitNumbers, loadConfig } from "../../../../model/config";
import type { GameRules } from "../../../../sim/game-check";
import { sources } from "../../../../sources";

// pinball-event.h: PINBALL_EVENT_NAMES, and the events of a numbered part with the parts' count, the
// bells' and the targets' as the stock machine has them
export const PINBALL_EVENTS: [string, number][] = [
  ["music_ended", 0], ["movie_ended", 0], ["screen_tapped", 0], ["screen_held", 0], ["toggle_switched", 0],
  ["sea_lion_shot", 0], ["ball_drained", 0], ["ball_stored", 0], ["ball_released", 0], ["release_failed", 0],
  ["ball_in_scoop", 0], ["ball_left_scoop", 0], ["top_lane_passed", 3], ["ramp_passed", 3], ["bumper_hit", 3],
  ["bell_hit", 2], ["target_hit", 2], ["inlane_passed", 4], ["orbit_passed", 0], ["flipper_pressed", 2],
  ["flipper_released", 2],
];

// game-names.h: the events the game raises on its own
export const GAME_EVENTS = ["play.started", "ball.ended", "ball.launched", "multiball.started", "multiball.ended"];

// game-interpreter.cpp: the events of each kind of object
export const OBJECT_EVENTS: Record<string, string[]> = {
  timer: ["done", "tick"],
  counter: ["counted", "done"],
  accrual: ["advanced", "done"],
  sequence: ["advanced", "done", "broken"],
  shot: ["hit", "collected"],
  group: ["complete", "cleared", "hit", "collected"],
  awards: ["given"],
  hurry: ["done"],
  combo: ["advanced", "broken"],
  choice: ["picked"],
};
// game-interpreter.cpp: the event of a player who reached the goal
const GOAL_EVENT = "goal.reached";
const MODE_EVENTS = ["started", "completed", "failed", "ended"];

// game-interpreter.cpp: the commands of an action line, and what their first argument names
export const COMMANDS: { name: string; takes: "mode" | "audio" | "shot" | "lamp" | "timer" | "awards" | "object" | "hurry" | "event" | null }[] = [
  { name: "start", takes: "mode" },
  { name: "stop", takes: "mode" },
  { name: "complete", takes: null },
  { name: "sound", takes: "audio" },
  { name: "music", takes: "audio" },
  { name: "lamp", takes: "lamp" },
  { name: "light", takes: "shot" },
  { name: "unlight", takes: "shot" },
  { name: "light_random", takes: "shot" },
  { name: "rove", takes: "shot" },
  { name: "timer.start", takes: "timer" },
  { name: "timer.stop", takes: "timer" },
  { name: "timer.pause", takes: "timer" },
  { name: "timer.resume", takes: "timer" },
  { name: "timer.restart", takes: "timer" },
  { name: "timer.add", takes: "timer" },
  { name: "award", takes: "awards" },
  { name: "award.skip", takes: "awards" },
  { name: "advance", takes: "object" },
  { name: "reset", takes: "object" },
  { name: "hurry.start", takes: "hurry" },
  { name: "hurry.stop", takes: "hurry" },
  { name: "player.add", takes: null },
  { name: "ball.end", takes: null },
  { name: "extra_ball", takes: null },
  { name: "ball.add", takes: null },
  { name: "scoop.eject", takes: null },
  { name: "raise", takes: "event" },
];

// game-names.h: LAMP_COLOR_NAMES, and the styles of a shot's light
export const COLORS = ["white", "red", "green", "blue", "amber", "rainbow"];
export const STYLES = ["blink", "pulse", "stay"];

// what a game holds by name, which the editor completes from
export interface GameNames {
  modes: string[];
  groups: string[]; // the groups of modes
  shots: string[];
  shotGroups: string[];
  objects: { kind: string; name: string }[];
  variables: string[];
  settings: string[];
  raised: string[]; // the events the game's raise actions name
  lamps: string[]; // the machine config's lamps and groups, the cabinet's strips and the game's groups
  slides: string[];
  audio: string[];
  lights: string[];
  goal: boolean; // whether the game or one of its choices names a goal, which raises goal.reached
}

// the cabinet's strips, as game-files.md names them
const STRIPS = ["perimeter_left", "perimeter_right", "ceiling", "perimeter", "ambient"];

// Gets the names of a game from its rules, its files and the machine's lamps.
export function namesOf(rules: GameRules | null, files: { slides: string[]; audio: string[]; lights: string[] }, machineLamps: string[]): GameNames {
  const modes = rules?.modes ?? [];
  const objects = [...(rules?.objects ?? []), ...modes.flatMap((m) => m.objects)];
  const lines = [...modes.flatMap((m) => m.handlers.flatMap((h) => h.actions)), ...(rules?.intro.actions ?? []), ...(rules?.postGame.actions ?? [])];
  const raised = [...new Set(lines.map((l) => /^raise\s+([A-Za-z0-9_]+)/.exec(l.trim())?.[1]).filter((n): n is string => !!n))].sort();
  const shotGroups = objects.filter((o) => o.kind === "group").map((o) => o.name);
  return {
    modes: modes.map((m) => m.name),
    groups: [...new Set(modes.map((m) => m.group).filter((g): g is string => !!g))],
    shots: objects.filter((o) => o.kind === "shot").map((o) => o.name),
    shotGroups,
    objects: objects.map((o) => ({ kind: o.kind, name: o.name })),
    variables: (rules?.variables ?? []).map((v) => v.name),
    settings: (rules?.settings ?? []).map((s) => s.name),
    raised,
    lamps: [...new Set([...machineLamps, ...STRIPS, ...shotGroups])],
    slides: files.slides,
    audio: files.audio,
    lights: files.lights,
    goal: !!rules?.goal || (rules?.options ?? []).some((o) => o.choices.some((c) => c.goal)),
  };
}

// Gets every event the game can name, pinball events with each part's source among them.
export function eventsOf(n: GameNames): string[] {
  const out: string[] = [];
  // the machine config names the bells and the targets
  const hits: Record<string, number> = hitNumbers(loadConfig(sources.configYml));
  for (const [name, stock] of PINBALL_EVENTS) {
    out.push(name);
    const parts = hits[name] ?? stock;
    for (let i = 1; i <= parts; i++) out.push(`${name}:${i}`);
  }
  out.push(...GAME_EVENTS);
  if (n.goal) out.push(GOAL_EVENT);
  for (const m of [...n.modes, ...n.groups]) out.push(...MODE_EVENTS.map((e) => `mode.${m}.${e}`));
  for (const o of n.objects) out.push(...(OBJECT_EVENTS[o.kind] ?? []).map((e) => `${o.kind}.${o.name}.${e}`));
  out.push(...n.raised);
  return [...new Set(out)];
}

// one entry of a completion list: what goes into the text and what kind of name it is
export interface Option {
  label: string;
  kind: "event" | "command" | "mode" | "shot" | "lamp" | "file" | "variable" | "color" | "key";
}

// the keys whose values are events, and the keys of a file in a game folder
const EVENT_KEYS = new Set(["start_on", "stop_on", "events", "break_on"]);
const FILE_KEYS: Record<string, keyof Pick<GameNames, "slides" | "lights">> = { slide: "slides", lights: "lights" };

// Gets the parent keys of a line of YAML by its indentation, the closest first, and the line's own
// key where the line holds one.
function keysAbove(lines: string[], at: number): string[] {
  const out: string[] = [];
  let indent = (lines[at] ?? "").search(/\S|$/);
  for (let i = at - 1; i >= 0 && indent > 0; i--) {
    const line = lines[i]!;
    if (!line.trim() || line.trim().startsWith("#")) continue;
    const ind = line.search(/\S/);
    if (ind < indent) {
      const key = /^\s*(?:-\s+)?([^:#\s][^:#]*?)\s*:/.exec(line)?.[1];
      if (key) out.push(key);
      indent = ind;
    }
  }
  return out;
}

// Gets what the editor offers at a place of a file: the line's text before the cursor decides it.
// path is the file's path in the game, such as modes/comet.yml.
export function optionsAt(n: GameNames, path: string, text: string, offset: number): { from: number; options: Option[] } | null {
  const lineStart = text.lastIndexOf("\n", offset - 1) + 1;
  const before = text.slice(lineStart, offset);
  const lines = text.slice(0, offset).split("\n");
  const above = keysAbove(lines, lines.length - 1);
  const word = /[\w.:]*$/.exec(before)![0];
  const from = offset - word.length;
  const events = (): Option[] => eventsOf(n).map((label) => ({ label, kind: "event" }));
  const own = /^\s*(?:-\s+)?([\w.]+)\s*:\s*/.exec(before);
  const inList = /^\s*-\s+/.test(before) || /\[[^\]]*$/.test(before);

  // a key under on: names an event
  if (above[0] === "on" && !own && !inList) return { from, options: events() };
  // the value of a key that takes events, inline or as a list item below it
  const key = own?.[1] ?? (inList ? above[0] : undefined);
  if (key && EVENT_KEYS.has(key)) return { from, options: events() };
  if (own && FILE_KEYS[own[1]!] && path.startsWith("modes/")) {
    return { from, options: n[FILE_KEYS[own[1]!]!].map((label) => ({ label, kind: "file" })) };
  }
  if (own?.[1] === "explore") return { from, options: n.modes.map((label) => ({ label, kind: "mode" })) };
  // an action line: a value under on: or under do:, after, intro or post_game
  const action = above[0] === "on" || above[1] === "on" || above[0] === "do" || /^after\s/.test(above[0] ?? "");
  if (!action || (!own && !inList && above[0] !== "do" && above[1] !== "on")) return null;
  const line = (own ? before.slice(own[0].length) : before.replace(/^\s*-\s+/, "").replace(/^.*\[\s*/, "")).replace(/^.*,\s*/, "");
  const words = line.split(/\s+/);
  if (words.length <= 1) {
    const vars = n.variables.map((label): Option => ({ label, kind: "variable" }));
    return { from, options: [...COMMANDS.map((c): Option => ({ label: c.name, kind: "command" })), ...vars] };
  }
  const command = COMMANDS.find((c) => c.name === words[0]);
  if (!command) return null;
  if (words.length > 2) return command.takes === "shot" || command.takes === "lamp" ? { from, options: COLORS.concat(STYLES).map((label) => ({ label, kind: "color" })) } : null;
  const objectsOf = (kind: string) => n.objects.filter((o) => o.kind === kind).map((o) => o.name);
  const list: Record<NonNullable<(typeof COMMANDS)[number]["takes"]>, [string[], Option["kind"]]> = {
    mode: [[...n.modes, ...n.groups], "mode"],
    audio: [n.audio, "file"],
    shot: [[...n.shots, ...n.shotGroups], "shot"],
    lamp: [n.lamps, "lamp"],
    timer: [[...objectsOf("timer"), ...n.modes], "variable"],
    awards: [objectsOf("awards"), "variable"],
    object: [[...objectsOf("counter"), ...objectsOf("accrual"), ...objectsOf("sequence")], "variable"],
    hurry: [objectsOf("hurry"), "variable"],
    event: [n.raised, "event"],
  };
  if (!command.takes) return null;
  const [labels, kind] = list[command.takes];
  return { from, options: labels.map((label) => ({ label, kind })) };
}
