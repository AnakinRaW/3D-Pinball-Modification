// The shots a click on the drawing makes: for each part the ball aims at, the machine config's shot,
// with the pinball event that hits it and the lamp that marks it. The Arcade's map adds the further
// parts of the drawing a click on stands for the shot.
import { loadConfig, loadMachineMap } from "../../../../model/config";
import type { Playfield, Point } from "../../../../model/playfield";
import { sources } from "../../../../sources";

export interface ShotPart {
  name: string; // the machine shot's name, which a game names it by
  title: string;
  event: string;
  lamp: string | null;
  place: string; // the drawing's part the shot's mark stands on
}

// the machine config's shots, each with the parts a click on stands for it, read once
let read: { shot: ShotPart; parts: string[] }[] | null = null;

function shots(): { shot: ShotPart; parts: string[] }[] {
  if (read) return read;
  const parts = loadMachineMap(sources.machineYml).shotParts;
  read = loadConfig(sources.configYml).shots.map((s) => ({
    shot: { name: s.name, title: s.title, event: s.event, lamp: s.lamp, place: s.place ?? "" },
    parts: parts[s.name] ?? [],
  }));
  return read;
}

// Gets every shot the machine config offers, as the shot a click on its part makes.
export const machineShots = (): ShotPart[] => shots().map((s) => s.shot);

// Gets the groups of shots the machine config suggests, by their names.
export const machineShotGroups = (): Record<string, string[]> => loadConfig(sources.configYml).shotGroups;

// a shot of a game: a machine shot with the keys the game overrides, or a shot game.yml adds
export interface GameShot {
  name: string;
  title?: string;
  event?: string;
  lamp?: string;
  place?: string;
  machine: boolean; // the machine config offers it
  entry: boolean; // game.yml holds an entry of it
}

// Gets whether a game's files name a shot: in a key or an expression as shot.<name>, after an action
// that lights or moves a shot, or in a list of shots of a group, the rule card or a step. A shot's
// name such as red stands for a color as well, so a bare word elsewhere does not count.
function namesShot(files: Record<string, string>, lists: string[][], name: string): boolean {
  const re = new RegExp(`(?<![\\w-])shot\\.${name}\\.|\\b(?:light|unlight|light_random|rove)\\s+${name}(?![\\w-])`);
  return lists.some((l) => l.includes(name)) || Object.values(files).some((t) => re.test(t));
}

// Gets the shots a game holds: every shot of game.yml, the machine's merged under it, and every
// machine shot a file of the game names without an entry, such as in a handler or a group. The lists
// are those of the game's groups, its rule card and its steps.
export function gameShots(
  files: Record<string, string>,
  entryOf: (name: string) => Record<string, unknown> | null,
  entries: string[],
  lists: string[][],
): GameShot[] {
  const text = (o: Record<string, unknown>, k: string) => (typeof o[k] === "string" ? (o[k] as string) : undefined);
  const out: GameShot[] = [];
  for (const s of machineShots()) {
    const has = entries.includes(s.name);
    if (!has && !namesShot(files, lists, s.name)) continue;
    const o = (has ? entryOf(s.name) : null) ?? {};
    out.push({
      name: s.name,
      title: text(o, "title") ?? s.title,
      event: text(o, "event") ?? s.event,
      lamp: text(o, "lamp") ?? s.lamp ?? undefined,
      place: text(o, "place") ?? (s.place || undefined),
      machine: true,
      entry: has,
    });
  }
  for (const name of entries.filter((n) => !out.some((s) => s.name === n))) {
    const o = entryOf(name) ?? {};
    out.push({ name, title: text(o, "title"), event: text(o, "event"), lamp: text(o, "lamp"), place: text(o, "place"), machine: false, entry: true });
  }
  return out;
}

// Gets the first line of a game's modes whose text names an event, such as a handler's key: the
// event with its source, or the event without one, which takes every source.
export function useOfEvent(files: Record<string, string>, event: string): { path: string; line: number } | null {
  const [name, source] = event.split(":");
  // the event without a source stands before anything but a word or a source, such as a key's colon
  const re = new RegExp(`\\b${name}(?:${source ? `:${source}\\b|` : ""}(?!\\w|:\\w))`);
  for (const path of Object.keys(files).filter((p) => /^modes\/[^/]+\.yml$/.test(p)).sort()) {
    const i = files[path]!.split("\n").findIndex((l) => !/^\s*#/.test(l) && re.test(l));
    if (i >= 0) return { path, line: i + 1 };
  }
  return null;
}

// Gets the shot a part of the drawing stands for, null for a part the ball does not aim at.
export function shotOfPart(id: string): ShotPart | null {
  return shots().find((s) => s.shot.place === id || s.parts.includes(id))?.shot ?? null;
}

// Gets the shot whose event a shot of a game names, for its place on the drawing.
export function partOfEvent(event: string): ShotPart | null {
  return shots().find((s) => s.shot.event === event)?.shot ?? null;
}

// Gets where a shot's mark stands on the drawing: the part its place or its lamp names, or the part
// its event hits.
export function pointOf(pf: Playfield, shot: { place?: string | null; lamp?: string | null; event?: string | null }): Point | null {
  const ids = [shot.place, shot.lamp ? `lamp-${shot.lamp.replace(/_/g, "-")}` : null, shot.event ? partOfEvent(shot.event)?.place : null];
  for (const id of ids) {
    const item = id ? pf.items.get(id) : undefined;
    if (item && "point" in item && item.point) return item.point;
  }
  return null;
}
