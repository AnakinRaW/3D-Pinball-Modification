// The Flow of a game: how it progresses, drawn from the rules the loader read. A mode is a node. A
// step lies between modes: a count toward a target, which a counter, an accrual or a sequence keeps,
// or a shot a handler lights. An edge leads from what raises an event to what takes it: a lit shot's
// collection to the mode it starts, a mode's completion to the counter that counts it, a counter's
// target to the mode its handler starts. The base mode runs below everything as a band.
import type { GameRules, RuleMode, RuleObject } from "../../../../sim/game-check";

export type Column = "start" | "play" | "end";

export interface FlowNode {
  id: string;
  mode: string;
  priority: number;
  start: string | null; // the event its start names first, without a condition
  column: Column;
  x: number;
  y: number;
  w: number;
  h: number;
}

export interface FlowStep {
  id: string;
  kind: "count" | "lit";
  name: string; // the object's or the shot's name
  owner: string; // the mode that holds it
  target: number | null; // a count's target, null for a target an expression gives
  x: number;
  y: number;
  w: number;
  h: number;
  line: { file: string; line: number } | null; // where its entry stands, for a count
}

export interface FlowEdge {
  from: string;
  to: string;
  label: string | null; // the end of a mode that leads on, such as completed
}

export interface Flow {
  nodes: FlowNode[];
  steps: FlowStep[];
  edges: FlowEdge[];
  base: string | null; // the base mode's name
  width: number;
  height: number;
  columns: { column: Column; x: number; w: number }[];
}

// the sizes the Flow draws at, in its own pixels
export const SIZE = {
  node: { w: 150, h: 38, startH: 56 },
  step: { h: 30, char: 7, pad: 52 },
  gap: { x: 34, y: 24 },
  column: { start: 190, end: 150 },
  top: 40,
  base: 44,
};

const COUNTED: RuleObject["kind"][] = ["counter", "accrual", "sequence"];
// the events that start a mode as a ball starts
const BALL_START = new Set(["ball_released", "ball.launched", "play.started"]);

// Gets an event's name without its condition in braces and without its source after a colon.
export const bare = (event: string) => event.replace(/\{.*\}\s*$/, "").replace(/:\d+$/, "").trim();
// Gets the events of a handler's key, which joins several with |.
const eventsOf = (key: string) => key.replace(/[()]/g, "").split("|").map(bare).filter(Boolean);

export const modeId = (mode: string) => `mode:${mode}`;
export const countId = (mode: string, name: string) => `count:${mode}.${name}`;
export const litId = (name: string) => `lit:${name}`;

const targetOf = (o: RuleObject): number | null =>
  o.kind === "counter" ? (o.line ? null : o.target) : o.kind === "accrual" || o.kind === "sequence" ? o.texts.length : null;

// Builds the Flow of a game's rules, laid out in three columns: the modes a ball starts with, the
// play between, and the modes of a ball's end, such as the bonus.
export function flowOf(rules: GameRules, only: Set<string> | null = null): Flow {
  const base = rules.modes.find((m) => m.priority === 0) ?? null;
  const steps: FlowStep[] = [];
  const edges: FlowEdge[] = [];
  const stepById = new Map<string, FlowStep>();
  const addStep = (s: Omit<FlowStep, "x" | "y" | "w" | "h">) => {
    if (stepById.has(s.id)) return;
    const label = s.kind === "count" ? `${s.name} 0/${s.target ?? "?"} ${s.owner}` : `${s.name} lit`;
    const step = { ...s, x: 0, y: 0, w: label.length * SIZE.step.char + SIZE.step.pad, h: SIZE.step.h };
    steps.push(step);
    stepById.set(step.id, step);
  };
  const edge = (from: string | null, to: string, label: string | null = null) => {
    if (from && from !== to && !edges.some((e) => e.from === from && e.to === to)) edges.push({ from, to, label });
  };

  // the counts, in the order of the modes and their objects
  for (const m of rules.modes) {
    for (const o of m.objects.filter((o) => COUNTED.includes(o.kind))) {
      addStep({ id: countId(m.name, o.name), kind: "count", name: o.name, owner: m.name, target: targetOf(o), line: { file: o.at.file, line: o.at.line } });
    }
  }
  const countOf = (name: string): string | null => {
    for (const m of rules.modes) if (stepById.has(countId(m.name, name))) return countId(m.name, name);
    return null;
  };
  // the shots the handlers light, one step a shot, owned by the first mode that lights it
  const lightsOf = (action: string) => /^(?:light|light_random|rove)\s+([A-Za-z0-9_]+)/.exec(action.trim())?.[1] ?? null;
  for (const m of rules.modes) {
    for (const h of m.handlers) for (const a of h.actions) {
      const shot = lightsOf(a);
      if (shot) addStep({ id: litId(shot), kind: "lit", name: shot, owner: m.name, target: null, line: null });
    }
  }
  const litOf = (name: string): string | null => steps.find((s) => s.kind === "lit" && s.name === name)?.id ?? null;
  // the handlers that raise an event the game names, with their mode
  const raisers = (event: string) =>
    rules.modes.flatMap((m) => m.handlers.filter((h) => h.actions.some((a) => new RegExp(`^raise\\s+${event}\\b`).test(a.trim()))).map((h) => ({ m, h })));

  // What raises an event in the Flow: a count, a lit shot, a mode, or what lets a raise run. depth
  // stops a loop of raises.
  const sourceOf = (event: string, depth = 0): { id: string; label: string | null } | null => {
    const [kind, name, what] = event.split(".");
    if (kind === "mode" && name && what && rules.modes.some((m) => m.name === name)) return { id: modeId(name), label: what };
    if ((kind === "counter" || kind === "accrual" || kind === "sequence") && name && what === "done") {
      const id = countOf(name);
      return id ? { id, label: null } : null;
    }
    if ((kind === "shot" || kind === "group") && name && (what === "collected" || what === "complete")) {
      const id = litOf(name);
      return id ? { id, label: null } : null;
    }
    if (!event.includes(".") && depth < 4) {
      for (const { m, h } of raisers(event)) {
        const from = eventsOf(h.event).map((e) => sourceOf(e, depth + 1)).find((s) => s) ?? (m === base ? null : { id: modeId(m.name), label: null });
        if (from) return from;
      }
    }
    return null;
  };

  for (const m of rules.modes) {
    for (const e of m.startOn.map(bare)) {
      const s = sourceOf(e);
      if (s) edge(s.id, modeId(m.name), s.label);
    }
    for (const h of m.handlers) {
      const from = eventsOf(h.event).map((e) => sourceOf(e)).find((s) => s) ?? (m === base ? null : { id: modeId(m.name), label: null });
      for (const a of h.actions) {
        const start = /^start\s+([A-Za-z0-9_]+)/.exec(a.trim())?.[1];
        if (start && rules.modes.some((x) => x.name === start)) edge(from?.id ?? null, modeId(start), from?.label ?? null);
        const shot = lightsOf(a);
        if (shot) edge(from?.id ?? null, litId(shot), from?.label ?? null);
      }
    }
    for (const o of m.objects.filter((o) => COUNTED.includes(o.kind))) {
      for (const e of o.texts.map(bare)) {
        const s = sourceOf(e);
        if (s) edge(s.id, countId(m.name, o.name), s.label);
      }
    }
  }
  // the base mode runs below everything, so no edge leads from it or to it
  const baseId = base ? modeId(base.name) : null;
  const shown = edges.filter((e) => e.from !== baseId && e.to !== baseId);
  if (!only) return layout(rules, base, steps, shown);
  // a narrowed Flow lays out what it keeps, so the feature fills the stage
  const kept = { ...rules, modes: rules.modes.filter((m) => m === base || only.has(modeId(m.name))) };
  return layout(kept, base, steps.filter((s) => only.has(s.id)), shown.filter((e) => only.has(e.from) && only.has(e.to)));
}

function columnOf(m: RuleMode): Column {
  const starts = m.startOn.map(bare);
  if (m.bonus || starts.includes("ball.ended")) return "end";
  if (m.runsPlay || starts.some((e) => BALL_START.has(e))) return "start";
  return "play";
}

// Lays the Flow out: the columns of a ball's start and end at the sides, and between them the play
// in layers, each element one layer right of the furthest element that leads to it.
function layout(rules: GameRules, base: RuleMode | null, steps: FlowStep[], edges: FlowEdge[]): Flow {
  const nodes: FlowNode[] = rules.modes
    .filter((m) => m !== base)
    .sort((a, b) => b.priority - a.priority || a.name.localeCompare(b.name))
    .map((m) => {
      const start = m.startOn[0] ? bare(m.startOn[0]) : m.bonus ? "ball.ended" : null;
      const column = columnOf(m);
      const shownStart = column === "play" ? null : start;
      return { id: modeId(m.name), mode: m.name, priority: m.priority, start: shownStart, column, x: 0, y: 0, w: SIZE.node.w, h: shownStart ? SIZE.node.startH : SIZE.node.h };
    });
  const play: (FlowNode | FlowStep)[] = [...steps, ...nodes.filter((n) => n.column === "play")];
  const inPlay = new Set(play.map((p) => p.id));
  // the layer of each element of the play, from the longest way that leads to it
  const layer = new Map<string, number>(play.map((p) => [p.id, 0]));
  for (let pass = 0; pass < play.length; pass++) {
    let moved = false;
    for (const e of edges) {
      if (!inPlay.has(e.from) || !inPlay.has(e.to)) continue;
      const next = layer.get(e.from)! + 1;
      if (next > layer.get(e.to)! && next < play.length) {
        layer.set(e.to, next);
        moved = true;
      }
    }
    if (!moved) break;
  }
  const layers: (FlowNode | FlowStep)[][] = [];
  for (const p of play) (layers[layer.get(p.id)!] ??= []).push(p);
  const startX = 0;
  let x = SIZE.column.start + SIZE.gap.x;
  let bottom = SIZE.top;
  for (const l of layers.filter(Boolean)) {
    let y = SIZE.top + SIZE.gap.y;
    const w = Math.max(...l.map((p) => p.w));
    for (const p of l) {
      p.x = x + (w - p.w) / 2;
      p.y = y;
      y += p.h + SIZE.gap.y * 2;
    }
    bottom = Math.max(bottom, y);
    x += w + SIZE.gap.x;
  }
  const playEnd = Math.max(x, SIZE.column.start + SIZE.gap.x + 200);
  const stack = (column: Column, left: number) => {
    let y = SIZE.top + SIZE.gap.y;
    for (const n of nodes.filter((n) => n.column === column)) {
      n.x = left;
      n.y = y;
      y += n.h + SIZE.gap.y * 2;
    }
    bottom = Math.max(bottom, y);
  };
  stack("start", startX + (SIZE.column.start - SIZE.node.w) / 2);
  stack("end", playEnd + (SIZE.column.end - SIZE.node.w) / 2);
  const width = playEnd + SIZE.column.end;
  return {
    nodes,
    steps,
    edges,
    base: base?.name ?? null,
    width,
    height: bottom + SIZE.base + SIZE.gap.y,
    columns: [
      { column: "start", x: 0, w: SIZE.column.start },
      { column: "play", x: SIZE.column.start, w: playEnd - SIZE.column.start },
      { column: "end", x: playEnd, w: SIZE.column.end },
    ],
  };
}

// Gets the elements a feature of the rule card narrows the Flow to: the mode that explains it, what
// leads to that mode back to the modes before, and what follows from it up to the next modes. A line
// without a mode narrows to the steps of its shots and their neighbors.
export function narrowTo(flow: Flow, explore: string | null, shots: string[]): Set<string> {
  const keep = new Set<string>();
  const isMode = (id: string) => id.startsWith("mode:");
  const walk = (from: string, forward: boolean) => {
    const todo = [from];
    while (todo.length) {
      const id = todo.pop()!;
      for (const e of flow.edges) {
        const [a, b] = forward ? [e.from, e.to] : [e.to, e.from];
        if (a !== id || keep.has(b)) continue;
        keep.add(b);
        if (!isMode(b)) todo.push(b);
      }
    }
  };
  if (explore) {
    const id = modeId(explore);
    keep.add(id);
    for (const s of flow.steps) if (s.owner === explore) keep.add(s.id);
    for (const k of [...keep]) {
      walk(k, false);
      walk(k, true);
    }
  } else {
    for (const s of flow.steps.filter((s) => shots.includes(s.name))) {
      keep.add(s.id);
      walk(s.id, false);
      walk(s.id, true);
    }
  }
  return keep;
}

// Gets the edges of a Flow as curves between the sides of their ends: across from left to right,
// and down from the bottom to the top where the target lies below its source.
export function curveOf(flow: Flow, e: FlowEdge): { d: string; mid: [number, number] } | null {
  const all = new Map<string, { x: number; y: number; w: number; h: number }>([...flow.nodes, ...flow.steps].map((n) => [n.id, n]));
  const a = all.get(e.from);
  const b = all.get(e.to);
  if (!a || !b) return null;
  const down = b.x < a.x + a.w && b.x + b.w > a.x;
  if (down) {
    const [x1, y1] = [a.x + a.w / 2, b.y > a.y ? a.y + a.h : a.y];
    const [x2, y2] = [b.x + b.w / 2, b.y > a.y ? b.y : b.y + b.h];
    const my = (y1 + y2) / 2;
    return { d: `M${x1},${y1} C${x1},${my} ${x2},${my} ${x2},${y2}`, mid: [(x1 + x2) / 2, my] };
  }
  const forward = b.x >= a.x;
  const [x1, y1] = [forward ? a.x + a.w : a.x, a.y + a.h / 2];
  const [x2, y2] = [forward ? b.x : b.x + b.w, b.y + b.h / 2];
  const mx = (x1 + x2) / 2;
  return { d: `M${x1},${y1} C${mx},${y1} ${mx},${y2} ${x2},${y2}`, mid: [mx, (y1 + y2) / 2] };
}

// Gets the paths through an element or an edge of a Flow: what leads to it back to the modes before,
// and what follows from it up to the modes after. A path runs on through a count or a lit shot and
// ends at a mode, so a mode brings forward its neighbors and no more. An edge is named "from>to".
export function pathThrough(flow: Flow, seed: { node: string } | { edge: string }): { ids: Set<string>; edges: Set<string> } {
  const ids = new Set<string>();
  const edges = new Set<string>();
  const isMode = (id: string) => id.startsWith("mode:");
  const walk = (start: string, forward: boolean, fromStart: boolean) => {
    const todo = [start];
    const seen = new Set(todo);
    while (todo.length) {
      const id = todo.pop()!;
      ids.add(id);
      if (isMode(id) && (id !== start || !fromStart)) continue;
      for (const e of flow.edges) {
        const [a, b] = forward ? [e.from, e.to] : [e.to, e.from];
        if (a !== id) continue;
        edges.add(`${e.from}>${e.to}`);
        if (!seen.has(b)) {
          seen.add(b);
          todo.push(b);
        }
      }
    }
  };
  if ("node" in seed) {
    walk(seed.node, false, true);
    walk(seed.node, true, true);
  } else {
    const [from, to] = seed.edge.split(">");
    edges.add(seed.edge);
    walk(from!, false, false);
    walk(to!, true, false);
  }
  return { ids, edges };
}

// Gets whether a mode leads to another element of the Flow or is led to, so that its part of the
// Flow can open alone.
export const opensPart = (flow: Flow, mode: string) => flow.edges.some((e) => e.from === modeId(mode) || e.to === modeId(mode));
