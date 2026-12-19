// The Flow of a game: how it progresses, drawn from the rules the loader read. A mode is a node. A
// step lies between modes: a count toward a target, which a counter, an accrual or a sequence keeps,
// or a shot a handler lights. An edge leads from what raises an event to what takes it: a lit shot's
// collection to the mode it starts, a mode's completion to the counter that counts it, a counter's
// target to the mode its handler starts. The base mode runs below everything as a band. dagre lays
// the play out in layers and orders each layer so that few edges cross.
import dagre from "@dagrejs/dagre";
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
  points?: [number, number][]; // the way the layout routes it, around the elements between its ends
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

// a mode or a step of the Flow a search finds, with its box
export interface FlowHit {
  id: string;
  x: number;
  y: number;
  w: number;
  h: number;
}

// the sizes the Flow draws at, in its own pixels
export const SIZE = {
  node: { w: 150, h: 38, startH: 56 },
  step: { h: 30, char: 7, pad: 52 },
  gap: { x: 34, y: 24, edge: 12, layer: 24 },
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

// the anchors that hold the modes of a ball's start in the first layer and those of its end in the last
const ANCHOR = { start: "@start", end: "@end" };
// how strongly an anchor pulls its modes, against the pull of an ordinary edge
const ANCHOR_WEIGHT = 8;

// Lays the Flow out with dagre in layers from left to right, so few edges cross: the modes of a ball's
// start in the first layer, those of its end in the last, and the play between them. An anchor before
// the first layer leads to each start mode and, one layer further, to each element of the play that
// nothing leads to. Each end mode and each element of the play that leads nowhere leads to an anchor
// after the last layer in the same way.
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
  const all: (FlowNode | FlowStep)[] = [...nodes, ...steps];
  const columnOfId = new Map<string, Column>(all.map((b) => [b.id, "column" in b ? b.column : "play"]));
  const laid = edges.filter((e) => columnOfId.has(e.from) && columnOfId.has(e.to) && e.from !== e.to);
  // An edge into a mode of a ball's start, or out of a mode of its end, runs against the layers and
  // is laid out turned around, so it adds no layer. Of two edges between the same elements the
  // first is laid out.
  const against = (e: FlowEdge) => columnOfId.get(e.to) === "start" || columnOfId.get(e.from) === "end";
  const graphOf = (back: Set<FlowEdge>) => {
    const g = new dagre.graphlib.Graph({ multigraph: false });
    // The greedy breaking of cycles turns the fewest edges around, which keeps the layers few.
    g.setGraph({ rankdir: "LR", acyclicer: "greedy", nodesep: SIZE.gap.y, ranksep: SIZE.gap.layer, edgesep: SIZE.gap.edge, marginx: 0, marginy: 0 });
    g.setDefaultEdgeLabel(() => ({}));
    for (const b of all) g.setNode(b.id, { width: b.w, height: b.h });
    for (const e of laid) {
      if (back.has(e)) continue;
      const [a, b] = against(e) ? [e.to, e.from] : [e.from, e.to];
      if (!g.hasEdge(a, b) && !g.hasEdge(b, a)) g.setEdge(a, b, {});
    }
    if (!all.length) return g;
    g.setNode(ANCHOR.start, { width: 0, height: 0 });
    g.setNode(ANCHOR.end, { width: 0, height: 0 });
    const into = new Set(laid.filter((e) => !back.has(e)).map((e) => e.to));
    const out = new Set(laid.filter((e) => !back.has(e)).map((e) => e.from));
    for (const b of all) {
      const column = columnOfId.get(b.id);
      if (column === "start") g.setEdge(ANCHOR.start, b.id, { minlen: 1, weight: ANCHOR_WEIGHT });
      else if (!into.has(b.id)) g.setEdge(ANCHOR.start, b.id, { minlen: 2, weight: 0 });
      if (column === "end") g.setEdge(b.id, ANCHOR.end, { minlen: 1, weight: ANCHOR_WEIGHT });
      else if (!out.has(b.id)) g.setEdge(b.id, ANCHOR.end, { minlen: 2, weight: 0 });
    }
    dagre.layout(g);
    return g;
  };
  // A first layout finds the edges that close a cycle: those of the play that lead back to an
  // element in their layer or before it. The layout is made again without them, so they route no
  // long way around the layers. They are drawn as a plain curve.
  const first = graphOf(new Set());
  const xOf = (id: string) => first.node(id)?.x ?? 0;
  const back = new Set(laid.filter((e) => !against(e) && xOf(e.from) >= xOf(e.to)));
  const g = back.size ? graphOf(back) : first;
  // the layout's left edge, past the start anchor, and its top
  const real = all.map((b) => g.node(b.id)).filter((n) => n?.x !== undefined);
  const minX = real.length ? Math.min(...real.map((n) => n.x! - n.width / 2)) : 0;
  const minY = real.length ? Math.min(...real.map((n) => n.y! - n.height / 2)) : 0;
  const top = SIZE.top + SIZE.gap.y;
  const shift = (x: number, y: number): [number, number] => [x - minX + SIZE.gap.x, y - minY + top];
  let right = SIZE.gap.x;
  let bottom = SIZE.top;
  for (const b of all) {
    const n = g.node(b.id);
    const [x, y] = shift(n.x ?? 0, n.y ?? 0);
    b.x = x - b.w / 2;
    b.y = y - b.h / 2;
    right = Math.max(right, b.x + b.w);
    bottom = Math.max(bottom, b.y + b.h + SIZE.gap.y);
  }
  for (const e of laid) {
    e.points = undefined;
    if (back.has(e)) continue;
    const turned = !g.hasEdge(e.from, e.to);
    const at = turned ? g.edge(e.to, e.from) : g.edge(e.from, e.to);
    if (!at?.points?.length) continue;
    const points = at.points.map((q: { x: number; y: number }) => shift(q.x, q.y));
    e.points = turned ? points.reverse() : points;
  }
  const width = right + SIZE.gap.x;
  // a column's band reaches halfway to the play's nearest element
  const play = all.filter((b) => columnOfId.get(b.id) === "play");
  const starts = nodes.filter((n) => n.column === "start");
  const ends = nodes.filter((n) => n.column === "end");
  const startEdge = starts.length ? Math.max(...starts.map((n) => n.x + n.w)) : 0;
  const endEdge = ends.length ? Math.min(...ends.map((n) => n.x)) : width;
  const playLeft = play.length ? Math.min(...play.map((b) => b.x)) : startEdge;
  const playRight = play.length ? Math.max(...play.map((b) => b.x + b.w)) : endEdge;
  const startCut = starts.length ? (startEdge + Math.max(startEdge, playLeft)) / 2 : 0;
  const endCut = ends.length ? (endEdge + Math.min(endEdge, playRight)) / 2 : width;
  return {
    nodes,
    steps,
    edges,
    base: base?.name ?? null,
    width,
    height: bottom + SIZE.base + SIZE.gap.y,
    columns: [
      ...(starts.length ? [{ column: "start" as const, x: 0, w: startCut }] : []),
      { column: "play" as const, x: startCut, w: Math.max(0, endCut - startCut) },
      ...(ends.length ? [{ column: "end" as const, x: endCut, w: width - endCut }] : []),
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
// Gets the point halfway along a way of straight segments.
function midOf(p: [number, number][]): [number, number] {
  const lengths = p.slice(1).map((q, i) => Math.hypot(q[0] - p[i]![0], q[1] - p[i]![1]));
  let rest = lengths.reduce((a, b) => a + b, 0) / 2;
  for (let i = 0; i < lengths.length; i++) {
    if (rest <= lengths[i]! && lengths[i]! > 0) {
      const t = rest / lengths[i]!;
      return [p[i]![0] + (p[i + 1]![0] - p[i]![0]) * t, p[i]![1] + (p[i + 1]![1] - p[i]![1]) * t];
    }
    rest -= lengths[i]!;
  }
  return p[0]!;
}

export function curveOf(flow: Flow, e: FlowEdge): { d: string; mid: [number, number] } | null {
  // a way the layout routed bends smoothly through its points, each corner rounded to the middles of
  // the segments beside it
  if (e.points && e.points.length >= 2) {
    const p = e.points;
    let d = `M${p[0]![0]},${p[0]![1]}`;
    for (let i = 1; i < p.length - 1; i++) {
      const [x, y] = p[i]!;
      const [nx, ny] = p[i + 1]!;
      d += ` Q${x},${y} ${(x + nx) / 2},${(y + ny) / 2}`;
    }
    d += ` L${p[p.length - 1]![0]},${p[p.length - 1]![1]}`;
    return { d, mid: midOf(p) };
  }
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

// Gets the modes and steps of a Flow whose name, title, start or owner holds a text, case ignored,
// from left to right, and the edges between two of them or whose label holds the text. Without a
// text it gets null.
export function searchFlow(flow: Flow, text: string, titleOf: (mode: string) => string = (m) => m): { hits: FlowHit[]; edges: Set<string> } | null {
  const q = text.trim().toLowerCase();
  if (!q) return null;
  const has = (...words: (string | null)[]) => words.some((w) => w?.toLowerCase().includes(q));
  const hits: FlowHit[] = [
    ...flow.nodes.filter((n) => has(n.mode, titleOf(n.mode), n.start)).map((n) => ({ id: n.id, x: n.x, y: n.y, w: n.w, h: n.h })),
    ...flow.steps.filter((s) => has(s.name, s.owner)).map((s) => ({ id: s.id, x: s.x, y: s.y, w: s.w, h: SIZE.step.h })),
  ].sort((a, b) => a.x - b.x || a.y - b.y);
  const ids = new Set(hits.map((h) => h.id));
  const edges = new Set(flow.edges.filter((e) => has(e.label) || (ids.has(e.from) && ids.has(e.to))).map((e) => `${e.from}>${e.to}`));
  return { hits, edges };
}
