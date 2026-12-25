// Plays .lights files on the firmware's show player and lamps, built by "npm run wasm".
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import { beforeEach, describe, expect, it } from "vitest";
import { drawingColors, lightsOptions, loadLights, readChains, type LightsModule } from "../src/sim/lights";
import { problemLine } from "../src/sim/shows";
import { sources } from "../src/sources";
import { loadModel } from "../src/state";

const model = loadModel(sources);
const { pf, hw } = model;
const attract = readFileSync(resolve("lights/attract.lights"), "utf8");

const wasm = resolve("src/wasm/simulator.wasm");
let built = false;
try {
  lightsOptions.wasmBinary = readFileSync(wasm);
  built = (await loadLights()) !== null;
} catch {
  built = false;
}

// Expects a color within the steps a lamp of several LEDs rounds by.
function expectNear(seen: number[], wanted: number[]) {
  expect(Math.max(...seen.map((v, i) => Math.abs(v - wanted[i]!))), `${seen} is not ${wanted}`).toBeLessThan(4);
}

describe.runIf(built)("playing a show on the firmware's lamps", () => {
  let m: LightsModule;
  beforeEach(async () => {
    m = (await loadLights())!;
    m.setUp(hw.configText);
  });
  const color = (id: string) => drawingColors(pf, hw, readChains(m)).get(id)!;

  it("reads every show of the Arcade without a mistake", () => {
    for (const name of ["attract", "sync-demo"]) {
      const info = m.showLoad(readFileSync(resolve(`lights/${name}.lights`), "utf8"), `${name}.lights`);
      expect(info.problems.map((p) => problemLine(`${name}.lights`, p))).toEqual([]);
      expect(info.ok).toBe(true);
    }
    const info = m.showLoad(attract, "attract.lights");
    expect(info.name).toBe("attract");
    expect(info.lengthMs).toBe(8000);
    expect(info.tracks).toBe(3);
  });

  it("names a lamp the config does not know with its line and column", () => {
    const info = m.showLoad("steps:\n  - {at: 0, lamps: nowhere, effect: set, a: red}\n", "bad.lights");
    expect(info.ok).toBe(false);
    expect(info.problems.map((p) => problemLine("bad.lights", p))).toEqual(['bad.lights:2:13: lamp "nowhere" unknown']);
  });

  it("shows the counted stars above the background and clears them for the next round", () => {
    m.showLoad(attract, "attract.lights");
    m.showStart(200, 10);
    m.step(700);
    expectNear(color("lamp-star-200"), [255, 120, 0]);
    m.step(6000 - 700 + 50);
    expect(["255,0,0", "255,120,0"]).toContain(color("lamp-scoop").join(","));
    m.step(8000 - 6050 + 100);
    expect(color("lamp-star-1000")).not.toEqual([255, 255, 255]);
  });

  it("starts a show as though it had begun a time ago, with every step due by then started and every ended effect gone", () => {
    m.showLoad(attract, "attract.lights");
    m.showSeek(200, 10, 690);
    m.step(10);
    expect(m.showPlaying()).toBe(true);
    expectNear(color("lamp-star-200"), [255, 120, 0]);
    expect(color("lamp-star-300")).not.toEqual([255, 120, 0]);
    // star_100 lasts from 500 ms for 2900 ms, so at 3500 ms it has ended
    m.showSeek(200, 10, 3490);
    m.step(10);
    expect(color("lamp-star-100")).not.toEqual([255, 120, 0]);
    m.showSeek(200, 10, 990);
    m.step(10);
    expectNear(color("lamp-star-100"), [255, 120, 0]);
  });

  it("plays the whole attract show with no effect refused, and stop() leaves the lamps dark", () => {
    m.showLoad(attract, "attract.lights");
    m.showStart(200, 10);
    m.step(20000);
    expect(m.showPlaying()).toBe(true);
    expect(m.refused()).toBe(0);
    m.showStop();
    m.step(20);
    expect([...drawingColors(pf, hw, readChains(m)).values()].every(([r, g, b]) => r + g + b === 0)).toBe(true);
  });
});
