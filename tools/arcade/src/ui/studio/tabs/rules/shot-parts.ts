// The shots a click on the drawing makes: for each part the ball aims at, the pinball event that hits
// it and the lamp of the machine config that marks it. The events and their sources follow
// pinball-event.h, the lamps the machine config, and a part's lamp sits on it in the drawing.
import type { Playfield, Point } from "../../../../model/playfield";

export interface ShotPart {
  name: string; // the shot's name the game gets at first
  title: string;
  event: string;
  lamp: string | null;
  place: string; // the drawing's part the shot's mark stands on
}

const shot = (name: string, title: string, event: string, lamp: string | null, place: string, parts: string[]) =>
  ({ shot: { name, title, event, lamp, place }, parts });

const SHOTS = [
  shot("green", "Green ramp", "ramp_passed:1", "arrow_left_inner", "arrow-left-inner", ["ramp-orbit-left", "ramp-orbit-right", "ir-ramp-green", "lamp-arrow-left-inner"]),
  shot("blue", "Blue ramp", "ramp_passed:2", "arrow_center", "arrow-center", ["ramp-blue", "ir-ramp-blue", "lamp-arrow-center"]),
  shot("red", "Red ramp", "ramp_passed:3", "arrow_right", "arrow-right", ["wire-ramp", "ir-ramp-red", "lamp-arrow-right"]),
  shot("spinner", "Spinner", "sea_lion_shot", "arrow_left_outer", "sea-lion", ["spinner", "lamp-arrow-left-outer"]),
  shot("scoop", "Scoop", "ball_in_scoop", "scoop", "ball-scoop", ["diffuser-scoop", "ir-scoop", "lamp-scoop"]),
  shot("orbit", "Orbit", "orbit_passed", null, "ir-orbit-top", ["orbit-wall", "ramp-kicker"]),
  ...[1, 2, 3].map((i) =>
    shot(`lane_${i}`, `Top lane ${i}`, `top_lane_passed:${i}`, `top_lane_${i}`, `diffuser-top-lane-${i}`, [`top-lane-guide-${i}`, `ir-top-lane-${i}`, `lamp-top-lane-${i}`]),
  ),
  ...(["left_outer", "left_inner", "right_inner", "right_outer"] as const).map((side, k) =>
    shot(`in_${k + 1}`, `Inlane ${k + 1}`, `inlane_passed:${k + 1}`, `inlane_${side}`, `diffuser-inlane-${side.replace("_", "-")}`, [
      `ir-inlane-${side.replace("_", "-")}`,
      `lamp-inlane-${side.replace("_", "-")}`,
    ]),
  ),
  shot("target_l", "Left target", "target_hit:1", "target_left", "target-left", ["diffuser-target-left", "lamp-target-left"]),
  shot("target_r", "Right target", "target_hit:2", "target_right", "target-right", ["diffuser-target-right", "lamp-target-right"]),
  ...[1, 2, 3].map((i) => shot(`bumper_${i}`, `Bumper ${i}`, `bumper_hit:${i}`, null, `bumper-${i}`, [])),
  shot("bell_top", "Top bell", "bell_hit:1", null, "bell-top", []),
  shot("bell_right", "Right bell", "bell_hit:2", null, "bell-right", []),
];

// Gets every part of the machine the ball aims at, as the shot a click on it makes.
export const machineShots = (): ShotPart[] => SHOTS.map((s) => s.shot);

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
  return SHOTS.find((s) => s.shot.place === id || s.parts.includes(id))?.shot ?? null;
}

// Gets the shot whose event a shot of a game names, for its place on the drawing.
export function partOfEvent(event: string): ShotPart | null {
  return SHOTS.find((s) => s.shot.event === event)?.shot ?? null;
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
