// Reads and changes a game's YAML files by the path of an entry, such as ["on", "ramp_passed"], for
// the form, the tree and the Flow. A change touches the characters of the entry where it can, so the
// rest of the file keeps its layout and its comments. Where it adds an entry, the yaml library
// writes the file again with its comments.
import { isMap, isPair, isScalar, isSeq, LineCounter, parseDocument, type Document, type Node, type Pair } from "yaml";

export type EntryPath = (string | number)[];

// where an entry stands, its line and column counted from 1
export interface Place {
  line: number;
  column: number;
  offset: number;
}

const TO_STRING = { lineWidth: 0, flowCollectionPadding: false } as const;

// Reads a file, or gets null where its YAML does not read, which the loader reports at its place.
function read(text: string): { doc: Document; lines: LineCounter } | null {
  const lines = new LineCounter();
  const doc = parseDocument(text, { lineCounter: lines });
  return doc.errors.length ? null : { doc, lines };
}

// Gets the pair of an entry, where the path leads to a key of a map.
function pairAt(doc: Document, path: EntryPath): { pair: Pair | null; item: Node | null } {
  let node: unknown = doc.contents;
  let pair: Pair | null = null;
  for (const key of path) {
    if (isMap(node)) {
      const found = node.items.find((p) => isScalar(p.key) && String(p.key.value) === String(key)) ?? null;
      if (!found) return { pair: null, item: null };
      pair = found;
      node = found.value;
    } else if (isSeq(node) && typeof key === "number") {
      pair = null;
      node = node.items[key];
      if (node === undefined) return { pair: null, item: null };
    } else {
      return { pair: null, item: null };
    }
  }
  return { pair, item: (node as Node) ?? null };
}

// Gets where an entry's key stands, or its item in a list, null where the file lacks it.
export function placeOf(text: string, path: EntryPath): Place | null {
  const r = read(text);
  if (!r) return null;
  const { pair, item } = pairAt(r.doc, path);
  const range = (pair && isScalar(pair.key) ? pair.key.range : null) ?? item?.range ?? null;
  if (!range) return null;
  const { line, col } = r.lines.linePos(range[0]);
  return { line, column: col, offset: range[0] };
}

// Gets the value of an entry as plain data, undefined where the file lacks it.
export function valueOf(text: string, path: EntryPath): unknown {
  const r = read(text);
  if (!r) return undefined;
  const { item } = pairAt(r.doc, path);
  if (item === null) return undefined;
  return isScalar(item) ? item.value : (item as { toJSON(): unknown }).toJSON();
}

// Gets the path of the innermost entry whose key or value holds the character at an offset.
export function pathAt(text: string, offset: number): EntryPath {
  const r = read(text);
  if (!r) return [];
  const out: EntryPath = [];
  let node: unknown = r.doc.contents;
  for (;;) {
    if (isMap(node)) {
      const pair = node.items.find((p) => {
        const start = (p.key as Node | null)?.range?.[0] ?? Infinity;
        const end = (p.value as Node | null)?.range?.[2] ?? (p.key as Node | null)?.range?.[2] ?? -1;
        return start <= offset && offset <= end;
      });
      if (!pair || !isScalar(pair.key)) return out;
      out.push(String(pair.key.value));
      node = pair.value;
    } else if (isSeq(node)) {
      const i = node.items.findIndex((n) => {
        const range = (n as Node | null)?.range;
        return !!range && range[0] <= offset && offset <= range[2];
      });
      if (i < 0) return out;
      out.push(i);
      node = node.items[i];
    } else {
      return out;
    }
  }
}

// Gets a scalar as YAML writes it: a number or a plain word as it is, anything else quoted.
function asYaml(value: unknown): string {
  if (typeof value === "number" || typeof value === "boolean") return String(value);
  const text = String(value);
  return /^[A-Za-z_][\w .+=\-*/<>()]*$/.test(text) && !/[:#]/.test(text) && !/^(?:true|false|null|yes|no|on|off)$/i.test(text) && text.trim() === text
    ? text
    : JSON.stringify(text);
}

// Sets an entry to a value: a scalar in place of the old one's characters, anything else through the
// yaml library. A path the file lacks is added with the maps it needs. undefined removes the entry.
export function setIn(text: string, path: EntryPath, value: unknown): string {
  const r = read(text);
  if (!r) return text;
  const { item } = pairAt(r.doc, path);
  if (value !== undefined && item && isScalar(item) && item.range && (typeof value !== "object" || value === null)) {
    const [from, to] = item.range;
    return text.slice(0, from) + asYaml(value) + text.slice(to);
  }
  if (value === undefined) {
    if (!item && !pairAt(r.doc, path.slice(0, -1)).item) return text;
    r.doc.deleteIn(path);
  } else {
    const node = r.doc.createNode(value);
    if (isMap(node) || isSeq(node)) node.flow = true;
    r.doc.setIn(path, node);
  }
  return r.doc.toString(TO_STRING);
}

// a mode's handler as the form shows it: its event, its actions and where its key stands
export interface HandlerEntry {
  event: string;
  actions: string[];
  line: number;
  after: string | null; // the time of its actions under after, such as "1500ms"
}

// Gets the handlers under on: in a mode's file, in the file's order.
export function handlersOf(text: string): HandlerEntry[] {
  const r = read(text);
  if (!r) return [];
  const on = pairAt(r.doc, ["on"]).item;
  if (!isMap(on)) return [];
  const actionsOf = (v: unknown): { actions: string[]; after: string | null } => {
    if (isScalar(v)) return { actions: v.value === null ? [] : [String(v.value)], after: null };
    if (isSeq(v)) return { actions: v.items.map((i) => (isScalar(i) ? String(i.value) : String(i))), after: null };
    if (isMap(v)) {
      const later = v.items.find((p) => isScalar(p.key) && /^after\s/.test(String(p.key.value)));
      const doIt = v.items.find((p) => isScalar(p.key) && String(p.key.value) === "do");
      if (later) return { ...actionsOf(later.value), after: String((later.key as { value: unknown }).value).replace(/^after\s+/, "") };
      if (doIt) return actionsOf(doIt.value);
    }
    return { actions: [], after: null };
  };
  return on.items.filter(isPair).map((p) => {
    const key = isScalar(p.key) ? String(p.key.value) : "";
    const at = (p.key as Node | null)?.range?.[0] ?? 0;
    return { event: key, ...actionsOf(p.value), line: r.lines.linePos(at).line };
  });
}

// Adds an action to a handler of a mode's file, or the handler where the mode has none for the event.
// A handler with one action turns into a list.
export function addAction(text: string, event: string, action: string): string {
  const handler = handlersOf(text).find((h) => h.event === event);
  return setIn(text, ["on", event], handler ? [...handler.actions, action] : action);
}

// Replaces or removes an action of a handler, by its place in the handler.
export function setAction(text: string, event: string, index: number, action: string | undefined): string {
  const handler = handlersOf(text).find((h) => h.event === event);
  if (!handler) return text;
  const actions = handler.actions.slice();
  if (action === undefined) actions.splice(index, 1);
  else actions[index] = action;
  return setIn(text, ["on", event], actions.length === 0 ? undefined : actions.length === 1 ? actions[0] : actions);
}

// Gets the keys of a map entry in the file's order, such as the names under shots.
export function keysOf(text: string, path: EntryPath): string[] {
  const r = read(text);
  if (!r) return [];
  const node = path.length ? pairAt(r.doc, path).item : r.doc.contents;
  return isMap(node) ? node.items.map((p) => (isScalar(p.key) ? String(p.key.value) : "")).filter(Boolean) : [];
}
