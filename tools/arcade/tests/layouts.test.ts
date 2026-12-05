// The host views' layout files in the firmware's WebAssembly module, built by "npm run wasm": each
// file in the repository is the one the firmware carries and reads without a mistake, every view
// drawn from its file shows the same pixels as the view built in C++, an edited file draws at once,
// and the schema the editor takes accepts every file the firmware carries.
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import Ajv2020 from "ajv/dist/2020";
import { parse } from "yaml";
import { beforeAll, describe, expect, it } from "vitest";
import { lightsOptions, loadSimulator } from "../src/sim/lights";
import { LAYOUT_SCENES, layoutProblemLine, type LayoutModule } from "../src/sim/layouts";
import type { ScreenModule } from "../src/sim/screen";

type Module = LayoutModule & ScreenModule & { step(ms: number): void };

const wasm = resolve("src/wasm/simulator.wasm");
let built = false;
try {
  lightsOptions.wasmBinary = readFileSync(wasm);
  const probe = await loadSimulator<Partial<Module>>();
  built = typeof probe?.layoutLoad === "function";
} catch {
  built = false;
}

const REFRESH_MS = 40; // longer than LVGL's refresh period, which its animations step at
const file = (name: string) => readFileSync(resolve(`../../firmware/src/resources/views/${name}.yml`), "utf8").replace(/\r\n/g, "\n");

describe.runIf(built)("the host's layout files", () => {
  let m: Module;
  beforeAll(async () => {
    m = (await loadSimulator<Module>())!;
    expect(m.screenBegin()).toBe(true);
    m.screenAnimate(false);
  });

  // Draws a scene and copies its pixels.
  const draw = (key: string) => {
    expect(m.screenScene(key), key).toBe(true);
    m.step(2 * REFRESH_MS);
    return Uint8Array.from(m.screenPixels());
  };

  it("carries each file of the repository unchanged and reads it without a mistake", () => {
    expect(m.layoutNames()).toEqual(Object.keys(LAYOUT_SCENES));
    for (const name of m.layoutNames()) {
      expect(m.layoutText(name)).toBe(file(name));
      const read = m.layoutLoad(name, file(name));
      expect(read.problems.map(layoutProblemLine)).toEqual([]);
      expect(read.ok).toBe(true);
    }
  });

  it("draws every view from its file with the pixels of its view in C++", () => {
    for (const [name, scenes] of Object.entries(LAYOUT_SCENES)) {
      m.layoutLoad(name, file(name));
      for (const key of scenes) {
        m.screenReference(true);
        const code = draw(key);
        m.screenReference(false);
        const layout = draw(key);
        let differ = 0;
        for (let i = 0; i < code.length; i += 2) {
          if (code[i] !== layout[i] || code[i + 1] !== layout[i + 1]) differ++;
        }
        expect(differ, `${name} in ${key}`).toBe(0);
      }
    }
  });

  it("draws an edited file at once and names each mistake with its line and column", () => {
    const lower = file("notice-view").replace("pad_top: 10", "pad_top: 30");
    m.layoutLoad("notice-view", file("notice-view"));
    const before = draw("restarted");
    expect(m.layoutLoad("notice-view", lower).ok).toBe(true);
    expect(draw("restarted")).not.toEqual(before);
    const broken = lower.replace("        title: NOTICE\n", "        title: NOTICE\n        wobble: 3\n");
    const read = m.layoutLoad("notice-view", broken);
    expect(read.ok).toBe(false);
    expect(read.problems.map(layoutProblemLine)).toEqual(["notice-view.yml:15:9: wobble: unknown key of a card"]);
    expect(m.layoutLoad("no-view", lower).ok).toBe(false);
    m.layoutLoad("notice-view", file("notice-view"));
    expect(draw("restarted")).toEqual(before);
  });

  it("gives the place of each widget a notice built from its file, and none where the scene shows no notice", () => {
    m.layoutLoad("notice-view", file("notice-view"));
    draw("restarted");
    const boxes = m.layoutBoxes();
    const card = boxes.find((b) => b.index === 2)!;
    // the card stands in the middle of the screen, and the sunburst background fills it
    expect(card.x + card.width / 2).toBeCloseTo(160, 0);
    expect(boxes.find((b) => b.index === 0)).toMatchObject({ x: 0, y: 0, width: 320, height: 240 });
    expect(boxes.every((b) => b.index < 96)).toBe(true);
    draw("games");
    expect(m.layoutBoxes()).toEqual([]);
    m.screenReference(true);
    draw("restarted");
    expect(m.layoutBoxes()).toEqual([]);
    m.screenReference(false);
  });

  it("gives a schema that takes every file the firmware carries and refuses a host's widget in a slide", () => {
    const ajv = new Ajv2020({ allErrors: true, strict: false });
    const host = ajv.compile(JSON.parse(m.layoutSchema(true)));
    for (const name of m.layoutNames()) {
      expect(host(parse(file(name))), JSON.stringify(host.errors)).toBe(true);
    }
    expect(host({ widgets: [{ type: "card", wobble: 3 }] })).toBe(false);
    const slide = ajv.compile(JSON.parse(m.layoutSchema(false)));
    expect(slide({ widgets: [{ type: "label", text: "Score {score}", font: "archivo_black_20", color: "gold" }] })).toBe(true);
    expect(slide({ widgets: [{ type: "sunburst_background" }] })).toBe(false);
    expect(slide({ widgets: [{ type: "button", on_press: "go" }] })).toBe(false);
  });
});
