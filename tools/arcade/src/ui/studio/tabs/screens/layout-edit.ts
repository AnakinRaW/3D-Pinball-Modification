// Edits of a layout file as changes to its text: a key of a widget set or taken out, a widget added
// or taken out. Each edit touches only the lines it changes, so the file keeps its comments, its
// order and the flow style of a short widget such as "bulb: {name: bulb_0}".
import { isMap, isScalar, isSeq, parseDocument, stringify, type Pair, type YAMLMap, type YAMLSeq } from "yaml";

// a change to the text: the characters from `from` to `to` give way to `insert`
export interface Change {
  from: number;
  to: number;
  insert: string;
}

// a widget of the file, in the order the slide reader numbers the widgets: each widget, then the
// widgets inside it. A widget is a mapping of one key, its kind, which holds the widget's keys.
export interface WidgetNode {
  index: number;
  depth: number;
  type: string;
  name: string;
  parent: number | null;
  item: YAMLMap; // the mapping of one key, the entry of the list
  map: YAMLMap | null; // the widget's keys, null where its kind holds nothing
  list: YAMLSeq | null; // the list it stands in, null for a template's widget
}

// a value of a key: a text, a number, a flag, or the numbers of a margin or a padding
export type Value = string | number | boolean | number[];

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

// Gets the widgets of a file, those under page or the one under template, none where the file is
// no YAML.
export function widgetsOf(text: string): WidgetNode[] {
  const doc = parseDocument(text);
  if (doc.errors.length || !isMap(doc.contents)) return [];
  const out: WidgetNode[] = [];
  const visit = (item: unknown, list: YAMLSeq | null, depth: number, parent: number | null) => {
    if (!isMap(item) || item.items.length !== 1) return;
    const pair = item.items[0] as Pair;
    const map = isMap(pair.value) ? pair.value : null;
    const name = map && pairOf(map, "name")?.value;
    const node: WidgetNode = { index: out.length, depth, type: keyOf(pair), name: isScalar(name) ? String(name.value) : "", parent, item, map, list };
    out.push(node);
    const inner = map && pairOf(map, "children")?.value;
    if (isSeq(inner)) for (const c of inner.items) visit(c, inner, depth + 1, node.index);
  };
  const page = pairOf(doc.contents, "page")?.value;
  if (isSeq(page)) for (const c of page.items) visit(c, page, 0, null);
  const template = pairOf(doc.contents, "template")?.value;
  if (template) visit(template, null, 0, null);
  return out;
}

// Gets the value of a key of a widget, undefined where the widget does not set it.
export function valueOf(text: string, index: number, key: string): Value | undefined {
  const w = widgetsOf(text)[index];
  const v = w?.map ? pairOf(w.map, key)?.value : undefined;
  if (isSeq(v)) return v.items.map((i) => (isScalar(i) ? Number(i.value) : NaN));
  return isScalar(v) ? (v.value as Value) : undefined;
}

// Writes a value as YAML writes it, quoted where a plain text would read as another value. Inside
// a flow mapping a comma or a brace ends a plain text, so such a text is quoted there.
function written(value: Value, flow: boolean): string {
  if (Array.isArray(value)) return `[${value.join(", ")}]`;
  if (typeof value === "string" && flow && /[,{}[\]]/.test(value)) return JSON.stringify(value);
  return stringify(value).trimEnd();
}

// Sets a key of a widget, or takes it out where value is undefined. Returns null where the edit
// cannot be made in place: no such widget, or a key that holds widgets or an animation.
export function setKey(text: string, index: number, key: string, value: Value | undefined): Change | null {
  const w = widgetsOf(text)[index];
  if (!w) return null;
  const map = w.map;
  if (!map) {
    // a kind that holds nothing takes its first key as a flow mapping
    if (value === undefined) return null;
    const kind = w.item.items[0] as Pair;
    if (!isScalar(kind.key) || !kind.key.range) return null;
    const colon = text.indexOf(":", kind.key.range[1]);
    const v = kind.value as { range?: [number, number, number] } | null;
    const end = v?.range ? v.range[1] : colon + 1;
    return { from: colon + 1, to: end, insert: ` {${key}: ${written(value, true)}}` };
  }
  const pair = pairOf(map, key);
  const flow = !!map.flow;
  if (pair) {
    const v = pair.value;
    // a key holds a text, a number or a flag, or a list written on its line such as a margin's
    const inline = isScalar(v) || (isSeq(v) && v.flow);
    if (!inline || !v.range || !isScalar(pair.key) || !pair.key.range) return null;
    if (value !== undefined) return { from: v.range[0], to: v.range[1], insert: written(value, flow) };
    const items = map.items as Pair[];
    const at = items.indexOf(pair);
    if (flow) {
      // the pair goes with the comma before it, or with the one after it where it stands first
      if (at > 0) {
        const before = items[at - 1].value as { range?: [number, number, number] };
        return { from: before.range![1], to: v.range[1], insert: "" };
      }
      const after = items[at + 1]?.key as { range?: [number, number, number] } | undefined;
      return { from: pair.key.range[0], to: after?.range ? after.range[0] : v.range[1], insert: "" };
    }
    const from = lineStart(text, pair.key.range[0]);
    const to = Math.min(lineEnd(text, v.range[1]) + 1, text.length);
    return { from, to, insert: "" };
  }
  if (value === undefined) return null;
  if (flow) {
    const close = text.lastIndexOf("}", map.range![1]);
    const end = contentEnd(text, close);
    return { from: end, to: end, insert: `${map.items.length ? ", " : ""}${key}: ${written(value, true)}` };
  }
  const items = map.items as Pair[];
  const indent = " ".repeat(column(text, map.range![0]));
  const line = `${key}: ${written(value, false)}`;
  // a scalar key goes before the widgets and the animation, which close a widget
  const nested = items.find((p) => !isScalar(p.value) && !(isSeq(p.value) && p.value.flow));
  if (nested && isScalar(nested.key) && nested.key.range) {
    const at = lineStart(text, nested.key.range[0]);
    return { from: at, to: at, insert: `${indent}${line}\n` };
  }
  const end = lineEnd(text, contentEnd(text, map.range![1]));
  return { from: end, to: end, insert: `\n${indent}${line}` };
}

// Adds a widget of a kind. With `inside` it goes at the end of the widgets of the widget at
// `index`, otherwise after that widget in its list, and at the end of the page's widgets where
// index is null. Returns the change and the new widget's place, null where the list cannot take it
// in place, such as a flow list or a template's one widget.
export function addWidget(text: string, kind: string, index: number | null, inside: boolean): { change: Change; index: number } | null {
  const widgets = widgetsOf(text);
  const line = `- ${kind}: {}`;
  let change: Change | null = null;
  const after = (list: YAMLSeq | null, item: YAMLMap | undefined): Change | null => {
    if (!list || list.flow || !item?.range) return null;
    const dash = text.lastIndexOf("-", item.range[0]);
    const indent = " ".repeat(column(text, dash));
    const end = lineEnd(text, contentEnd(text, item.range[1]));
    return { from: end, to: end, insert: `\n${indent}${line}` };
  };
  if (index === null) {
    const last = widgets.filter((w) => w.depth === 0).pop();
    if (last) change = after(last.list, last.item);
    else if (!/^(page|template):/m.test(text)) {
      const end = contentEnd(text, text.length);
      change = { from: end, to: end, insert: `${end ? "\n" : ""}page:\n  ${line}` };
    }
  } else {
    const w = widgets[index];
    if (!w) return null;
    if (inside) {
      const inner = w.map ? pairOf(w.map, "children")?.value : undefined;
      const key = (w.item.items[0] as Pair).key as { range?: [number, number, number] };
      // the widget's keys stand two columns right of its kind
      const indent = " ".repeat(column(text, key.range![0]) + 2);
      const children = `\n${indent}children:\n${indent}  ${line}`;
      if (isSeq(inner) && inner.items.length) {
        const last = widgets.filter((x) => x.parent === index).pop();
        change = last ? after(inner, last.item) : null;
      } else if (!inner && w.map && !w.map.flow) {
        const end = lineEnd(text, contentEnd(text, w.map.range![1]));
        change = { from: end, to: end, insert: `\n${" ".repeat(column(text, w.map.range![0]))}children:\n${" ".repeat(column(text, w.map.range![0]))}  ${line}` };
      } else if (!inner && (!w.map || !w.map.items.length)) {
        // a kind that holds nothing, or an empty flow mapping, opens a block of its keys
        const colon = text.indexOf(":", key.range![1]);
        const end = w.map?.range ? w.map.range[1] : lineEnd(text, colon);
        change = { from: colon + 1, to: contentEnd(text, end), insert: children };
      }
    } else {
      change = after(w.list, w.item);
    }
  }
  if (!change) return null;
  const next = applyChange(text, change);
  const at = change.from + change.insert.lastIndexOf(`- ${kind}:`) + 2;
  const found = widgetsOf(next).find((x) => x.item.range![0] === at);
  return found ? { change, index: found.index } : null;
}

// Takes a widget out with the widgets inside it. A list it leaves empty goes with its key.
export function removeWidget(text: string, index: number): Change | null {
  const w = widgetsOf(text)[index];
  if (!w?.item.range || !w.list || w.list.flow) return null;
  const dash = text.lastIndexOf("-", w.item.range[0]);
  const end = Math.min(lineEnd(text, contentEnd(text, w.item.range[1])) + 1, text.length);
  if (w.list.items.length > 1) return { from: lineStart(text, dash), to: end, insert: "" };
  // the list's key goes as well, from its line to the end of its last widget
  const doc = parseDocument(text);
  const owner = w.parent === null ? (doc.contents as YAMLMap) : widgetsOf(text)[w.parent].map;
  const pair = owner && pairOf(owner, w.parent === null ? "page" : "children");
  if (!pair || !isScalar(pair.key) || !pair.key.range) return null;
  return { from: lineStart(text, pair.key.range[0]), to: end, insert: "" };
}
