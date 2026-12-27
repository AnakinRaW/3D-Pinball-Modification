// The host views' layout files in the firmware's WebAssembly module, built by "npm run wasm": each
// file in the repository is the one the firmware carries and reads without a mistake, every scene
// of a file builds its view from that file, an edited file draws at once, and the schema the editor
// takes accepts every file the firmware carries.
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import Ajv2020 from "ajv/dist/2020";
import { parse } from "yaml";
import { beforeAll, describe, expect, it } from "vitest";
import { lightsOptions, loadSimulator } from "../src/sim/lights";
import { CODE_SCENES, LAYOUT_SCENES, layoutProblemLine, type LayoutModule } from "../src/sim/layouts";
import { viewFolders } from "../src/ui/studio/tabs/screens/layouts";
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
// A toast drops in over 200 ms and the menu snaps open in 150 ms. A frame inside a movement
// depends on where LVGL's timers stood at its start, so these scenes draw once the movement ends.
const SETTLE_MS: Record<string, number> = { "device-fails": 400, "device-works": 400, menu: 400 };
// A view's file stands in the folder of its group below views/, a game's slide "<id>/<slide>" in
// games/<id>/slides/, a template "templates/<name>" in templates/ and a game's template
// "<id>/templates/<name>" in games/<id>/templates/.
const viewPath = (name: string) => (viewFolders[name] ? `views/${viewFolders[name]}/${name}` : `views/${name}`);
const pathOf = (name: string) =>
  name.startsWith("templates/")
    ? name
    : name.includes("/templates/")
      ? `games/${name}`
      : name.includes("/")
        ? `games/${name.replace("/", "/slides/")}`
        : viewPath(name);
const file = (name: string) => readFileSync(resolve(`../../firmware/src/resources/${pathOf(name)}.yml`), "utf8").replace(/\r\n/g, "\n");

describe.runIf(built)("the host's layout files", () => {
  let m: Module;
  beforeAll(async () => {
    m = (await loadSimulator<Module>())!;
    expect(m.screenBegin()).toBe(true);
    m.screenAnimate(false);
  });

  // the toast's rows, and a time after which a failed device's toast has left
  const TOAST_ROWS = 50;
  const TOAST_GONE_MS = 5000;

  // Draws a scene and copies its pixels.
  const draw = (key: string) => {
    expect(m.screenScene(key), key).toBe(true);
    m.step(SETTLE_MS[key] ?? 2 * REFRESH_MS);
    return Uint8Array.from(m.screenPixels());
  };

  it("names the values a game's slide shows in braces, and none for a view", () => {
    expect(m.layoutValues("free-play/play")).toEqual([
      "score",
      "points",
      "score_1",
      "score_2",
      "score_3",
      "score_4",
      "turn",
      "turn_score",
    ]);
    expect(m.layoutValues("notice-view")).toEqual([]);
    expect(m.layoutValues("no-game/play")).toEqual([]);
  });

  it("names the transitions of a file and plays one on the view the scene shows", () => {
    m.layoutLoad("curtain-view", file("curtain-view"));
    expect(m.layoutTransitions("curtain-view")).toEqual(["close", "open"]);
    expect(m.layoutTransitions("notice-view")).toEqual([]);
    const closed = draw("curtain-closed");
    expect(m.layoutPlay("notice-view", "open")).toBe(false);
    expect(m.layoutPlay("curtain-view", "open")).toBe(true);
    m.step(400);
    expect(Uint8Array.from(m.screenPixels())).not.toEqual(closed);
    expect(m.layoutPlay("curtain-view", "close")).toBe(true);
    m.step(400);
    expect(Uint8Array.from(m.screenPixels())).toEqual(closed);
  });

  it("plays a toast's transition from where its file places it, also after the toast left", () => {
    m.layoutLoad("toast-view", file("toast-view"));
    // the rows of the toast, which drops in from above
    const top = () => Uint8Array.from(m.screenPixels()).slice(0, TOAST_ROWS * 320 * 2);
    draw("device-fails");
    m.step(TOAST_GONE_MS);
    const gone = top();
    expect(m.layoutPlay("toast-view", "drop")).toBe(true);
    m.step(400);
    expect(top()).not.toEqual(gone);
  });

  it("carries each file of the repository unchanged and reads it without a mistake", () => {
    expect(m.layoutNames()).toEqual(Object.keys(LAYOUT_SCENES));
    for (const name of m.layoutNames()) {
      expect(m.layoutText(name)).toBe(file(name));
      const read = m.layoutLoad(name, file(name));
      expect(read.problems.map(layoutProblemLine)).toEqual([]);
      expect(read.ok).toBe(true);
    }
  });

  it("builds the view of every scene of a file from that file", () => {
    for (const [name, scenes] of Object.entries(LAYOUT_SCENES)) {
      // A template builds inside the slides that take it, which give the boxes.
      if (name.startsWith("templates/")) continue;
      m.layoutLoad(name, file(name));
      for (const key of scenes) {
        draw(key);
        expect(m.layoutBoxes(name).length, `${name} in ${key}`).toBeGreaterThan(0);
      }
    }
  });

  it("draws each scene the firmware builds without a file, and no file's view in it", () => {
    const keys = m.screenScenes().map((s) => s.key);
    for (const key of CODE_SCENES) {
      expect(keys).toContain(key);
      expect(Object.values(LAYOUT_SCENES).flat()).not.toContain(key);
      draw(key);
      for (const name of m.layoutNames()) expect(m.layoutBoxes(name), `${name} in ${key}`).toEqual([]);
    }
  });

  it("builds a game's slide with the template its control names, and an edited template at once", () => {
    expect(m.layoutValues("templates/players")).toEqual(["score_1", "score_2", "score_3", "score_4", "turn", "turn_score"]);
    m.layoutLoad("templates/players", file("templates/players"));
    m.layoutLoad("free-play/play", file("free-play/play"));
    const before = draw("free-play-four");
    expect(m.layoutBoxes("free-play/play").length).toBeGreaterThan(10);
    const red = file("templates/players").replace("color: coal", "color: velvet");
    expect(m.layoutLoad("templates/players", red).ok).toBe(true);
    expect(draw("free-play-four")).not.toEqual(before);
    const read = m.layoutLoad("free-play/play", file("free-play/play").replace("players: {}", "players: {template: none}"));
    expect(read.problems.map((p) => p.text)).toEqual(["no template is called none"]);
    m.layoutLoad("templates/players", file("templates/players"));
    m.layoutLoad("free-play/play", file("free-play/play"));
    expect(draw("free-play-four")).toEqual(before);
  });

  it("draws an edited file at once and names each mistake with its line and column", () => {
    const lower = file("notice-view").replace("padding: [12, 10, 12, 12]", "padding: [12, 30, 12, 12]");
    m.layoutLoad("notice-view", file("notice-view"));
    const before = draw("restarted");
    expect(m.layoutLoad("notice-view", lower).ok).toBe(true);
    expect(draw("restarted")).not.toEqual(before);
    const broken = lower.replace("            title: NOTICE\n", "            title: NOTICE\n            wobble: 3\n");
    const read = m.layoutLoad("notice-view", broken);
    expect(read.ok).toBe(false);
    expect(read.problems.map(layoutProblemLine)).toEqual(["notice-view.yml:16:13: wobble: unknown key of a card"]);
    expect(m.layoutLoad("no-view", lower).ok).toBe(false);
    m.layoutLoad("notice-view", file("notice-view"));
    expect(draw("restarted")).toEqual(before);
  });

  it("gives the place of each widget a view built from its file, and none where the scene shows no such view", () => {
    m.layoutLoad("notice-view", file("notice-view"));
    draw("restarted");
    const boxes = m.layoutBoxes("notice-view");
    const card = boxes.find((b) => b.index === 2)!;
    // the card stands in the middle of the screen, and the sunburst background fills it
    expect(card.x + card.width / 2).toBeCloseTo(160, 0);
    expect(boxes.find((b) => b.index === 0)).toMatchObject({ x: 0, y: 0, width: 320, height: 240 });
    expect(boxes.every((b) => b.index < 96)).toBe(true);
    expect(m.layoutBoxes("warning-lights-view")).toEqual([]);
    // the notice over the warning lights gives the boxes of each file, and the tile a box for each
    // of the eleven tiles, three to a row, the last the second of the fourth row
    m.layoutLoad("warning-lights-view", file("warning-lights-view"));
    draw("failed-device");
    expect(m.layoutBoxes("notice-view").length).toBeGreaterThan(0);
    const tiles = m.layoutBoxes("warning-lights-view").filter((b) => b.index === 5);
    expect(tiles.length).toBe(11);
    expect(tiles[0]).toMatchObject({ x: 6, y: 46, width: 100, height: 44 });
    expect(tiles[2]).toMatchObject({ x: 214, y: 46 });
    expect(tiles[10]).toMatchObject({ x: 110, y: 190, width: 100, height: 44 });
    draw("games");
    expect(m.layoutBoxes("notice-view")).toEqual([]);
  });

  it("gives a schema that takes every file the firmware carries and refuses a host's widget in a slide", () => {
    const ajv = new Ajv2020({ allErrors: true, strict: false });
    const host = ajv.compile(m.layoutSchema("host"));
    const template = ajv.compile(m.layoutSchema("template"));
    for (const name of m.layoutNames()) {
      const check = name.startsWith("templates/") || name.includes("/templates/") ? template : host;
      expect(check(parse(file(name))), `${name}: ${JSON.stringify(check.errors)}`).toBe(true);
    }
    expect(host({ page: [{ card: { wobble: 3 } }] })).toBe(false);
    const slide = ajv.compile(m.layoutSchema("slide"));
    expect(slide({ page: [{ label: { text: "Score {score}", font: "display", size: 20, color: "gold" } }] })).toBe(true);
    // a size is one its font comes in, the standard font's where the widget names none
    expect(slide({ page: [{ label: { font: "mono", size: 20 } }] })).toBe(true);
    expect(slide({ page: [{ label: { font: "mono", size: 14 } }] })).toBe(false);
    expect(slide({ page: [{ label: { size: 16 } }] })).toBe(true);
    expect(slide({ page: [{ label: { size: 9 } }] })).toBe(false);
    expect(slide({ page: [{ label: { font: "archivo_black_20" } }] })).toBe(false);
    // a margin and a padding take one number, two or four
    expect(slide({ page: [{ rect: { margin: 4, padding: [4, 8] } }] })).toBe(true);
    expect(slide({ page: [{ rect: { margin: [1, 2, 3, 4] } }] })).toBe(true);
    expect(slide({ page: [{ rect: { margin: [1, 2, 3] } }] })).toBe(false);
    expect(slide({ page: [{ stack: { flow: "grid", columns: 2, children: [{ rect: { h_align: "stretch" } }] } }] })).toBe(true);
    expect(slide({ page: [{ sunburst_background: null }] })).toBe(false);
    expect(slide({ page: [{ button: { on_press: "go" } }] })).toBe(false);
    expect(slide({ page: [{ tile: { repeat: "tiles" } }] })).toBe(false);
    // a widget is one kind, which holds its keys or nothing, and a template holds one widget
    expect(slide({ page: [{ label: null }, { rect: {} }] })).toBe(true);
    expect(slide({ page: [{ label: {}, rect: {} }] })).toBe(false);
    expect(slide({ page: [{ type: "label" }] })).toBe(false);
    expect(slide({ widgets: [] })).toBe(false);
    expect(template({ template: { stack: { children: [{ label: { text: "{name}" } }] } } })).toBe(true);
    expect(template({ template: [{ label: {} }] })).toBe(false);
    expect(template({ page: [] })).toBe(false);
    // compiling the two schemas takes seconds while the other tests run
  }, 20_000);
});
