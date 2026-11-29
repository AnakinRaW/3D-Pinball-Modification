// Checks a machine config against the firmware's schema.
import Ajv2020, { type AnySchema, type ErrorObject } from "ajv/dist/2020.js";
import schema from "../../../../firmware/src/components/config.schema.json";
import { parse } from "yaml";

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
    if (!properties?.[part]) return {};
    at = properties[part];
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