// One rule of a game, step by step, as the rules explorer's second level shows it: the mode's steps
// with the figures in their braces filled from the definition, and for each step an arrow from the
// flipper the shot is made from along the ball's way to the shot. The arrow is a trail of chevrons,
// which a clock lays down one after another.
import type { GameRules, RuleMode, RuleObject } from "../sim/game-check";
import { seeThrough, type Playfield, type Point } from "./playfield";
import { shotNames, shotOf, type Badge, type CardShot, type GameWords } from "./rule-card";

const CHEVRON_MM = 10; // the distance between two chevrons of a trail
// the trail's clock: how long one chevron takes to appear, and how long a finished trail stands
export const TRAIL = { chevronMs: 55, holdMs: 1200 };

// A time in milliseconds as the game files write it: 1500ms, 20s.
export function duration(ms: number): string {
  return ms >= 1000 && ms % 1000 === 0 ? `${ms / 1000}s` : `${ms}ms`;
}

const amount = (n: number) => n.toLocaleString("en-US");

// the figure an object shows under a name, as game-files.md lists them by kind
function objectFigure(o: RuleObject, field: string): string | null {
  const time = ["timer", "hurry", "sequence", "combo", "choice"].includes(o.kind) ? (o.msLine ?? duration(o.ms)) : null;
  switch (field) {
    case "target":
      return o.kind === "counter" ? (o.line ?? amount(o.target)) : null;
    case "count":
      return o.kind === "awards" ? amount(o.target) : null;
    case "from":
      return o.kind === "hurry" ? (o.line ?? amount(o.from)) : null;
    case "to":
      return o.kind === "hurry" ? (o.toLine ?? amount(o.to)) : null;
    case "tick":
      return o.kind === "timer" ? duration(o.tickMs) : null;
    case "time":
      return time;
  }
  return null;
}

// the objects a text may name: its mode's, then those no mode holds, then another mode's
function objectNamed(rules: GameRules, mode: RuleMode | null, name: string): RuleObject | undefined {
  const named = (o: RuleObject) => o.name === name;
  return (
    mode?.objects.find(named) ??
    rules.objects.find(named) ??
    rules.modes.flatMap((m) => m.objects).find(named)
  );
}

// The figure a brace names: an object's figure, a mode's timeout, a setting's default or a variable's
// start. A name the definition lacks stays as written, which the firmware's loader reports.
export function figureOf(rules: GameRules, mode: RuleMode | null, name: string): string {
  const [head, field] = name.split(".") as [string, string | undefined];
  if (field) {
    if (field === "timeout") {
      const m = rules.modes.find((x) => x.name === head);
      if (m) return m.timeoutLine ?? duration(m.timeoutMs);
    }
    const o = objectNamed(rules, mode, head);
    const f = o && objectFigure(o, field);
    return f ?? `{${name}}`;
  }
  const setting = rules.settings.find((s) => s.name === head);
  if (setting) return setting.options[setting.start] ?? amount(setting.start);
  const variable = rules.variables.find((v) => v.name === head);
  return variable ? amount(variable.start) : `{${name}}`;
}

// A step's text, or a card line's with the mode it explores or none, with its braces filled.
export const fillBraces = (rules: GameRules, mode: RuleMode | null, text: string) =>
  text.replace(/\{([a-z0-9_.]+)\}/g, (_, name: string) => figureOf(rules, mode, name));

export interface RuleStep {
  number: number;
  text: string; // with its braces filled
  shots: CardShot[];
  count: number | null; // how often the step repeats its shot, for a counter
  time: string | null; // the clock the step runs against
}

export interface ExploredRule {
  mode: string;
  title: string;
  about: string;
  steps: RuleStep[];
}

// a step's clock: its object's time, else the time of a timer or a mode's timeout its text names
function stepTime(rules: GameRules, mode: RuleMode, object: RuleObject | undefined, text: string): string | null {
  const own = object && objectFigure(object, "time");
  if (own) return own;
  for (const m of text.matchAll(/\{([a-z0-9_]+)\.(time|timeout)\}/g)) {
    if (m[2] === "timeout") {
      const timed = rules.modes.find((x) => x.name === m[1]);
      if (timed?.timeoutLine) return timed.timeoutLine;
      if (timed?.timeoutMs) return duration(timed.timeoutMs);
      continue;
    }
    const o = objectNamed(rules, mode, m[1]!);
    if (o?.kind === "timer") return o.msLine ?? duration(o.ms);
  }
  return null;
}

// The steps of a mode, with their shots and figures, null for a mode without steps.
export function exploreOf(rules: GameRules, words: GameWords, pf: Playfield, name: string): ExploredRule | null {
  const mode = rules.modes.find((m) => m.name === name);
  const w = words.modes.get(name);
  if (!mode || !w || w.steps.length === 0) return null;
  const steps = w.steps.map((s, i) => {
    const object = s.object ? objectNamed(rules, mode, s.object) : undefined;
    return {
      number: i + 1,
      text: fillBraces(rules, mode, s.text),
      shots: s.shots.flatMap((n) => shotNames(rules, n)).map((n) => shotOf(rules, words, pf, n)),
      count: object?.kind === "counter" ? object.target : null,
      time: stepTime(rules, mode, object, s.text),
    };
  });
  return { mode: name, title: w.title ?? name, about: w.about ?? "", steps };
}

// a chevron of a trail: where it stands, which way it points in radians, and how far along the way
export interface Chevron {
  at: Point;
  angle: number;
  dist: number; // mm from the flipper
}

// An arrow of a step: the way from the flipper to the shot through its corners, each with the drawing id
// it stands at, smoothed into points with their distance from the flipper, and the chevrons along it.
export interface Arrow {
  step: number;
  ids: string[];
  corners: number[]; // how far along the way each id stands, in mm
  points: Point[];
  dists: number[];
  length: number;
  chevrons: Chevron[];
  faded: boolean; // a step already done
}

// The way of a shot's ball: the flipper's bat, the placements of its path, the shot.
export function wayOf(shot: CardShot, pf: Playfield): { points: Point[]; ids: string[] } | null {
  if (!shot.at || !shot.id) return null;
  const ids = [`flipper-${shot.from}-bat`, ...shot.path, shot.id];
  const found = ids.filter((id) => {
    const item = pf.items.get(id);
    return !!item && "point" in item;
  });
  if (found.length < 2 || found[0] !== ids[0]) return null;
  const points = found.map((id) => (pf.items.get(id) as { point: Point }).point);
  return { points, ids: found };
}

const SAMPLE_MM = 2; // the distance between two points of a smoothed way

// A centripetal Catmull-Rom curve through the corners, as points about SAMPLE_MM apart. It passes every
// corner without overshooting it, and the index of each corner's point comes with it.
export function smoothWay(corners: Point[]): { points: Point[]; at: number[] } {
  const n = corners.length;
  const p = (i: number): Point => {
    if (i < 0) return [2 * corners[0]![0] - corners[1]![0], 2 * corners[0]![1] - corners[1]![1]];
    if (i >= n) return [2 * corners[n - 1]![0] - corners[n - 2]![0], 2 * corners[n - 1]![1] - corners[n - 2]![1]];
    return corners[i]!;
  };
  const knot = (a: Point, b: Point) => Math.max(Math.sqrt(Math.hypot(b[0] - a[0], b[1] - a[1])), 1e-6);
  const mix = (a: Point, b: Point, ta: number, tb: number, t: number): Point => {
    const u = (t - ta) / (tb - ta);
    return [a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u];
  };
  const points: Point[] = [corners[0]!];
  const at = [0];
  for (let i = 0; i + 1 < n; i++) {
    const [p0, p1, p2, p3] = [p(i - 1), p(i), p(i + 1), p(i + 2)];
    const t1 = knot(p0, p1);
    const t2 = t1 + knot(p1, p2);
    const t3 = t2 + knot(p2, p3);
    const steps = Math.max(1, Math.ceil(Math.hypot(p2[0] - p1[0], p2[1] - p1[1]) / SAMPLE_MM));
    for (let k = 1; k <= steps; k++) {
      const t = t1 + ((t2 - t1) * k) / steps;
      const a1 = mix(p0, p1, 0, t1, t);
      const a2 = mix(p1, p2, t1, t2, t);
      const a3 = mix(p2, p3, t2, t3, t);
      points.push(mix(mix(a1, a2, 0, t2, t), mix(a2, a3, t1, t3, t), t1, t2, t));
    }
    at.push(points.length - 1);
  }
  return { points, at };
}

// How far along the points each one stands, from the first.
export function distsOf(points: Point[]): number[] {
  const out = [0];
  for (let i = 1; i < points.length; i++) {
    const [a, b] = [points[i - 1]!, points[i]!];
    out.push(out[i - 1]! + Math.hypot(b[0] - a[0], b[1] - a[1]));
  }
  return out;
}

// The point d mm along the way and the direction the way runs there, in radians.
export function along(points: Point[], dists: number[], d: number): { at: Point; angle: number } {
  let i = 1;
  while (i < points.length - 1 && dists[i]! < d) i++;
  const [a, b] = [points[i - 1]!, points[i]!];
  const span = dists[i]! - dists[i - 1]!;
  const u = span > 0 ? Math.min(1, Math.max(0, (d - dists[i - 1]!) / span)) : 1;
  return { at: [a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u], angle: Math.atan2(b[1] - a[1], b[0] - a[0]) };
}

// The mm of the way behind an arrow's head that give its direction, so the short stretches of the smoothed
// way do not turn the head from one frame to the next.
export const HEAD_AIM_MM = 8;

// The head of an arrow laid d mm along its way: its tip at the front, pointing from HEAD_AIM_MM behind it.
export function headAt(points: Point[], dists: number[], d: number): { at: Point; angle: number } {
  const length = dists[dists.length - 1] ?? 0;
  const tip = Math.min(Math.max(d, HEAD_AIM_MM), length);
  const front = along(points, dists, tip).at;
  const back = along(points, dists, Math.max(0, tip - HEAD_AIM_MM)).at;
  return { at: along(points, dists, d).at, angle: Math.atan2(front[1] - back[1], front[0] - back[0]) };
}

// Chevrons every CHEVRON_MM along the points, each pointing the way the points run.
export function chevronsOf(points: Point[]): Chevron[] {
  const dists = distsOf(points);
  const length = dists[dists.length - 1] ?? 0;
  const out: Chevron[] = [];
  for (let d = CHEVRON_MM / 2; d <= length; d += CHEVRON_MM) out.push({ ...along(points, dists, d), dist: d });
  return out;
}

// The arrows of a rule's steps, one for each shot with a way.
export function arrowsOf(rule: ExploredRule, pf: Playfield, done: number): Arrow[] {
  return rule.steps.flatMap((s, i) =>
    s.shots.flatMap((shot) => {
      const way = wayOf(shot, pf);
      if (!way) return [];
      const { points, at } = smoothWay(way.points);
      const dists = distsOf(points);
      return [
        {
          step: s.number,
          ids: way.ids,
          corners: at.map((k) => dists[k]!),
          points,
          dists,
          length: dists[dists.length - 1]!,
          chevrons: chevronsOf(points),
          faded: i < done,
        },
      ];
    }),
  );
}

// The ramps above the shots the arrows point at, which the views show see-through, as the feature
// windows name them. A lamp's shot looks under the placement the lamp sits on. A ramp an arrow runs
// along stays as it is, since it shows the way.
export function coversOf(arrows: Arrow[], pf: Playfield, ramps: ReadonlySet<string>): string[] {
  const out = new Set<string>();
  for (const a of arrows) {
    const shot = a.ids[a.ids.length - 1];
    if (!shot) continue;
    const on = pf.lamps.find((l) => l.id === shot)?.on;
    for (const id of seeThrough(pf, on ? [shot, on] : [shot])) if (ramps.has(id) && !a.ids.includes(id)) out.add(id);
  }
  return [...out].sort();
}

// A step's badges, with its count and its time beside the number.
export function stepBadges(step: RuleStep): Badge[] {
  const note = [step.count !== null && `×${step.count}`, step.time].filter(Boolean).join(" · ");
  return step.shots
    .filter((s) => s.id && s.at)
    .map((s) => ({ number: step.number, id: s.id!, at: s.at!, ...(note ? { note } : {}) }));
}

// How many chevrons of each arrow stand at time t, as a fraction that grows without steps: the arrows lay
// themselves down one after another, the whole stands for holdMs, and it begins again.
export function trailAt(t: number, counts: number[], clock = TRAIL): number[] {
  const total = counts.reduce((a, b) => a + b, 0);
  if (total === 0) return counts.map(() => 0);
  let step = (t % (total * clock.chevronMs + clock.holdMs)) / clock.chevronMs;
  return counts.map((n) => {
    const shown = Math.max(0, Math.min(n, step));
    step -= n;
    return shown;
  });
}
