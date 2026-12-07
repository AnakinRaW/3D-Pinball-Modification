// Edits of a light show's file as changes to its text: a step moved or stretched on the timeline, a
// key of a step set or taken out, a step added or taken out. Each edit touches only the characters it
// changes, so the file keeps its comments, its order and the flow style of a step such as
// "{at: 0, lamps: stars, effect: set, a: red}". firmware/src/components/show-player.h gives the format.
import { isMap, isScalar, isSeq, parseDocument, stringify, type Pair, type YAMLMap, type YAMLSeq } from "yaml";

// a change to the text: the characters from `from` to `to` give way to `insert`
export interface Change {
  from: number;
  to: number;
  insert: string;
}

// a palette as a paint of a step
export interface PaletteValue {
  palette: string;
  by?: string;
}

export type Value = string | number | boolean | string[] | PaletteValue;

// a step of the file, with its times worked out as the show player reads them
export interface StepNode {
  index: number; // the step's place in the list of steps
  map: YAMLMap;
  atMs: number;
  relative: boolean; // at is "+ms", a time after the step before
  forMs: number | null; // null where the effect lasts until the round ends
  track: number;
  effect: string;
  lamps: string[];
  strip: string | null;
}

// what the file holds: its name, its length, whether it loops, and its steps
export interface ShowShape {
  name: string;
  lengthMs: number;
  loop: boolean;
  steps: StepNode[];
}

export const applyChange = (text: string, c: Change) => text.slice(0, c.from) + c.insert + text.slice(c.to);

// Gets the one change that turns a text into another: the part between what both begin and end with.
export function changeBetween(before: string, after: string): Change {
  let start = 0;
  while (start < before.length && start < after.length && before[start] === after[start]) start++;
  let end = 0;
  while (end < before.length - start && end < after.length - start && before[before.length - 1 - end] === after[after.length - 1 - end]) end++;
  return { from: start, to: before.length - end, insert: after.slice(start, after.length - end) };
}

const keyOf = (pair: Pair) => (isScalar(pair.key) ? String(pair.key.value) : "");
const pairOf = (map: YAMLMap, key: string) => (map.items as Pair[]).find((p) => keyOf(p) === key);
const lineStart = (text: string, at: number) => text.lastIndexOf("\n", at - 1) + 1;
const lineEnd = (text: string, at: number) => {
  const end = text.indexOf("\n", at);
  return end < 0 ? text.length : end;
};
const column = (text: string, at: number) => at - lineStart(text, at);
// where a node's text ends, before the line breaks and the spaces after it
const contentEnd = (text: string, end: number) => text.slice(0, end).trimEnd().length;

function stepList(text: string): { top: YAMLMap; list: YAMLSeq | null } | null {
  const doc = parseDocument(text);
  if (doc.errors.length || !isMap(doc.contents)) return null;
  const v = pairOf(doc.contents, "steps")?.value;
  return { top: doc.contents, list: isSeq(v) ? v : null };
}

const scalarOf = (map: YAMLMap, key: string): unknown => {
  const v = pairOf(map, key)?.value;
  return isScalar(v) ? v.value : undefined;
};
const numberOf = (v: unknown): number | null => {
  if (typeof v === "number" && Number.isFinite(v)) return v;
  if (typeof v === "string" && /^\d+$/.test(v)) return Number(v);
  return null;
};

// Reads the file's steps. A file that is no YAML holds no steps. A step with a time the player
// rejects takes the time of the step before, as the player's reader goes on from there.
export function showOf(text: string): ShowShape {
  const found = stepList(text);
  if (!found) return { name: "", lengthMs: 0, loop: true, steps: [] };
  const { top, list } = found;
  const steps: StepNode[] = [];
  let last = 0;
  list?.items.forEach((item, index) => {
    if (!isMap(item)) return;
    const raw = scalarOf(item, "at");
    let atMs = last;
    let relative = false;
    if (typeof raw === "string" && raw.startsWith("+")) {
      relative = true;
      atMs = last + (numberOf(raw.slice(1)) ?? 0);
    } else {
      atMs = numberOf(raw) ?? last;
    }
    last = atMs;
    const lampsNode = pairOf(item, "lamps")?.value;
    const lamps = isSeq(lampsNode)
      ? lampsNode.items.filter(isScalar).map((n) => String(n.value))
      : isScalar(lampsNode) && lampsNode.value !== null
        ? [String(lampsNode.value)]
        : [];
    const strip = scalarOf(item, "strip");
    steps.push({
      index,
      map: item,
      atMs,
      relative,
      forMs: numberOf(scalarOf(item, "for")),
      track: numberOf(scalarOf(item, "track")) ?? 0,
      effect: String(scalarOf(item, "effect") ?? ""),
      lamps,
      strip: typeof strip === "string" ? strip : null,
    });
  });
  // Without a length, a round lasts until its last effect has ended, as the player counts it.
  const length = numberOf(scalarOf(top, "length"));
  const lengthMs = length ?? steps.reduce((most, s) => Math.max(most, s.atMs + (s.forMs ?? 0)), 0);
  return { name: String(scalarOf(top, "name") ?? ""), lengthMs, loop: scalarOf(top, "loop") !== false, steps };
}

const stepAt = (text: string, index: number) => showOf(text).steps.find((s) => s.index === index);

// Gets the value of a key of a step, undefined where the step does not set it.
export function stepValue(text: string, index: number, key: string): Value | undefined {
  const s = stepAt(text, index);
  const v = s && pairOf(s.map, key)?.value;
  if (isScalar(v)) return v.value === null ? undefined : (v.value as Value);
  if (isSeq(v)) return v.items.filter(isScalar).map((n) => String(n.value));
  if (isMap(v)) {
    const palette = scalarOf(v, "palette");
    const by = scalarOf(v, "by");
    return { palette: String(palette ?? ""), ...(by === undefined ? {} : { by: String(by) }) };
  }
  return undefined;
}

// Writes a value as YAML reads it back. A text is quoted where a plain text would read as another
// value, and wherever a comma, a brace, a bracket, a colon or a hash sign stands in it, since a
// flow mapping or a comment would end it there.
export function written(value: Value): string {
  if (Array.isArray(value)) return `[${value.map(written).join(", ")}]`;
  if (typeof value === "object") {
    return `{${Object.entries(value)
      .filter(([, v]) => v !== undefined)
      .map(([k, v]) => `${k}: ${written(v as string)}`)
      .join(", ")}}`;
  }
  if (typeof value === "string") {
    const plain = stringify(value).trimEnd();
    return plain !== value || /[,{}[\]:#]/.test(value) || value === "" ? JSON.stringify(value) : value;
  }
  return String(value);
}

// Sets a key of a step, or takes it out where value is undefined. Returns null where the edit
// cannot be made in place: no such step, or the key a block step opens with.
export function setStepKey(text: string, index: number, key: string, value: Value | undefined): Change | null {
  const s = stepAt(text, index);
  if (!s) return null;
  const map = s.map;
  const pair = pairOf(map, key);
  const flow = !!map.flow;
  if (pair) {
    const v = pair.value as { range?: [number, number, number]; flow?: boolean } | null;
    if (!isScalar(pair.key) || !pair.key.range) return null;
    if (value !== undefined) {
      if (v?.range && (isScalar(v) || v.flow)) return { from: v.range[0], to: v.range[1], insert: written(value) };
      // a block list or mapping, or a key without a value, gives way from the colon on
      const colon = text.indexOf(":", pair.key.range[1]);
      const to = v?.range ? contentEnd(text, v.range[1]) : colon + 1;
      return { from: colon + 1, to, insert: ` ${written(value)}` };
    }
    const items = map.items as Pair[];
    const at = items.indexOf(pair);
    const end = v?.range ? contentEnd(text, v.range[1]) : text.indexOf(":", pair.key.range[1]) + 1;
    if (flow) {
      // the pair goes with the comma before it, or with the one after it where it stands first
      if (at > 0) {
        const before = items[at - 1].value as { range?: [number, number, number] } | null;
        const from = before?.range ? before.range[1] : text.lastIndexOf(",", pair.key.range[0]);
        return { from, to: end, insert: "" };
      }
      const after = items[at + 1]?.key as { range?: [number, number, number] } | undefined;
      return after?.range ? { from: pair.key.range[0], to: after.range[0], insert: "" } : null;
    }
    if (at === 0) return null;
    return { from: lineStart(text, pair.key.range[0]), to: Math.min(lineEnd(text, end) + 1, text.length), insert: "" };
  }
  if (value === undefined) return null;
  if (flow) {
    const close = text.lastIndexOf("}", map.range![1]);
    const end = contentEnd(text, close);
    return { from: end, to: end, insert: `${map.items.length ? ", " : ""}${key}: ${written(value)}` };
  }
  const indent = " ".repeat(column(text, map.range![0]));
  const end = lineEnd(text, contentEnd(text, map.range![1]));
  return { from: end, to: end, insert: `\n${indent}${key}: ${written(value)}` };
}

// Gives a key of a step another name and keeps its place, null where the step lacks the key or
// holds the new one already.
export function renameStepKey(text: string, index: number, key: string, to: string): Change | null {
  const s = stepAt(text, index);
  const pair = s && pairOf(s.map, key);
  if (!s || !pair || pairOf(s.map, to) || !isScalar(pair.key) || !pair.key.range) return null;
  return { from: pair.key.range[0], to: pair.key.range[1], insert: to };
}

// Applies the changes one after the other, each found on the text the one before left, and gets the
// one change that does all of them. Gets null where no change was made.
export function chain(text: string, edits: ((t: string) => Change | null)[]): Change | null {
  let out = text;
  for (const edit of edits) {
    const c = edit(out);
    if (c) out = applyChange(out, c);
  }
  return out === text ? null : changeBetween(text, out);
}

// Keeps the step after `pos` at its time where its at counts from the step at `pos`, which now
// starts at `fromMs`: its "+ms" is written anew, or its time where it would lie before `fromMs`.
function holdNext(steps: StepNode[], pos: number, fromMs: number) {
  const next = steps[pos + 1];
  return (t: string) => {
    if (!next?.relative) return null;
    const offset = next.atMs - fromMs;
    return setStepKey(t, next.index, "at", offset >= 0 ? `+${offset}` : next.atMs);
  };
}

// Moves a step to start at atMs. A step whose at counts from the step before keeps doing so where
// it still lies after that step. The step after it keeps its time.
export function moveStep(text: string, index: number, atMs: number): Change | null {
  const steps = showOf(text).steps;
  const pos = steps.findIndex((s) => s.index === index);
  if (pos < 0) return null;
  const s = steps[pos];
  const at = Math.max(0, Math.round(atMs));
  const prevMs = pos > 0 ? steps[pos - 1].atMs : 0;
  return chain(text, [holdNext(steps, pos, at), (t) => setStepKey(t, index, "at", s.relative && at >= prevMs ? `+${at - prevMs}` : at)]);
}

// Gives a step a length of forMs, at least 1 ms, or takes its length out where forMs is null.
export const resizeStep = (text: string, index: number, forMs: number | null): Change | null =>
  setStepKey(text, index, "for", forMs === null ? undefined : Math.max(1, Math.round(forMs)));

// Sets several keys of a step, those with the value undefined taken out, as one change.
export const setStepKeys = (text: string, index: number, keys: [string, Value | undefined][]): Change | null =>
  chain(
    text,
    keys.map(([k, v]) => (t: string) => setStepKey(t, index, k, v)),
  );

// Adds a step with the keys given at the end of the list, in the style the last step has: a flow
// mapping on one line, or a key on each line. Returns the change and the new step's place.
export function addStep(text: string, keys: [string, Value][]): { change: Change; index: number } | null {
  const found = stepList(text);
  if (!found) return null;
  const { list } = found;
  const flowLine = `{${keys.map(([k, v]) => `${k}: ${written(v)}`).join(", ")}}`;
  if (!list || !list.items.length) {
    if (list?.flow) return null;
    const pair = pairOf(found.top, "steps");
    if (pair && isScalar(pair.key) && pair.key.range) {
      // a key steps without a list takes the list after its colon
      const colon = text.indexOf(":", pair.key.range[1]);
      const end = lineEnd(text, colon);
      return { change: { from: colon + 1, to: end, insert: `\n  - ${flowLine}` }, index: 0 };
    }
    const end = contentEnd(text, text.length);
    return { change: { from: end, to: end, insert: `${end ? "\n" : ""}steps:\n  - ${flowLine}` }, index: 0 };
  }
  if (list.flow) return null;
  const last = list.items[list.items.length - 1] as { range?: [number, number, number]; flow?: boolean };
  if (!last.range) return null;
  const dash = text.lastIndexOf("-", last.range[0]);
  const indent = " ".repeat(column(text, dash));
  const end = lineEnd(text, contentEnd(text, last.range[1]));
  const block = isMap(last) && !last.flow;
  const body = block ? keys.map(([k, v], i) => `${i ? `${indent}  ` : ""}${k}: ${written(v)}`).join("\n") : flowLine;
  return { change: { from: end, to: end, insert: `\n${indent}- ${body}` }, index: list.items.length };
}

// Takes a step out. The step after it keeps its time where its at counts from the step taken out.
export function removeStep(text: string, index: number): Change | null {
  const found = stepList(text);
  const steps = showOf(text).steps;
  const pos = steps.findIndex((s) => s.index === index);
  if (!found?.list || found.list.flow || pos < 0) return null;
  const prevMs = pos > 0 ? steps[pos - 1].atMs : 0;
  const cut = (t: string): Change | null => {
    const item = stepAt(t, index)?.map;
    if (!item?.range) return null;
    const dash = t.lastIndexOf("-", item.range[0]);
    const end = Math.min(lineEnd(t, contentEnd(t, item.range[1])) + 1, t.length);
    return { from: lineStart(t, dash), to: end, insert: "" };
  };
  return chain(text, [holdNext(steps, pos, prevMs), cut]);
}

// Gets the place in the text where a step begins, for the text editor's cursor.
export const stepOffset = (text: string, index: number): number | null => stepAt(text, index)?.map.range?.[0] ?? null;
