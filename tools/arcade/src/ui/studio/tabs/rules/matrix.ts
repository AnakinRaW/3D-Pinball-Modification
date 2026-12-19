// What each event does in each mode of a game: a cell for every mode and event the mode takes, with
// the mode's handlers of the event, their conditions and actions, and a start or stop of the mode
// that start_on or stop_on names. Where several modes take an event, the mode of the higher priority
// runs its handlers first. A cell whose handler a higher mode takes away while both run is covered,
// as the rule analysis finds it.
import type { GameRules, RuleMode, RulePlace } from "../../../../sim/game-check";
import type { Finding } from "./check";

export interface MatrixEntry {
  kind: "handler" | "start" | "stop";
  condition: string | null; // the condition in braces after the event
  actions: string[]; // a handler's actions
  take: boolean; // whether the handler keeps the event from the modes below
  afterMs: number; // a handler's delay
  at: RulePlace | null; // where the entry stands
}

export interface MatrixCell {
  mode: string;
  event: string;
  entries: MatrixEntry[];
  coveredBy: string[]; // the modes that take the event from this cell's handlers while both run
  findings: Finding[]; // the findings at the cell's entries
}

export interface Matrix {
  modes: RuleMode[];
  events: string[];
  cells: Map<string, MatrixCell>;
}

// The name a mode's events of itself take in a column, so that every mode's start shares one
// column, such as mode.@.started for mode.comet.started in the mode comet.
export const SELF = "@";

export const cellKey = (mode: string, event: string) => `${mode}\u0000${event}`;

// Gets an event and its condition from one event of a handler's key or of start_on, such as
// "shot.scoop.collected{balls.in_play == 1}". A mode's events of itself go under SELF.
export function eventOf(text: string, mode: string): { event: string; condition: string | null } {
  const t = text.trim();
  const brace = t.indexOf("{");
  const event = (brace < 0 ? t : t.slice(0, brace)).trim();
  const condition = brace < 0 ? null : t.slice(brace + 1).replace(/\}\s*$/, "").trim() || null;
  const own = `mode.${mode}.`;
  return { event: event.startsWith(own) ? `mode.${SELF}.${event.slice(own.length)}` : event, condition };
}

// Gets the events of a handler's key, which joins several with | and may wrap them in parentheses.
// A | inside a condition's braces belongs to the condition.
export function keyEvents(key: string): string[] {
  const out: string[] = [];
  let depth = 0;
  let part = "";
  for (const c of key) {
    if (c === "{") depth++;
    if (c === "}") depth--;
    if (c === "|" && depth === 0) {
      out.push(part);
      part = "";
    } else part += c;
  }
  out.push(part);
  return out.map((p) => p.trim().replace(/^\(|\)$/g, "").trim()).filter(Boolean);
}

const samePlace = (a: RulePlace | null | undefined, b: { file: string; line: number } | null | undefined) =>
  !!a && !!b && a.file === b.file && a.line === b.line;

// Gets the line of a mode's file that holds a key, such as start_on, from the game's files.
export function lineOfKey(files: Record<string, string> | null, at: RulePlace, key: string): RulePlace {
  const text = files?.[at.file];
  if (!text) return at;
  const line = text.split("\n").findIndex((l) => l.startsWith(`${key}:`));
  return line < 0 ? at : { file: at.file, line: line + 1, column: 1 };
}

// Builds the matrix of a game's rules. findings places the rule analysis's warnings and mistakes on
// the cells their lines fall on, and a take warning's second place marks the handler it covers.
// files, where given, places start_on and stop_on on their lines.
export function matrixOf(rules: GameRules, findings: Finding[] = [], files: Record<string, string> | null = null): Matrix {
  const modes = [...rules.modes].sort((a, b) => b.priority - a.priority || a.name.localeCompare(b.name));
  const cells = new Map<string, MatrixCell>();
  const cellOf = (mode: string, event: string) => {
    const key = cellKey(mode, event);
    let c = cells.get(key);
    if (!c) {
      c = { mode, event, entries: [], coveredBy: [], findings: [] };
      cells.set(key, c);
    }
    return c;
  };
  for (const m of modes) {
    for (const h of m.handlers) {
      for (const text of keyEvents(h.event)) {
        const { event, condition } = eventOf(text, m.name);
        cellOf(m.name, event).entries.push({ kind: "handler", condition, actions: h.actions, take: h.take, afterMs: h.afterMs, at: h.at ?? null });
      }
    }
    for (const [kind, list, key] of [["start", m.startOn, "start_on"], ["stop", m.stopOn, "stop_on"]] as const) {
      const at = list.length ? lineOfKey(files, m.at, key) : null;
      for (const text of list) {
        const { event, condition } = eventOf(text, m.name);
        cellOf(m.name, event).entries.push({ kind, condition, actions: [], take: false, afterMs: 0, at });
      }
    }
  }
  // the mode whose handler stands at a place, for a take warning's place
  const handlerAt = (p: { file: string; line: number }) => modes.find((m) => m.handlers.some((h) => samePlace(h.at, p)));
  for (const f of findings) {
    for (const c of cells.values()) {
      if (c.entries.some((e) => e.kind === "handler" && samePlace(e.at, f))) c.findings.push(f);
      if (f.also && c.entries.some((e) => e.kind === "handler" && samePlace(e.at, f.also))) {
        const taker = handlerAt(f)?.name;
        if (taker && taker !== c.mode && !c.coveredBy.includes(taker)) c.coveredBy.push(taker);
      }
    }
  }
  // the columns: the events most modes take first, then by name
  const takers = new Map<string, number>();
  for (const c of cells.values()) takers.set(c.event, (takers.get(c.event) ?? 0) + 1);
  const events = [...takers.keys()].sort((a, b) => takers.get(b)! - takers.get(a)! || a.localeCompare(b));
  return { modes, events, cells };
}

// Gets whether several modes take an event, so that their priorities order what it does. A mode's
// events of itself are a different event in each mode.
export const shared = (m: Matrix, event: string) =>
  !event.startsWith(`mode.${SELF}.`) && m.modes.filter((x) => m.cells.has(cellKey(x.name, event))).length > 1;

// Gets the events whose ID or title a text names a part of, case ignored, out of every event. Without
// a text it gets every event, or with sharedOnly those several modes take.
export const eventsMatching = (m: Matrix, text: string, sharedOnly = false, titleOf: (event: string) => string = (e) => e) => {
  const t = text.trim().toLowerCase();
  if (t) return m.events.filter((e) => e.toLowerCase().includes(t) || titleOf(e).toLowerCase().includes(t));
  return sharedOnly ? m.events.filter((e) => shared(m, e)) : m.events;
};

// Gets the cells of an event, the mode of the highest priority first.
export const stackOf = (m: Matrix, event: string): MatrixCell[] =>
  m.modes.map((x) => m.cells.get(cellKey(x.name, event))).filter((c): c is MatrixCell => c !== undefined);

// Gets the findings and the covered cells of an event's stack, for its line in the list.
export function eventSummary(m: Matrix, event: string): { modes: number; findings: Finding[]; covered: number } {
  const stack = stackOf(m, event);
  return { modes: stack.length, findings: stack.flatMap((c) => c.findings), covered: stack.filter((c) => c.coveredBy.length).length };
}
