// The JSON Schema of a layout file, as the firmware's slide reader gives it from its tables: the
// kinds of widgets, the keys each kind takes with their values, and the completion of the layout
// editor, which offers the keys of the widget the cursor stands in and the values of the key
// before it, and what the schema says of a key or a kind under the mouse.
import type { Completion, CompletionContext, CompletionResult, CompletionSource } from "@codemirror/autocomplete";

// a node of the schema as the editor reads it
export interface SchemaNode {
  type?: string | string[];
  enum?: unknown[];
  const?: unknown;
  minimum?: number;
  maximum?: number;
  anyOf?: SchemaNode[];
  allOf?: SchemaNode[];
  if?: SchemaNode;
  then?: SchemaNode;
  not?: SchemaNode;
  required?: string[];
  $ref?: string;
  description?: string;
  properties?: Record<string, SchemaNode>;
}

export interface LayoutSchema {
  properties: Record<string, SchemaNode>;
  $defs: Record<string, SchemaNode>;
}

// a key a kind takes, with its value's schema resolved
export interface KindKey {
  key: string;
  node: SchemaNode;
}

// Gets the schema a reference names, with the description of the place that refers to it.
export function resolve(schema: LayoutSchema, node: SchemaNode): SchemaNode {
  if (!node.$ref) return node;
  const def = schema.$defs[node.$ref.replace("#/$defs/", "")] ?? {};
  return { ...def, description: node.description ?? def.description };
}

// Gets the kinds of widgets a layout takes, in the reader's order. A widget is a mapping of one key,
// its kind.
export const kindsOf = (schema: LayoutSchema): string[] => Object.keys(schema.$defs.widget?.properties ?? {});

// Gets the keys a kind takes, an animation's keys for "animation".
export function keysOf(schema: LayoutSchema, kind: string): KindKey[] {
  const def = kind === "animation" ? schema.$defs.animation : schema.$defs[`kind_${kind}`];
  return Object.entries(def?.properties ?? {}).map(([key, node]) => ({ key, node: resolve(schema, node) }));
}

// Gets whether a kind holds widgets.
export const holdsWidgets = (schema: LayoutSchema, kind: string) => keysOf(schema, kind).some((k) => k.key === "children");

// Gets whether a key's value is a list or a mapping, which the parameters leave to the text.
export const isNested = (node: SchemaNode) => node.type === "array" || node.type === "object" || !!node.properties;

// Gets whether a key takes a margin's or a padding's numbers: one, or a list of two or four.
export const isSpacing = (node: SchemaNode) => !!node.anyOf?.some((n) => n.type === "array");

// Gets the sizes a font comes in, the standard font's where the widget names no font.
export function sizesFor(schema: LayoutSchema, font: string | undefined): number[] {
  for (const check of schema.$defs.font_sizes?.allOf ?? []) {
    const named = check.if?.properties?.font?.const;
    const sizes = check.then?.properties?.size?.enum;
    if (!sizes) continue;
    if (font === undefined ? !!check.if?.not : named === font) return sizes.map(Number);
  }
  return [];
}

// Gets the keys whose values are choices, with the choices each takes in any kind of widget.
export function choicesByKey(schema: LayoutSchema): Map<string, Set<string>> {
  const out = new Map<string, Set<string>>();
  for (const kind of [...kindsOf(schema), "animation"]) {
    for (const { key, node } of keysOf(schema, kind)) {
      if (!node.enum) continue;
      const set = out.get(key) ?? new Set<string>();
      for (const v of node.enum) set.add(String(v));
      out.set(key, set);
    }
  }
  return out;
}

// Gets the keys that take a color of the palette.
export function colorKeys(schema: LayoutSchema): Set<string> {
  const out = new Set<string>();
  for (const kind of kindsOf(schema)) {
    const def = schema.$defs[`kind_${kind}`];
    for (const [key, node] of Object.entries(def?.properties ?? {})) {
      if (node.$ref === "#/$defs/color") out.add(key);
    }
  }
  return out;
}

// Writes what a key takes in a few words: its choices, its range or its kind of value.
export function detailOf(node: SchemaNode): string {
  if (node.enum) return node.enum.map(String).join(" / ");
  if (node.type === "boolean") return "true / false";
  if (node.type === "integer") return `${String(node.minimum)} to ${String(node.maximum)}`;
  if (isSpacing(node)) return "pixels, [left and right, top and bottom] or [left, top, right, bottom]";
  if (node.anyOf) return "pixels, a share or content";
  if (node.type === "array") return "list";
  if (isNested(node)) return "mapping";
  return "text";
}

// The values a key's completion offers.
function valuesOf(node: SchemaNode): string[] {
  if (node.enum) return node.enum.map(String);
  if (node.type === "boolean") return ["true", "false"];
  if (isSpacing(node)) return [];
  if (node.anyOf) return ["content", "100%"];
  return [];
}

// Finds the font the widget around line i names, in its flow mapping on the line or in its block.
function fontAt(lines: string[], i: number, before: string): string | undefined {
  const line = lines[i] ?? "";
  if (/\{/.test(before)) return /[{,]\s*font:\s*([\w-]+)/.exec(line)?.[1];
  const indent = before.length - before.trimStart().length;
  // the widget's keys stand below the line that names its kind, at the indent of the cursor
  let start = i;
  while (start > 0) {
    const text = strip(lines[start - 1] ?? "");
    start--;
    if (text.trim() && text.length - text.trimStart().length < indent) break;
  }
  for (let j = start + 1; j < lines.length; j++) {
    const text = strip(lines[j] ?? "");
    if (text.trim() && text.length - text.trimStart().length < indent) break;
    const found = new RegExp(`^\\s{${indent}}font:\\s*([\\w-]+)`).exec(text);
    if (found) return found[1];
  }
  return undefined;
}

// root: the file's top. list: the widgets under page or children. item: the place of a kind, an
// entry of a list or the widget under template. widget: a widget's keys.
type FrameKind = "root" | "list" | "item" | "widget" | "animation" | "transitions";

interface Frame {
  indent: number;
  kind: FrameKind;
  widget: string; // the widget's kind
  keys: Set<string>;
}

const strip = (line: string) => line.replace(/\s+#.*$/, "").replace(/^\s*#.*$/, "");

// The frames the lines above the cursor's line have opened, from the top down.
function framesAbove(lines: string[], cursorLine: number): Frame[] {
  const frames: Frame[] = [{ indent: -1, kind: "root", widget: "", keys: new Set() }];
  const top = () => frames[frames.length - 1];
  // a transition's name opens an animation inside the transitions, whatever the name is
  const open = (key: string, rest: string, indent: number) => {
    if (rest.trim()) return;
    const frame = top();
    if (frame.kind === "root") {
      if (key === "page") frames.push({ indent, kind: "list", widget: "", keys: new Set() });
      if (key === "template") frames.push({ indent, kind: "item", widget: "", keys: new Set() });
    } else if (frame.kind === "widget" && key === "children") frames.push({ indent, kind: "list", widget: "", keys: new Set() });
    else if (key === "animate" || frame.kind === "transitions") frames.push({ indent, kind: "animation", widget: "", keys: new Set() });
    else if (key === "transitions") frames.push({ indent, kind: "transitions", widget: "", keys: new Set() });
  };
  for (let i = 0; i < cursorLine; i++) {
    const text = strip(lines[i]);
    if (!text.trim()) continue;
    const indent = text.length - text.trimStart().length;
    while (frames.length > 1 && top().indent >= indent) frames.pop();
    let content = text.trimStart();
    if (content.startsWith("-")) {
      if (top().kind !== "list") continue;
      frames.push({ indent, kind: "item", widget: "", keys: new Set() });
      content = content.slice(1).trimStart();
    }
    const pair = /^([\w-]+):(.*)$/.exec(content);
    if (!pair) continue;
    if (top().kind === "item") {
      // the kind's line opens the widget's keys, which a flow mapping closes on the line
      const item = frames.pop()!;
      if (!pair[2].trim()) frames.push({ indent: item.indent, kind: "widget", widget: pair[1], keys: new Set() });
      continue;
    }
    top().keys.add(pair[1]);
    open(pair[1], pair[2], indent);
  }
  return frames;
}

// Gets the frame a place on line i stands in, with `before` the line's text up to the place, and the
// keys that frame takes. Returns null where the place opens a list item outside a list.
function keysAt(schema: LayoutSchema, lines: string[], i: number, before: string): { top: Frame; keys: KindKey[] } | null {
  const indent = before.length - before.trimStart().length;
  const frames = framesAbove(lines, i);
  while (frames.length > 1 && frames[frames.length - 1].indent >= indent) frames.pop();
  let top = frames[frames.length - 1];
  let rest = before.trimStart();
  if (rest.startsWith("-")) {
    if (top.kind !== "list") return null;
    top = { indent, kind: "item", widget: "", keys: new Set() };
    rest = rest.slice(1).trimStart();
  }
  // a kind with a flow mapping on the line, such as "label: {text: A, ", takes the kind's keys
  const flow = /^([\w-]+)\s*:\s*\{/.exec(rest);
  if (flow && top.kind === "item") top = { indent, kind: "widget", widget: flow[1], keys: new Set() };
  const keys: KindKey[] =
    top.kind === "root"
      ? Object.keys(schema.properties).map((key) => ({ key, node: { type: "array", description: key === "template" ? "the template's one widget" : "the widgets of the page" } }))
      : top.kind === "animation"
        ? keysOf(schema, "animation")
        : top.kind === "item"
          ? kindsOf(schema).map((kind) => ({ key: kind, node: { type: "object", description: schema.$defs[`kind_${kind}`]?.description } }))
          : top.kind === "widget"
            ? keysOf(schema, top.widget)
            : [];
  return { top, keys };
}

// What the schema says of a word in the text: where the word stands and the description.
export interface Description {
  from: number;
  to: number;
  text: string;
}

// Gets what the schema says of the word at a place in the text: of a key, with the values it takes,
// or of a widget's kind. Returns null for any other word.
export function describeAt(schema: LayoutSchema, text: string, pos: number): Description | null {
  const start = text.lastIndexOf("\n", pos - 1) + 1;
  const lines = text.split("\n");
  const i = text.slice(0, start).split("\n").length - 1;
  const line = lines[i] ?? "";
  const column = pos - start;
  const word = [...line.matchAll(/[\w-]+/g)].find((m) => m.index <= column && column <= m.index + m[0].length);
  if (!word) return null;
  const from = start + word.index;
  const to = from + word[0].length;
  const before = line.slice(0, word.index);
  if (!/^\s*:/.test(line.slice(word.index + word[0].length))) return null;
  const found = keysAt(schema, lines, i, before);
  const node = found?.keys.find((k) => k.key === word[0])?.node;
  if (!node?.description) return null;
  // a widget's kind says what the widget is, a key also what it takes
  if (found!.top.kind === "item") return { from, to, text: `${word[0]}: ${node.description}` };
  return { from, to, text: `${word[0]}: ${node.description}\n${detailOf(node)}` };
}

// A text's opening brace and the name typed after it, at the end of the line before the cursor.
const OPEN_VALUE = /\btext\s*:\s*["']?[^"'#]*\{(\w*)$/;

// Finds every name in braces inside a text value of a layout: its name and where it stands.
export function valuesUsed(text: string): { name: string; from: number; to: number }[] {
  const found: { name: string; from: number; to: number }[] = [];
  let at = 0;
  for (const line of text.split("\n")) {
    const key = /\btext\s*:\s*/.exec(line);
    if (key) {
      const start = key.index + key[0].length;
      for (const m of line.slice(start).matchAll(/\{(\w+)\}/g)) {
        const from = at + start + (m.index ?? 0);
        found.push({ name: m[1]!, from, to: from + m[0].length });
      }
    }
    at += line.length + 1;
  }
  return found;
}

// Offers the keys of the widget the cursor stands in, the values of the key before it, and inside a
// text's braces the values the file takes.
export function layoutCompletions(schema: LayoutSchema, values: () => string[] = () => []): CompletionSource {
  return (context: CompletionContext): CompletionResult | null => {
    const doc = context.state.doc;
    const line = doc.lineAt(context.pos);
    const lines = doc.toString().split("\n");
    const before = line.text.slice(0, context.pos - line.from);
    // Inside a text's braces the file's values complete, closed by a brace where none follows.
    const open = OPEN_VALUE.exec(before);
    if (open) {
      const closed = line.text.slice(context.pos - line.from).startsWith("}");
      const options: Completion[] = values().map((v) => ({ label: v, type: "variable", apply: closed ? v : `${v}}` }));
      return options.length ? { from: context.pos - open[1]!.length, options, validFor: /^\w*$/ } : null;
    }
    const found = keysAt(schema, lines, line.number - 1, before);
    if (!found) return null;
    const { top, keys } = found;
    const value = /(?:^\s*|[{,]\s*|-\s*)([\w-]+)\s*:\s*([^,{}#]*)$/.exec(before);
    if (value) {
      const node = keys.find((k) => k.key === value[1])?.node;
      // a size offers only the sizes the widget's font comes in
      const offered = value[1] === "size" ? sizesFor(schema, fontAt(lines, line.number - 1, before)).map(String) : node ? valuesOf(node) : [];
      const options: Completion[] = offered.map((label) => ({ label, type: "enum" }));
      if (!options.length) return null;
      const token = context.matchBefore(/[^\s,{}:]*$/);
      return { from: token?.from ?? context.pos, options };
    }
    // the keys already written on the line's widget, in the flow mapping on this line as well
    const used = new Set(top.keys);
    for (const m of before.matchAll(/([\w-]+)\s*:/g)) used.add(m[1]);
    const options = keys
      .filter((k) => !used.has(k.key))
      .map((k) => ({ label: k.key, detail: detailOf(k.node), info: k.node.description, type: "property", apply: `${k.key}: ` }));
    const token = context.matchBefore(/[\w-]*$/);
    return options.length ? { from: token?.from ?? context.pos, options, validFor: /^[\w-]*$/ } : null;
  };
}
