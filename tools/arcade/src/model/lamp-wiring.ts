// The lamps of the machine config as the Machine view's Lamps page changes them: the chain of each
// group of LEDs, the strips' counts and gaps, the playfield's lamps with their LEDs, the lamps whose
// LEDs show more than an even share, the LEDs a lamp lights with the 3 A adapter, and the named groups.
// A change to a lamp keeps the order of the wire: a lamp put between two others moves the LEDs behind it on. The file keeps the text of every entry that did not change.
import { isMap, isScalar, parseDocument, type Pair, type YAMLMap } from "yaml";
import { drawingLampId, SECTIONS, STRIP_GROUPS } from "./config";

export type Section = (typeof SECTIONS)[number];
export const LED_GROUPS = [...STRIP_GROUPS, ...SECTIONS] as const;

export type Strip = (typeof STRIP_GROUPS)[number];
export type Gap = [first: number, count: number]; // a stretch of a strip that stays hidden and dark

export interface WiredLamp {
  name: string;
  leds: number[]; // on the section's chain
}

export interface Wiring {
  chains: Record<string, string>; // a group of LEDs → its chain, A to F
  counts: Record<string, number>; // a group of LEDs → its count
  gaps: Record<string, Gap[]>; // a strip → its hidden stretches
  lamps: Record<Section, WiredLamp[]>;
  shares: Record<string, number>; // a lamp → the share of its color each of its LEDs shows
  leds3a: Record<string, number[]>; // a lamp → the places among its LEDs that light with the 3 A adapter, so they move with the lamp
  groups: Record<string, string[]>; // a named group → its lamps in the order a run takes them
}

// The config's name of a lamp of the drawing: lamp-star-100 is star_100.
export const configLampName = (id: string) => id.replace(/^lamp-/, "").replace(/-/g, "_");
export { drawingLampId };

const keyOf = (p: Pair) => (isScalar(p.key) ? String(p.key.value) : "");
const pairOf = (map: YAMLMap, key: string) => (map.items as Pair[]).find((p) => keyOf(p) === key);

function mapAt(text: string, path: string[]): YAMLMap | null {
  const doc = parseDocument(text);
  let at: unknown = doc.errors.length ? null : doc.contents;
  for (const key of path) at = isMap(at) ? pairOf(at, key)?.value : null;
  return isMap(at) ? at : null;
}

const plain = (text: string, path: string[]) => (mapAt(text, path)?.toJSON() ?? {}) as Record<string, unknown>;

export function wiringOf(text: string): Wiring {
  const lamps = plain(text, ["lamps"]) as Record<string, Record<string, unknown> | undefined>;
  const w: Wiring = { chains: {}, counts: {}, gaps: {}, lamps: { playfield_lower: [], playfield_middle: [], playfield_upper: [] }, shares: {}, leds3a: {}, groups: {} };
  for (const g of LED_GROUPS) {
    if (!lamps[g]) continue;
    w.chains[g] = String(lamps[g].chain ?? "");
    w.counts[g] = Number(lamps[g].leds ?? 0);
  }
  for (const g of STRIP_GROUPS) {
    const pairs = lamps[g]?.gaps;
    if (g in w.chains) w.gaps[g] = Array.isArray(pairs) ? pairs.filter(Array.isArray).map(([first, count]) => [Number(first), Number(count)]) : [];
  }
  for (const s of SECTIONS) {
    const named = (lamps[s]?.lamps ?? {}) as Record<string, unknown>;
    w.lamps[s] = Object.entries(named).map(([name, leds]) => ({ name, leds: (Array.isArray(leds) ? leds : [leds]).map(Number) }));
  }
  for (const [name, share] of Object.entries(lamps.led_shares ?? {})) w.shares[name] = Number(share);
  for (const [name, leds] of Object.entries(lamps.leds_3a ?? {})) {
    const own = lampOf(w, name)?.leds ?? [];
    const places = (Array.isArray(leds) ? leds : [leds]).map((led) => own.indexOf(Number(led))).filter((k) => k >= 0);
    if (places.length) w.leds3a[name] = places;
  }
  for (const [name, list] of Object.entries(lamps.groups ?? {})) w.groups[name] = Array.isArray(list) ? list.map(String) : [];
  return w;
}

// ---- Changes

export const sectionOf = (w: Wiring, name: string): Section | null => SECTIONS.find((s) => w.lamps[s].some((l) => l.name === name)) ?? null;
export const lampOf = (w: Wiring, name: string): WiredLamp | undefined => SECTIONS.flatMap((s) => w.lamps[s]).find((l) => l.name === name);
// a section's lamps along the wire
export const alongWire = (w: Wiring, s: Section): WiredLamp[] => [...w.lamps[s]].sort((a, b) => Math.min(...a.leds) - Math.min(...b.leds));

const withSection = (w: Wiring, s: Section, lamps: WiredLamp[], count: number): Wiring => ({
  ...w,
  lamps: { ...w.lamps, [s]: lamps },
  counts: { ...w.counts, [s]: count },
});

// Takes a lamp off its chain. The LEDs behind it move up.
export function takeOff(w: Wiring, name: string): Wiring {
  const s = sectionOf(w, name);
  const lamp = lampOf(w, name);
  if (!s || !lamp) return w;
  const rest = w.lamps[s]
    .filter((l) => l.name !== name)
    .map((l) => ({ ...l, leds: l.leds.map((led) => led - lamp.leds.filter((gone) => gone < led).length) }));
  return withSection(w, s, rest, Math.max(0, w.counts[s] - lamp.leds.length));
}

// Puts a lamp on a section's chain before another lamp, or behind the last LED where none is given.
// It keeps its count of LEDs, one for a lamp that had none, and the LEDs behind it move on.
export function putBefore(w: Wiring, name: string, s: Section, before: string | null, count = lampOf(w, name)?.leds.length ?? 1): Wiring {
  if (before === name) return w;
  const off = takeOff(w, name);
  const next = before === null ? undefined : off.lamps[s].find((l) => l.name === before);
  const at = next ? Math.min(...next.leds) : (off.counts[s] ?? 0);
  const moved = off.lamps[s].map((l) => ({ ...l, leds: l.leds.map((led) => (led >= at ? led + count : led)) }));
  const lamp = { name, leds: Array.from({ length: count }, (_, i) => at + i) };
  const k = next ? moved.findIndex((l) => l.name === before) : moved.length;
  return withSection(off, s, [...moved.slice(0, k), lamp, ...moved.slice(k)], (off.counts[s] ?? 0) + count);
}

// Gives a lamp another count of LEDs at its place on the wire.
export function setCount(w: Wiring, name: string, count: number): Wiring {
  const s = sectionOf(w, name);
  if (!s || count < 1) return w;
  const along = alongWire(w, s);
  const next = along[along.findIndex((l) => l.name === name) + 1];
  if (count !== lampOf(w, name)!.leds.length) w = setLit3a(w, name, null);
  // the LEDs behind the last lamp that light none stay behind it
  const lamp = lampOf(w, name)!;
  if (next) return putBefore(w, name, s, next.name, count);
  const first = Math.min(...lamp.leds);
  const lamps = w.lamps[s].map((l) => (l.name === name ? { name, leds: Array.from({ length: count }, (_, i) => first + i) } : l));
  return withSection(w, s, lamps, Math.max(first + count, w.counts[s] + count - lamp.leds.length));
}

// Gives a lamp exactly these LEDs and leaves every other lamp where it is.
export function setLeds(w: Wiring, name: string, leds: number[]): Wiring {
  const s = sectionOf(w, name);
  if (!s || !leds.length) return w;
  if (leds.length !== lampOf(w, name)!.leds.length) w = setLit3a(w, name, null);
  return withSection(w, s, w.lamps[s].map((l) => (l.name === name ? { name, leds } : l)), Math.max(w.counts[s], Math.max(...leds) + 1));
}

// Puts a group of LEDs on another chain. The group that had the chain takes the free one.
export function setChain(w: Wiring, group: string, chain: string): Wiring {
  const other = Object.keys(w.chains).find((g) => g !== group && w.chains[g] === chain);
  return { ...w, chains: { ...w.chains, ...(other ? { [other]: w.chains[group] } : {}), [group]: chain } };
}

export const setStripCount = (w: Wiring, strip: Strip, count: number): Wiring => ({ ...w, counts: { ...w.counts, [strip]: count } });
export const inGap = (w: Wiring, strip: Strip, led: number): boolean => (w.gaps[strip] ?? []).some(([first, count]) => led >= first && led < first + count);

// Sets a strip's gaps, in the order of its LEDs. Gaps that touch or overlap become one.
export function setGaps(w: Wiring, strip: Strip, gaps: Gap[]): Wiring {
  const out: Gap[] = [];
  for (const [first, count] of [...gaps].sort((a, b) => a[0] - b[0])) {
    const last = out[out.length - 1];
    if (last && first <= last[0] + last[1]) last[1] = Math.max(last[1], first + count - last[0]);
    else if (count > 0) out.push([first, count]);
  }
  return { ...w, gaps: { ...w.gaps, [strip]: out } };
}

// The gap from one LED to another, in either order.
export const gapBetween = (a: number, b: number): Gap => [Math.min(a, b), Math.abs(a - b) + 1];

// Sets the share of a lamp's color each of its LEDs shows, null for the even share.
export function setShare(w: Wiring, name: string, share: number | null): Wiring {
  const { [name]: _, ...rest } = w.shares;
  return { ...w, shares: share === null ? rest : name in w.shares ? { ...w.shares, [name]: share } : { ...rest, [name]: share } };
}

// The places a lamp of so many LEDs lights with the 3 A adapter where the config names none, as the lamps
// component picks them: every second one from three LEDs on.
const lit3aByCount = (count: number): number[] => Array.from({ length: count }, (_, k) => k).filter((k) => count < 3 || k % 2 === 0);
export const lit3a = (w: Wiring, name: string): number[] => w.leds3a[name] ?? lit3aByCount(lampOf(w, name)?.leds.length ?? 0);

// Sets the places among a lamp's LEDs that light with the 3 A adapter, null for the ones its count gives.
export function setLit3a(w: Wiring, name: string, places: number[] | null): Wiring {
  const { [name]: _, ...rest } = w.leds3a;
  const sorted = [...(places ?? [])].sort((a, b) => a - b);
  if (!sorted.length || same(sorted, lit3aByCount(lampOf(w, name)?.leds.length ?? 0))) return { ...w, leds3a: rest };
  return { ...w, leds3a: name in w.leds3a ? { ...w.leds3a, [name]: sorted } : { ...rest, [name]: sorted } };
}

// The LEDs a lamp lights with an adapter, each with the value white gets on it, 0 to 255.
export function litLeds(w: Wiring, name: string, adapterA: number): { leds: number[]; value: number } {
  const own = lampOf(w, name)?.leds ?? [];
  const leds = adapterA >= 6 ? own : lit3a(w, name).map((k) => own[k]!);
  return { leds, value: Math.round(255 * Math.min(1, w.shares[name] ?? 1 / leds.length)) };
}

export const setGroup = (w: Wiring, group: string, lamps: string[]): Wiring => ({ ...w, groups: { ...w.groups, [group]: lamps } });

export function removeGroup(w: Wiring, group: string): Wiring {
  const { [group]: _, ...groups } = w.groups;
  return { ...w, groups };
}

// Puts a lamp into a named group before another one, or at its end where none is given.
export function putInGroup(w: Wiring, group: string, name: string, before: string | null): Wiring {
  if (before === name) return w;
  const rest = (w.groups[group] ?? []).filter((n) => n !== name);
  const at = before === null ? rest.length : rest.indexOf(before);
  return setGroup(w, group, [...rest.slice(0, at), name, ...rest.slice(at)]);
}

// ---- The file

const lineStart = (text: string, at: number) => text.lastIndexOf("\n", at - 1) + 1;
const lineEnd = (text: string, at: number) => {
  const end = text.indexOf("\n", at);
  return end < 0 ? text.length : end;
};
// where a node's text ends, before the line breaks and the spaces after it
const nodeEnd = (text: string, node: { range?: [number, number, number] | null }) => text.slice(0, node.range![1]).trimEnd().length;
const rangeOf = (v: unknown) => (v as { range?: [number, number, number] | null } | null)?.range ?? null;
const same = (a: unknown, b: unknown) => JSON.stringify(a) === JSON.stringify(b);

const written = (v: unknown): string => (Array.isArray(v) ? `[${v.map(written).join(", ")}]` : String(v));

// Sets the value of one key of the map at the path, in place of the old one or as a new last line.
function setValue(text: string, path: string[], key: string, value: unknown): string {
  const map = mapAt(text, path);
  if (!map) return text;
  const pair = pairOf(map, key);
  const range = rangeOf(pair?.value);
  if (pair && range) {
    if (same((pair.value as { toJSON(): unknown }).toJSON(), value)) return text;
    return text.slice(0, range[0]) + written(value) + text.slice(nodeEnd(text, pair.value as never));
  }
  return addLine(text, map, `${key}: ${written(value)}`);
}

// Sets a number of the config's lamps section, such as playfield_brightness.
export const setLampNumber = (text: string, key: string, value: number): string => setValue(text, ["lamps"], key, value);

// Adds lines behind the last entry of a map, at the map's column.
function addLine(text: string, map: YAMLMap, line: string): string {
  const last = map.items[map.items.length - 1] as Pair;
  const end = nodeEnd(text, (rangeOf(last.value) ? last.value : last.key) as never);
  if (map.flow) return `${text.slice(0, end)}, ${line}${text.slice(end)}`;
  const at = lineEnd(text, end);
  const first = rangeOf((map.items[0] as Pair).key)![0];
  const indent = " ".repeat(first - lineStart(text, first));
  return `${text.slice(0, at)}\n${line
    .split("\n")
    .map((l) => indent + l)
    .join("\n")}${text.slice(at)}`;
}

// Sets every entry of the map under a key. An entry that stays keeps its line and the comments above
// it, and a map without entries takes its key along.
function setEntries(text: string, path: string[], key: string, entries: [string, unknown][]): string {
  const parent = mapAt(text, path);
  if (!parent) return text;
  const pair = pairOf(parent, key);
  const old = isMap(pair?.value) ? pair.value : null;
  if (same(Object.entries((old?.toJSON() ?? {}) as Record<string, unknown>), entries)) return text;
  const keyAt = pair ? rangeOf(pair.key)![0] : 0;
  if (!entries.length) {
    // the key's line goes with its entries
    if (!pair) return text;
    const end = lineEnd(text, nodeEnd(text, (rangeOf(pair.value) ? pair.value : pair.key) as never));
    return parent.flow ? text : text.slice(0, lineStart(text, keyAt)) + text.slice(Math.min(text.length, end + 1));
  }
  const line = ([k, v]: [string, unknown]) => `${k}: ${written(v)}`;
  if (!old?.items.length) {
    const block = `${key}:\n${entries.map((e) => `  ${line(e)}`).join("\n")}`;
    if (!pair) return addLine(text, parent, block);
    const indent = " ".repeat(keyAt - lineStart(text, keyAt));
    const end = nodeEnd(text, (rangeOf(pair.value) ? pair.value : pair.key) as never);
    return text.slice(0, keyAt) + block.replace(/\n/g, `\n${indent}`) + text.slice(Math.max(end, text.indexOf(":", keyAt) + 1));
  }
  if (old.flow) {
    const r = rangeOf(old)!;
    return `${text.slice(0, r[0])}{ ${entries.map(line).join(", ")} }${text.slice(nodeEnd(text, old))}`;
  }
  const items = old.items as Pair[];
  const first = rangeOf(items[0].key)![0];
  const indent = " ".repeat(first - lineStart(text, first));
  // each entry's lines, from behind the entry before it, so a comment stays with the entry below it
  const from = lineEnd(text, keyAt) + 1;
  const lines = new Map<string, { before: string; value: unknown; after: string; whole: string }>();
  let at = from;
  for (const item of items) {
    const range = rangeOf(item.value);
    const end = nodeEnd(text, (range ? item.value : item.key) as never);
    const stop = lineEnd(text, end);
    lines.set(keyOf(item), {
      before: text.slice(at, range?.[0] ?? end),
      value: (item.value as { toJSON?(): unknown } | null)?.toJSON?.(),
      after: text.slice(end, stop),
      whole: text.slice(at, stop),
    });
    at = stop + 1;
  }
  const body = entries.map(([k, v]) => {
    const was = lines.get(k);
    if (!was) return indent + line([k, v]);
    return same(was.value, v) ? was.whole : was.before + written(v) + was.after;
  });
  return text.slice(0, from) + body.join("\n") + text.slice(at - 1);
}

// Writes the wiring into the config's text, which changes only where the wiring does.
export function writeWiring(text: string, w: Wiring): string {
  let out = text;
  for (const g of LED_GROUPS) {
    if (!(g in w.chains)) continue;
    out = setValue(out, ["lamps", g], "chain", w.chains[g]);
    out = setValue(out, ["lamps", g], "leds", w.counts[g]);
  }
  for (const g of STRIP_GROUPS) {
    // a strip without gaps gets no key for them
    if (w.gaps[g]?.length || plain(out, ["lamps", g]).gaps) out = setValue(out, ["lamps", g], "gaps", w.gaps[g] ?? []);
  }
  for (const s of SECTIONS) {
    if (!(s in w.chains)) continue;
    out = setEntries(out, ["lamps", s], "lamps", w.lamps[s].map((l) => [l.name, l.leds.length === 1 ? l.leds[0] : l.leds]));
  }
  out = setEntries(out, ["lamps"], "led_shares", Object.entries(w.shares));
  const leds3a = Object.entries(w.leds3a).flatMap(([name, places]): [string, number[]][] => {
    const leds = lampOf(w, name)?.leds;
    return leds ? [[name, places.map((k) => leds[k]!)]] : [];
  });
  // a file whose entries fit their lamps keeps their order of the LEDs
  if (!same(wiringOf(out).leds3a, w.leds3a)) out = setEntries(out, ["lamps"], "leds_3a", leds3a);
  return setEntries(out, ["lamps"], "groups", Object.entries(w.groups));
}
