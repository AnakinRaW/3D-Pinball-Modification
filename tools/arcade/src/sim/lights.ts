// The firmware's lamps component and lighting driver as a WebAssembly module, which "npm run wasm"
// builds from firmware/sim. This file loads the module, hands it the machine config, and
// turns the colors of its chains into the colors of the drawing's lamps and LEDs.
import { CHAINS, type Hardware } from "../model/config";
import type { Playfield, Strip } from "../model/playfield";
import type { ScreenModule } from "./screen";
import type { ShowModule } from "./shows";

export type Paint =
  | { r: number; g: number; b: number }
  | { none: true }
  | { palette: string; by?: "time" | "position" | "value" };

export type Target = "playfield" | "group" | "perimeterLeft" | "perimeterRight" | "ceiling" | "perimeter" | "ambient";
export type Kind = "set" | "off" | "blink" | "alternate" | "pulse" | "fade" | "run";

// what effect() of the module takes
export interface EffectSpec {
  target: Target;
  group?: string; // the named group of the target "group"
  first?: number; // the first lamp of the playfield or the group
  count?: number; // how many lamps from there
  key: number; // the layer's key
  priority: number; // the layer's priority
  kind: Kind;
  a?: Paint;
  b?: Paint;
  onMs?: number; // blink, alternate
  offMs?: number;
  dark?: boolean; // a blink that shows dark while off
  periodMs?: number; // pulse
  ms?: number; // fade
  pattern?: "chase" | "asteroid" | "wipe"; // run
  down?: boolean;
  step?: number; // run: ms per lamp on the playfield, mm per s along a strip
  lastingMs?: number;
  skipGaps?: boolean; // a strip's run jumps the hidden LEDs
}

export interface Profile {
  perimeterStep: number;
  ambientWhite: number; // the most brightness of a white ambient LED
  playfieldMax: number;
  capMa: number;
}

// a named group of the config, as the firmware's lamps component took it
export interface ModuleGroup {
  name: string;
  size: number;
}

// the module's functions, as firmware/sim/simulator.cpp binds them with the shows', and the
// screen's of firmware/sim/screen-simulator.cpp
export interface LightsModule extends ScreenModule, ShowModule {
  firmwareGames(): { id: string; title: string }[]; // the games the firmware carries, the built-in game first
  setUp(configYml: string): boolean;
  setAdapter(adapterA: number): boolean;
  adapterA(): number;
  lampNames(): string[];
  lampGroups(): ModuleGroup[];
  step(ms: number): number;
  nowMs(): number;
  chain(c: number): Uint8Array;
  capBrightness(): number;
  ambientLimit(): number; // the brightness the last frame left for the ambient lights
  profile(): Profile;
  effect(spec: EffectSpec): boolean;
  removeLayer(key: number): void;
  clearLamps(): void;
  setBrightness(playfield: number, ambient: number): void;
  refused(): number;
  playfieldLamps(): number;
}

export const PALETTES = ["rainbow", "rainbowStripe", "party", "ocean", "lava", "forest", "cloud", "heat"] as const;

const chainIndex = (letter: string) => CHAINS.indexOf(letter as (typeof CHAINS)[number]);

// What the module is created with. Where wasmBinary holds the bytes of simulator.wasm, the module
// takes them in place of fetching the file, as a test in jsdom has to.
export const lightsOptions: { wasmBinary?: Uint8Array } = {};

// Loads the module, or gets null where "npm run wasm" has not built it.
export const loadLights = () => loadSimulator<LightsModule>();

// Loads a fresh instance of the module with the functions T names, or gets null where "npm run
// wasm" has not built it.
export async function loadSimulator<T>(): Promise<T | null> {
  const found = import.meta.glob<{ default: (options: object) => Promise<T> }>("../wasm/simulator.mjs");
  const load = found["../wasm/simulator.mjs"];
  if (!load) return null;
  const module = await load();
  const bytes = lightsOptions.wasmBinary;
  // the module hands over its imports and takes the instance back
  const instantiateWasm = (imports: WebAssembly.Imports, receive: (instance: WebAssembly.Instance) => void) => {
    void WebAssembly.instantiate(bytes as BufferSource, imports).then((r) => receive(r.instance));
    return {};
  };
  return module.default(bytes ? { instantiateWasm } : {});
}

// Copies the colors of every chain, three bytes for each LED.
export function readChains(m: LightsModule): Uint8Array[] {
  return CHAINS.map((_, c) => m.chain(c).slice());
}

export type Rgb = [number, number, number];

// The color of every lamp and strip LED of the drawing, from the chains' colors.
export function drawingColors(pf: Playfield, hw: Hardware, chains: Uint8Array[]): Map<string, Rgb> {
  const out = new Map<string, Rgb>();
  const at = (chain: Uint8Array | undefined, led: number): Rgb =>
    chain && chain.length >= 3 * (led + 1) ? [chain[3 * led], chain[3 * led + 1], chain[3 * led + 2]] : [0, 0, 0];
  for (const [stripId, group] of Object.entries(hw.map.strips)) {
    const g = hw.config.groups[group];
    const strip = pf.items.get(stripId) as Strip | undefined;
    if (!g || !strip) continue;
    const chain = chains[chainIndex(g.chain)];
    for (const led of strip.leds) out.set(led.id, at(chain, led.index));
  }
  // an insert shows the light of all its LEDs together, up to the brightest color
  for (const [lampId, span] of hw.spans) {
    const chain = chains[chainIndex(span.chain)];
    const sum: Rgb = [0, 0, 0];
    for (const led of span.leds) at(chain, led).forEach((v, k) => (sum[k] = Math.min(255, sum[k] + v)));
    out.set(lampId, sum);
  }
  return out;
}

// the groups whose LEDs the profile lights only every perimeterStep-th of
const PERIMETERS = ["perimeter_left", "perimeter_right"];

// Spreads the light of each perimeter LED evenly over the LEDs it lights for, its step of visible
// LEDs, of which the profile leaves the others dark. A preview at a step of 2 then shows the strip as
// one band of light that is as bright in all as its lit LEDs.
export function spreadSkipped(colors: Map<string, Rgb>, pf: Playfield, hw: Hardware, step: number): Map<string, Rgb> {
  if (step <= 1) return colors;
  for (const [stripId, group] of Object.entries(hw.map.strips)) {
    const strip = pf.items.get(stripId) as Strip | undefined;
    if (!PERIMETERS.includes(group) || !strip) continue;
    const shown = strip.leds.filter((l) => !l.hidden);
    for (let k = 0; k < shown.length; k += step) {
      const lit = colors.get(shown[k].id) ?? [0, 0, 0];
      const each = lit.map((v) => Math.round(v / step)) as Rgb;
      for (const led of shown.slice(k, k + step)) colors.set(led.id, each);
    }
  }
  return colors;
}
