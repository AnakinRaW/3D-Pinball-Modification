// Checks a machine config against the firmware's schema, and offers its keys and values to the
// config's editor. The schema is firmware/src/components/config.schema.json, which config-keys.h
// is generated from.
import type { Completion, CompletionContext, CompletionResult, CompletionSource } from "@codemirror/autocomplete";
import Ajv2020, { type AnySchema, type ErrorObject } from "ajv/dist/2020.js";
import schema from "../../../../firmware/src/components/config.schema.json";
import { LineCounter, parse, parseDocument, type Node } from "yaml";
import type { ConfigProblem } from "../sim/config-check";

const validate = new Ajv2020({ allErrors: true, strict: false }).compile(schema as AnySchema);

function pointerParts(pointer: string): string[] {
  return pointer.split("/").slice(1).map((part) => part.replace(/~1/g, "/").replace(/~0/g, "~"));
}

function atPath(value: unknown, pointer: string): unknown {
  let at: unknown = value;
  for (const part of pointerParts(pointer)) {
    if (at === null || typeof at !== "object") return undefined;
    at = (at as Record<string, unknown>)[part];
  }
  return at;
}

function schemaAt(pointer: string): Record<string, unknown> {
  let at = schema as Record<string, unknown>;
  for (const part of pointerParts(pointer)) {
    const properties = at.properties as Record<string, Record<string, unknown>> | undefined;
    const names = at.additionalProperties;
    // a section of free names, such as a section's lamps, and a list take one schema for every entry
    const next = properties?.[part] ?? (names && typeof names === "object" ? names : undefined) ?? at.items;
    if (!next || typeof next !== "object") return {};
    at = next as Record<string, unknown>;
  }
  return at;
}

function errorText(error: ErrorObject, value: unknown): string {
  const path = pointerParts(error.instancePath).join(".");
  if (error.keyword === "additionalProperties") {
    const unknown = String(error.params.additionalProperty);
    return `${path ? `${path}.` : ""}${unknown}: unknown key`;
  }
  if (error.keyword === "minimum" || error.keyword === "maximum") {
    const rule = schemaAt(error.instancePath);
    return `${path}: ${String(atPath(value, error.instancePath))} lies outside ${String(rule.minimum)} to ${String(rule.maximum)}`;
  }
  return `${path || "config"}: ${error.message ?? "does not match the schema"}`;
}

export function schemaProblems(text: string): string[] {
  let value: unknown;
  try {
    value = parse(text);
  } catch (error) {
    return [`config: ${error instanceof Error ? error.message : String(error)}`];
  }
  return validate(value) ? [] : (validate.errors ?? []).map((error) => errorText(error, value));
}

// The key of a section that lies nearest to a mistyped one, where one lies near enough.
function nearestKey(key: string, keys: string[]): string | undefined {
  const distance = (left: string, right: string) => {
    const row = Array.from({ length: right.length + 1 }, (_, i) => i);
    for (let i = 1; i <= left.length; i++) {
      let previous = row[0];
      row[0] = i;
      for (let j = 1; j <= right.length; j++) {
        const old = row[j];
        row[j] = Math.min(row[j] + 1, row[j - 1] + 1, previous + (left[i - 1] === right[j - 1] ? 0 : 1));
        previous = old;
      }
    }
    return row[right.length];
  };
  const closest = keys
    .map((candidate) => ({ candidate, distance: distance(key.toLowerCase(), candidate.toLowerCase()) }))
    .sort((a, b) => a.distance - b.distance)[0];
  return closest && closest.distance <= Math.max(2, Math.floor(key.length / 3)) ? closest.candidate : undefined;
}

// The schema's problems of a config at their lines and columns, for the editor. A file that is no
// YAML gives its syntax errors where `withSyntax` asks for them, and nothing else.
export function schemaProblemsAt(text: string, withSyntax: boolean): ConfigProblem[] {
  const lineCounter = new LineCounter();
  const document = parseDocument(text, { lineCounter });
  if (document.errors.length) {
    if (!withSyntax) return [];
    return document.errors.map((error) => {
      const { line, col } = lineCounter.linePos(error.pos[0]);
      return { line, column: col, text: error.message, broken: true };
    });
  }
  const value: unknown = document.toJS();
  if (validate(value)) return [];
  return (validate.errors ?? []).map((error) => {
    const parts = pointerParts(error.instancePath);
    let at = document.getIn(parts, true) as Node | undefined;
    let textOut = errorText(error, value);
    if (error.keyword === "additionalProperties") {
      const unknown = String(error.params.additionalProperty);
      const section = document.getIn(parts, true) as { items?: { key: Node }[] } | undefined;
      at = section?.items?.find((item) => String((item.key as { value?: unknown }).value) === unknown)?.key ?? at;
      const known = Object.keys((schemaAt(error.instancePath).properties as object | undefined) ?? {});
      const suggestion = nearestKey(unknown, known);
      if (suggestion) textOut += `; did you mean ${JSON.stringify(suggestion)}?`;
    }
    const { line, col } = lineCounter.linePos(at?.range?.[0] ?? 0);
    return { line, column: col, text: textOut, broken: false };
  });
}

// A node of the schema as the editor's completion reads it.
interface SchemaNode {
  type?: string | string[];
  properties?: Record<string, SchemaNode>;
  items?: SchemaNode;
  enum?: unknown[];
  default?: unknown;
  minimum?: number;
  maximum?: number;
  maxItems?: number;
  description?: string;
}

const types = (node: SchemaNode): string[] => (Array.isArray(node.type) ? node.type : node.type ? [node.type] : []);
const isSection = (node: SchemaNode) => types(node).includes("object") || !!node.properties;
const isList = (node: SchemaNode) => types(node).includes("array");

function completionDetails(node: SchemaNode): string {
  if (node.enum) return node.enum.map(String).join(" / ");
  if (types(node).includes("boolean")) return `default ${String(node.default)}`;
  if (node.minimum !== undefined || node.maximum !== undefined) {
    return `${String(node.minimum)} to ${String(node.maximum)}${node.default !== undefined ? `, default ${String(node.default)}` : ""}`;
  }
  if (isList(node)) return node.maxItems ? `list, at most ${node.maxItems}` : "list";
  return "section";
}

interface Frame {
  indent: number;
  node: SchemaNode;
  keys: Set<string>;
}

// The sections the text before a line has opened, from the top down.
function currentFrames(textBeforeLine: string): Frame[] {
  const frames: Frame[] = [{ indent: -1, node: schema as SchemaNode, keys: new Set() }];
  for (const line of textBeforeLine.split("\n")) {
    const withoutComment = line.replace(/\s+#.*$/, "");
    if (!withoutComment.trim()) continue;
    const indent = withoutComment.length - withoutComment.trimStart().length;
    while (frames.length > 1 && frames[frames.length - 1].indent >= indent) frames.pop();
    const parent = frames[frames.length - 1];
    let content = withoutComment.trimStart();
    if (content.startsWith("-")) {
      if (!isList(parent.node) || !parent.node.items) continue;
      const item = parent.node.items;
      frames.push({ indent, node: item, keys: new Set() });
      content = content.slice(1).trimStart();
      const inline = content.match(/^([\w-]+):(?:\s*(.*))?$/);
      if (inline && isSection(item)) {
        frames[frames.length - 1].keys.add(inline[1]);
        const child = item.properties?.[inline[1]];
        if (child && /^(?:\s*|#.*)$/.test(inline[2] ?? "") && (isSection(child) || isList(child))) {
          frames.push({ indent, node: child, keys: new Set() });
        }
      }
      continue;
    }
    const mapping = content.match(/^([^:#][^:]*):(?:\s*(.*))?$/);
    if (!mapping) continue;
    const key = mapping[1].trim();
    parent.keys.add(key);
    const child = parent.node.properties?.[key];
    if (child && /^(?:\s*|#.*)$/.test(mapping[2] ?? "") && (isSection(child) || isList(child))) {
      frames.push({ indent, node: child, keys: new Set() });
    }
  }
  return frames;
}

// Offers the keys of the section the cursor stands in, and the values of the key before it.
export const configCompletions: CompletionSource = (context: CompletionContext): CompletionResult | null => {
  const line = context.state.doc.lineAt(context.pos);
  const lineBefore = line.text.slice(0, context.pos - line.from);
  const frames = currentFrames(context.state.doc.sliceString(0, line.from));
  const top = frames[frames.length - 1];
  const trimmed = lineBefore.trimStart();
  const indent = lineBefore.length - trimmed.length;
  let target = top.node;
  let used = top.keys;
  if (isList(top.node) && top.node.items && (trimmed.startsWith("-") || indent > top.indent)) {
    target = top.node.items;
    used = new Set();
  }

  const inlineValue = lineBefore.match(/(?:^|[{,]\s*)([\w-]+)\s*:\s*([^,}\]]*)$/);
  const normalValue = lineBefore.match(/^\s*(?:-\s*)?([\w-]+)\s*:\s*([^#]*)$/);
  const valueMatch = inlineValue ?? normalValue;
  if (valueMatch) {
    const valueNode = target.properties?.[valueMatch[1]];
    if (!valueNode) return null;
    const options: Completion[] = [];
    if (types(valueNode).includes("boolean")) {
      options.push({ label: "true", type: "constant" }, { label: "false", type: "constant" });
    } else if (valueNode.enum) {
      options.push(...valueNode.enum.map((v) => ({ label: String(v), type: "enum", detail: v === valueNode.default ? "default" : undefined })));
    } else if (valueNode.default !== undefined && !isSection(valueNode) && !isList(valueNode)) {
      options.push({ label: String(valueNode.default), type: "constant", detail: "default" });
    }
    if (!options.length) return null;
    const token = context.matchBefore(/[^\s,}\]]*$/);
    return { from: token?.from ?? context.pos, options };
  }

  if (!target.properties) return null;
  let tokenFrom = line.from + indent;
  const prefix = lineBefore.slice(indent);
  if (prefix.startsWith("-")) tokenFrom += prefix.indexOf("-") + 1 + (prefix.slice(1).match(/^\s*/)?.[0].length ?? 0);
  else if (prefix.includes("{") || prefix.includes(",")) {
    const delimiter = Math.max(prefix.lastIndexOf("{"), prefix.lastIndexOf(","));
    tokenFrom += delimiter + 1 + (prefix.slice(delimiter + 1).match(/^\s*/)?.[0].length ?? 0);
  }
  const token = context.matchBefore(/[^\s{}[\],:#]*$/);
  if (token) tokenFrom = token.from;
  const options = Object.entries(target.properties)
    .filter(([name]) => !used.has(name))
    .map(([label, node]) => ({ label, detail: completionDetails(node), info: node.description, type: "property", apply: `${label}: ` }));
  return options.length ? { from: tokenFrom, options, validFor: /^[\w-]*$/ } : null;
};
