// The JSON Schema of a layout file, as the firmware's slide reader gives it from its tables: the
// kinds of widgets, the keys each kind takes with their values, and the completion of the layout
// editor, which offers the keys of the widget the cursor stands in and the values of the key
// before it.
import type { Completion, CompletionContext, CompletionResult, CompletionSource } from "@codemirror/autocomplete";

// a node of the schema as the editor reads it
export interface SchemaNode {
  type?: string;
  enum?: unknown[];
  const?: unknown;
  minimum?: number;
  maximum?: number;
  anyOf?: SchemaNode[];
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

// Gets the kinds of widgets a layout takes, in the reader's order.
export const kindsOf = (schema: LayoutSchema): string[] => (schema.$defs.widget?.properties?.type?.enum ?? []).map(String);

// Gets the keys a kind takes besides its type, an animation's keys for "animation".
export function keysOf(schema: LayoutSchema, kind: string): KindKey[] {
  const def = kind === "animation" ? schema.$defs.animation : schema.$defs[`kind_${kind}`];
  return Object.entries(def?.properties ?? {})
    .filter(([key]) => key !== "type")
    .map(([key, node]) => ({ key, node: resolve(schema, node) }));
}

// Gets whether a kind holds widgets.
export const holdsWidgets = (schema: LayoutSchema, kind: string) => keysOf(schema, kind).some((k) => k.key === "widgets");

// Gets whether a key's value is a list or a mapping, which the parameters leave to the text.
export const isNested = (node: SchemaNode) => node.type === "array" || node.type === "object" || !!node.properties;

// Writes what a key takes in a few words: its choices, its range or its kind of value.
export function detailOf(node: SchemaNode): string {
  if (node.enum) return node.enum.map(String).join(" / ");
  if (node.type === "boolean") return "true / false";
  if (node.type === "integer") return `${String(node.minimum)} to ${String(node.maximum)}`;
  if (node.anyOf) return "pixels, a share or content";
  if (node.type === "array") return "list";
  if (isNested(node)) return "mapping";
  return "text";
}

// The values a key's completion offers.
function valuesOf(node: SchemaNode): string[] {
  if (node.enum) return node.enum.map(String);
  if (node.type === "boolean") return ["true", "false"];
  if (node.anyOf) return ["content", "100%"];
  return [];
}

type FrameKind = "root" | "list" | "widget" | "animation";

interface Frame {
  indent: number;
  kind: FrameKind;
  widget: string; // the widget's kind, "" where its type is not written yet
  keys: Set<string>;
}

const strip = (line: string) => line.replace(/\s+#.*$/, "").replace(/^\s*#.*$/, "");

// Finds the type of the widget a list item opens at line i, in the item's lines below it as well.
function typeOfItem(lines: string[], i: number): string {
  const indent = lines[i].length - lines[i].trimStart().length;
  const own = /^\s*-\s*(?:\{\s*)?type:\s*([\w-]+)/.exec(lines[i]) ?? /[{,]\s*type:\s*([\w-]+)/.exec(lines[i]);
  if (own) return own[1];
  for (let j = i + 1; j < lines.length; j++) {
    const text = strip(lines[j]);
    if (!text.trim()) continue;
    const at = text.length - text.trimStart().length;
    if (at <= indent) break;
    const found = new RegExp(`^\\s{${indent + 2}}type:\\s*([\\w-]+)`).exec(text);
    if (found) return found[1];
  }
  return "";
}

// The frames the lines above the cursor's line have opened, from the top down.
function framesAbove(lines: string[], cursorLine: number): Frame[] {
  const frames: Frame[] = [{ indent: -1, kind: "root", widget: "", keys: new Set() }];
  const open = (key: string, rest: string, indent: number) => {
    if (rest.trim()) return;
    if (key === "widgets") frames.push({ indent, kind: "list", widget: "", keys: new Set() });
    if (key === "animate") frames.push({ indent, kind: "animation", widget: "", keys: new Set() });
  };
  for (let i = 0; i < cursorLine; i++) {
    const text = strip(lines[i]);
    if (!text.trim()) continue;
    const indent = text.length - text.trimStart().length;
    while (frames.length > 1 && frames[frames.length - 1].indent >= indent) frames.pop();
    let content = text.trimStart();
    if (content.startsWith("-")) {
      if (frames[frames.length - 1].kind !== "list") continue;
      frames.push({ indent, kind: "widget", widget: typeOfItem(lines, i), keys: new Set() });
      content = content.slice(1).trimStart();
      if (content.startsWith("{")) {
        frames.pop();
        continue;
      }
    }
    const pair = /^([\w-]+):(.*)$/.exec(content);
    if (!pair) continue;
    frames[frames.length - 1].keys.add(pair[1]);
    open(pair[1], pair[2], indent);
  }
  return frames;
}

// Offers the keys of the widget the cursor stands in, and the values of the key before it.
export function layoutCompletions(schema: LayoutSchema): CompletionSource {
  return (context: CompletionContext): CompletionResult | null => {
    const doc = context.state.doc;
    const line = doc.lineAt(context.pos);
    const lines = doc.toString().split("\n");
    const before = line.text.slice(0, context.pos - line.from);
    const indent = before.length - before.trimStart().length;
    const frames = framesAbove(lines, line.number - 1);
    while (frames.length > 1 && frames[frames.length - 1].indent >= indent) frames.pop();
    let top = frames[frames.length - 1];
    if (before.trimStart().startsWith("-")) {
      if (top.kind !== "list") return null;
      top = { indent, kind: "widget", widget: typeOfItem(lines, line.number - 1), keys: new Set() };
    }
    const keys: KindKey[] =
      top.kind === "root"
        ? [{ key: "widgets", node: { type: "array", description: "the widgets of the layout" } }]
        : top.kind === "animation"
          ? keysOf(schema, "animation")
          : top.kind === "widget"
            ? [{ key: "type", node: { enum: kindsOf(schema), description: "what the widget is" } }, ...(top.widget ? keysOf(schema, top.widget) : [])]
            : [];
    const value = /(?:^\s*|[{,]\s*|-\s*)([\w-]+)\s*:\s*([^,}#]*)$/.exec(before);
    if (value) {
      const node = keys.find((k) => k.key === value[1])?.node;
      const options: Completion[] = node ? valuesOf(node).map((label) => ({ label, type: "enum" })) : [];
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
