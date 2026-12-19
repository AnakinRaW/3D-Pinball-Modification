// The game's shots on the playfield. Each shot of game.yml stands as a ring at its place with its
// name. With + Shot on, a click on a part the ball aims at makes a shot, whose event and lamp come
// from the machine. While a mode's file is open, the rings show what the mode does: the shots it
// lights in amber with their color and effect, and the shot whose collection starts it in blue. Every
// other part the ball aims at stands as well: dashed where a mode takes its event without a shot, such
// as a bumper or a bell, which a click opens at that line, and faint where the game leaves it alone.
import { Drawing } from "../../../Drawing";
import type { Panel } from "../../tabs";
import { addingShot, fileView, openAt, openEntry, openFile, openPath } from "./rules-state";
import { machineShots, pointOf, shotOfPart, useOfEvent } from "./shot-parts";
import { setFile, workspace } from "./workspace";
import { bare } from "./flow";
import { handlersOf, keysOf, setIn, valueOf } from "./yaml-edit";

interface ShotEntry {
  name: string;
  event?: string;
  lamp?: string;
  place?: string;
}

const RING = 11; // mm, a shot's ring
const PART_RING = 7; // mm, the ring of a part no shot names
const LABEL = 8; // mm, the text of its name

// Gets the shots of game.yml by their names.
export function shotsOf(gameYml: string): ShotEntry[] {
  return keysOf(gameYml, ["shots"]).map((name) => {
    const v = valueOf(gameYml, ["shots", name]);
    const o = (v && typeof v === "object" ? v : {}) as Record<string, unknown>;
    const text = (k: string) => (typeof o[k] === "string" ? (o[k] as string) : undefined);
    return { name, event: text("event"), lamp: text("lamp"), place: text("place") };
  });
}

// Gets the shots and groups a mode lights, with the light's words, the lamps its lamps key keeps lit
// while it runs, and the shots whose collection starts it.
export function modeMarks(modeYml: string): { lit: Map<string, string>; lamps: Map<string, string>; starts: string[] } {
  const lit = new Map<string, string>();
  for (const h of handlersOf(modeYml)) {
    for (const a of h.actions) {
      const m = /^(?:light|light_random)\s+([A-Za-z0-9_]+)\s*(.*)$/.exec(a.trim());
      if (m) lit.set(m[1]!, m[2]!.trim());
    }
  }
  const lamps = new Map<string, string>();
  const kept = valueOf(modeYml, ["lamps"]);
  if (kept && typeof kept === "object" && !Array.isArray(kept)) {
    for (const [lamp, v] of Object.entries(kept as Record<string, unknown>)) {
      const o = (v && typeof v === "object" ? v : { color: v }) as Record<string, unknown>;
      lamps.set(lamp, [o.color, o.effect].filter((w) => typeof w === "string").join(" "));
    }
  }
  const startOn = valueOf(modeYml, ["start_on"]);
  const starts = (Array.isArray(startOn) ? startOn.map(String) : typeof startOn === "string" ? [startOn] : [])
    .map(bare)
    .map((e) => /^shot\.([A-Za-z0-9_]+)\.(?:collected|hit)$/.exec(e)?.[1])
    .filter((s): s is string => !!s);
  return { lit, lamps, starts };
}

// Gets the first free name of a new shot.
function freeShot(base: string, taken: string[]): string {
  for (let i = 1; ; i++) {
    const name = i === 1 ? base : `${base}_${i}`;
    if (!taken.includes(name)) return name;
  }
}

export function ShotsView({ model, state }: Panel) {
  const w = workspace.value!;
  const game = w.files["game.yml"] ?? "";
  const shots = shotsOf(game);
  const path = openPath.value;
  const picked = path === "game.yml" && openEntry.value[0] === "shots" ? (openEntry.value[1] as string | undefined) : undefined;
  const mode = path.startsWith("modes/") ? modeMarks(w.files[path] ?? "") : null;
  // a group lights each of its shots
  const groups = (valueOf(game, ["groups"]) ?? {}) as Record<string, unknown>;
  const litWords = (name: string, lamp?: string): string | undefined => {
    if (!mode) return undefined;
    if (mode.lit.has(name)) return mode.lit.get(name) || "lit";
    if (lamp && mode.lamps.has(lamp)) return mode.lamps.get(lamp) || "lit";
    for (const [g, list] of Object.entries(groups)) if (Array.isArray(list) && list.includes(name) && mode.lit.has(g)) return mode.lit.get(g) || "lit";
    return undefined;
  };
  const onPart = (id: string): boolean => {
    const found = shotOfPart(id);
    if (addingShot.value) {
      if (!found) return true;
      const name = freeShot(found.name, shots.map((s) => s.name));
      const entry: Record<string, string> = { event: found.event, title: found.title };
      if (found.lamp) entry.lamp = found.lamp;
      setFile("game.yml", setIn(game, ["shots", name], entry));
      openFile("game.yml", ["shots", name]);
      fileView.value = "form";
      addingShot.value = false;
      return true;
    }
    const hit = found ? shots.find((s) => s.event === found.event) : undefined;
    if (hit) {
      openFile("game.yml", ["shots", hit.name]);
      return true;
    }
    const use = found ? useOfEvent(w.files, found.event) : null;
    if (use) {
      openAt(use.path, use.line);
      return true;
    }
    return false;
  };
  // the parts no shot of the game names, with the line of a mode that takes their event
  const named = new Set(shots.map((s) => s.event));
  const open = path.startsWith("modes/") ? { [path]: w.files[path] ?? "" } : null;
  const parts = machineShots()
    .filter((p) => !named.has(p.event))
    .map((p) => ({ part: p, use: useOfEvent(w.files, p.event), here: open ? useOfEvent(open, p.event) : null }));
  const marks = (
    <g class="rules-shots">
      {parts.map(({ part, use, here }) => {
        const at = pointOf(model.pf, { place: part.place });
        if (!at) return null;
        const cls = here ? "takes" : use && !mode ? "event" : "free";
        return (
          <g key={part.event} class={`rules-shot part ${cls}`} data-part-shot={part.event}>
            <circle class="ring" cx={at[0]} cy={at[1]} r={PART_RING} />
            {cls !== "free" && (
              <text x={at[0]} y={at[1] - PART_RING - 3} font-size={LABEL * 0.85} text-anchor="middle">
                {part.event}
              </text>
            )}
          </g>
        );
      })}
      {shots.map((s) => {
        const at = pointOf(model.pf, s);
        if (!at) return null;
        const lit = litWords(s.name, s.lamp);
        const start = mode?.starts.includes(s.name);
        const cls = start ? "start" : lit !== undefined ? "lit" : mode ? "faded" : picked === s.name ? "picked" : "";
        const label = start ? "start" : lit !== undefined ? lit : mode ? "" : s.name;
        return (
          <g key={s.name} class={`rules-shot ${cls}`} data-shot={s.name}>
            <circle class="halo" cx={at[0]} cy={at[1]} r={RING + 3} />
            <circle class="ring" cx={at[0]} cy={at[1]} r={RING} />
            {label && (
              <text x={at[0]} y={at[1] - RING - 3} font-size={LABEL} text-anchor="middle">
                {label}
              </text>
            )}
          </g>
        );
      })}
    </g>
  );
  return (
    <div class={`rules-playfield${addingShot.value ? " adding" : ""}${mode ? " mode" : ""}`}>
      <Drawing model={model} state={state} onPart={onPart} marks={marks} />
    </div>
  );
}
