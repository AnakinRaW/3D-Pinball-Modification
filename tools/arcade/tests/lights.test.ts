// Runs the firmware's lamps component and lighting driver, built by "npm run wasm", against the
// machine config and the drawing.
import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { beforeEach, describe, expect, it } from "vitest";
import { CHAINS, lampSpans } from "../src/model/config";
import { setCount, setLit3a, wiringOf, writeWiring } from "../src/model/lamp-wiring";
import { hiddenStretches, type Strip } from "../src/model/playfield";
import { drawingColors, lightsOptions, loadLights, readChains, spreadSkipped, type LightsModule } from "../src/sim/lights";
import { sources } from "../src/sources";
import { loadModel } from "../src/state";

const model = loadModel(sources);
const { pf, hw } = model;
// the module's bytes from disk, since the test environment cannot fetch them
const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);
const built = (await loadLights()) !== null;
const RED = { r: 255, g: 0, b: 0 };
const WHITE = { r: 255, g: 255, b: 255 };
const FRAME_MS = 10; // the lamps component hands the driver a frame every 10 ms
const RAMP_FRAMES = 3; // lighting.h: a rise from dark to the cap takes this many frames

let m: LightsModule;

beforeEach(async () => {
  if (!built) return;
  m = (await loadLights())!;
  expect(m.setUp(hw.configText)).toBe(true);
});

const lit = (chains: Uint8Array[]) => {
  const out: [number, number][] = [];
  chains.forEach((chain, c) => {
    for (let led = 0; 3 * led < chain.length; led++) {
      if (chain[3 * led] || chain[3 * led + 1] || chain[3 * led + 2]) out.push([c, led]);
    }
  });
  return out;
};

describe.runIf(built)("the firmware's lamps in the browser", () => {
  it("places each chain's LEDs as the config gives them", () => {
    m.step(FRAME_MS);
    const chains = readChains(m);
    for (const g of Object.values(hw.config.groups)) expect(chains[CHAINS.indexOf(g.chain as never)].length).toBe(3 * g.leds);
  });

  it("takes the playfield's lamps the Arcade's model gives, by name, each on its chain and LEDs", () => {
    const spans = lampSpans(hw.config);
    expect(m.adapterA()).toBe(hw.config.adapterA);
    expect(m.lampNames()).toEqual(spans.map((s) => s.name));
    m.setAdapter(6); // it lights every LED of a lamp
    for (const span of spans) {
      m.clearLamps();
      m.effect({ target: "playfield", first: span.index, count: 1, key: 1, priority: 1, kind: "set", a: RED });
      m.step(FRAME_MS);
      const on = lit(readChains(m));
      const want = [...span.leds].sort((a, b) => a - b).map((led) => [CHAINS.indexOf(span.chain as never), led]);
      expect(on, span.name).toEqual(want);
    }
  });

  it("takes the named groups the Arcade's model gives, and runs an effect along a group in its order", () => {
    expect(m.lampGroups()).toEqual([...hw.groups].map(([name, lamps]) => ({ name, size: lamps.length })));
    const [name, lamps] = [...hw.groups].find(([, l]) => l.length > 2)!;
    m.setAdapter(6); // it lights every LED of a lamp
    m.effect({ target: "group", group: name, key: 1, priority: 1, kind: "run", pattern: "chase", a: RED, b: { r: 0, g: 0, b: 0 }, step: 40 });
    for (const lamp of lamps) {
      m.step(FRAME_MS);
      const span = hw.lamps[lamp];
      expect(lit(readChains(m)), span.name).toEqual([...span.leds].sort((a, b) => a - b).map((led) => [CHAINS.indexOf(span.chain as never), led]));
      m.step(40 - FRAME_MS);
    }
  });

  it("lights every second perimeter LED in full white at 3 A, every one at the 6 A profile's white limit", () => {
    const strip = pf.strips.find((s) => s.id === "lights-perimeter-left") as Strip;
    const hidden = new Set(hiddenStretches(strip).flatMap(([a, n]) => Array.from({ length: n }, (_, i) => a + i)));
    const visible = strip.leds.map((l) => l.index).filter((i) => !hidden.has(i));
    m.effect({ target: "perimeterLeft", key: 1, priority: 1, kind: "set", a: WHITE });
    m.step(FRAME_MS);
    const p3 = m.profile();
    expect(p3.perimeterStep).toBe(2);
    let chain = readChains(m)[0];
    const lit3 = visible.filter((i) => chain[3 * i] > 0);
    expect(lit3).toEqual(visible.filter((_, k) => k % 2 === 0));
    expect(chain[3 * lit3[0]]).toBe(p3.ambientWhite);
    for (const i of hidden) expect(chain[3 * i]).toBe(0);

    expect(m.setAdapter(6)).toBe(true);
    m.step(FRAME_MS);
    const p6 = m.profile();
    chain = readChains(m)[0];
    expect(visible.every((i) => chain[3 * i] === p6.ambientWhite)).toBe(true);
  });

  it("spreads the light of the perimeter LEDs over the ones the 3 A profile leaves dark", () => {
    const strip = pf.strips.find((s) => s.id === "lights-perimeter-left") as Strip;
    m.effect({ target: "perimeterLeft", key: 1, priority: 1, kind: "set", a: WHITE });
    m.step(FRAME_MS);
    const raw = drawingColors(pf, hw, readChains(m));
    const shown = spreadSkipped(new Map(raw), pf, hw, m.profile().perimeterStep);
    const lit = raw.get(strip.leds[0].id)!;
    const half = lit.map((v) => Math.round(v / 2));
    for (const led of strip.leds) expect(shown.get(led.id)).toEqual(led.hidden ? [0, 0, 0] : half);
    // a step of 1 leaves every color as the chain gives it
    expect(spreadSkipped(new Map(raw), pf, hw, 1)).toEqual(raw);
  });

  // the LED a run's head lights, the brightest of the chain, or -1 while the chain is dark
  const headOf = (c: Uint8Array) => {
    let head = -1;
    for (let i = 0, best = 0; 3 * i < c.length; i++) {
      if (c[3 * i] > best) [best, head] = [c[3 * i], i];
    }
    return head;
  };
  // an LED's height on a perimeter, from the config's points, evenly between them
  const heightOf = (group: "perimeter_left" | "perimeter_right", led: number) => {
    const pts = hw.config.groups[group].heights;
    for (let k = 0; k + 1 < pts.length; k++) {
      const [a, ha] = pts[k];
      const [b, hb] = pts[k + 1];
      if (led >= a && led <= b) return ha + ((hb - ha) * (led - a)) / (b - a);
    }
    return NaN;
  };
  // the heads of a run on both perimeters, frame by frame
  const heads = (frames: number) => {
    const out: [number, number][] = [];
    for (let f = 0; f < frames; f++) {
      m.step(FRAME_MS);
      const [a, b] = readChains(m);
      out.push([headOf(a), headOf(b)]);
    }
    return out;
  };
  const runBoth = (skipGaps: boolean) => {
    for (const target of ["perimeterLeft", "perimeterRight"] as const) {
      m.effect({ target, key: 1, priority: 1, kind: "run", pattern: "chase", a: WHITE, b: { r: 0, g: 0, b: 0 }, step: 250, skipGaps });
    }
  };
  const MAX_APART_MM = 15; // the heights read off the drawing hold both heads closer than this

  it("runs both perimeters by height, so both heads stay level and start again together", () => {
    m.setAdapter(6);
    runBoth(false);
    const h = heads(200);
    for (const [a, b] of h) {
      if (a >= 0 && b >= 0) expect(Math.abs(heightOf("perimeter_left", a) - heightOf("perimeter_right", b))).toBeLessThan(MAX_APART_MM);
    }
    // a head starts again at the bottom in the frame it falls back
    const restart = (side: 0 | 1) => h.findIndex(([a, b], f) => f > 0 && (side ? b : a) >= 0 && (side ? b : a) < 10 && h.slice(0, f).some((x) => x[side] > 60));
    expect(restart(0)).toBeGreaterThan(0);
    expect(restart(0)).toBe(restart(1));
  });

  it("hides a head behind its gap while it runs by height, and jumps the gap where the run asks for it", () => {
    m.setAdapter(6);
    runBoth(false);
    const byHeight = heads(140).filter(([a]) => a < 0).length;
    m.clearLamps();
    runBoth(true);
    const jumping = heads(140).filter(([a]) => a < 0).length;
    expect(byHeight).toBeGreaterThan(10);
    expect(jumping).toBe(0);
  });

  it.each([3, 6])("keeps the whole layout at full white under the %i A profile's cap", (adapter) => {
    m.setAdapter(adapter);
    m.effect({ target: "playfield", key: 1, priority: 1, kind: "set", a: WHITE });
    m.effect({ target: "ambient", key: 1, priority: 1, kind: "set", a: WHITE });
    // the first frame from dark lies under the ramp, and the frames after it reach full
    m.step(FRAME_MS);
    expect(m.capBrightness()).toBeLessThan(255);
    m.step(RAMP_FRAMES * FRAME_MS);
    expect(m.capBrightness()).toBe(255);
  });

  it("blinks on the simulated clock", () => {
    m.effect({ target: "playfield", first: 0, count: 1, key: 1, priority: 1, kind: "blink", a: RED, onMs: 100, offMs: 100, dark: true });
    const first = lampSpans(hw.config)[0];
    const red = () => readChains(m)[CHAINS.indexOf(first.chain as never)][3 * first.leds[0]];
    m.step(50);
    expect(red()).toBe(255);
    m.step(100);
    expect(red()).toBe(0);
    m.step(100);
    expect(red()).toBe(255);
  });

  it("shows a higher layer over a lower one and the lower one again once the higher is removed", () => {
    m.effect({ target: "playfield", key: 1, priority: 1, kind: "set", a: RED });
    m.effect({ target: "playfield", key: 2, priority: 5, kind: "set", a: { r: 0, g: 0, b: 255 } });
    m.step(FRAME_MS);
    let colors = drawingColors(pf, hw, readChains(m));
    expect(colors.get("lamp-scoop")).toEqual([0, 0, 255]);
    m.removeLayer(2);
    m.step(FRAME_MS);
    colors = drawingColors(pf, hw, readChains(m));
    expect(colors.get("lamp-scoop")).toEqual([255, 0, 0]);
  });

  it("shares a lamp's color among its LEDs, and shows the insert as bright as one of a single LED", () => {
    const [lampId, span] = [...hw.spans].find(([, s]) => s.leds.length > 1)!;
    m.setAdapter(6); // it lights every LED of a lamp
    m.effect({ target: "playfield", first: span.index, count: 1, key: 1, priority: 1, kind: "set", a: RED });
    m.step(FRAME_MS);
    const chain = readChains(m)[CHAINS.indexOf(span.chain as never)];
    // each LED holds 255 / n of the red, and together they give the whole red
    for (const led of span.leds) expect(chain[3 * led]).toBe(Math.round(255 / span.leds.length));
    expect(drawingColors(pf, hw, readChains(m)).get(lampId)).toEqual([255, 0, 0]);
  });

  it("lights the first and the last LED of an insert of three at 3 A, and all three at 6 A, as bright as before", async () => {
    let w = setLit3a(setCount(wiringOf(hw.configText), "target_left", 2), "target_left", [1]);
    w = setCount(w, "scoop", 3);
    const text = writeWiring(hw.configText, w);
    const wired = loadModel({ ...sources, configYml: text }).hw;
    m = (await loadLights())!;
    expect(m.setUp(text)).toBe(true);
    const reds = (id: string) => {
      const span = wired.spans.get(id)!;
      const chain = readChains(m)[CHAINS.indexOf(span.chain as never)];
      return span.leds.map((led) => chain[3 * led]);
    };
    m.effect({ target: "playfield", key: 1, priority: 1, kind: "set", a: RED });
    for (const [adapter, scoop, target] of [[3, [128, 0, 128], [0, 255]], [6, [85, 85, 85], [128, 128]]] as const) {
      m.setAdapter(adapter);
      for (let i = 0; i <= RAMP_FRAMES; i++) m.step(FRAME_MS);
      expect(reds("lamp-scoop"), `${adapter} A`).toEqual(scoop);
      expect(reds("lamp-target-left"), `${adapter} A`).toEqual(target);
      expect(drawingColors(pf, wired, readChains(m)).get("lamp-scoop"), `${adapter} A`).toEqual([255, 0, 0]);
    }
  });

  it("gives every lamp and strip LED of the drawing a color", () => {
    m.step(FRAME_MS);
    const colors = drawingColors(pf, hw, readChains(m));
    for (const l of pf.lamps) expect(colors.has(l.id), l.id).toBe(true);
    for (const s of pf.strips) for (const led of s.leds) expect(colors.has(led.id), led.id).toBe(true);
  });
});

if (!built) it.skip("the firmware's lamps need npm run wasm", () => {});
