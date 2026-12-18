// The slides of the game the Rules tab edits in the Screens tab: their names and files, the slide a
// mode names, the values a slide starts with, and the firmware's loader reading them in WebAssembly
// for the scene game-slide, which builds the slide's widgets with those values.
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import { beforeAll, describe, expect, it } from "vitest";
import { sources } from "../src/sources";
import { lightsOptions, loadSimulator } from "../src/sim/lights";
import type { LayoutModule } from "../src/sim/layouts";
import type { ScreenModule } from "../src/sim/screen";
import { GAME_SLIDE_SCENE, readGameSlide, slideNameOf, slideOfMode, slidePathOf, slidesOf, startValues, type GameSlideModule } from "../src/ui/studio/tabs/screens/game-slides";
import { newGameFiles } from "../src/ui/studio/tabs/rules/recipes";
import { createWorkspace, workspace } from "../src/ui/studio/tabs/rules/workspace";
import { applyLayout, followFocus, isGameSlide, layoutName, layoutTexts, saved, type EditorModule } from "../src/ui/studio/tabs/screens/layouts";
import { scene } from "../src/ui/studio/tabs/screens/screen-state";
import { focus } from "../src/ui/studio/state";

type Module = LayoutModule & ScreenModule & GameSlideModule & { step(ms: number): void };

const COMET = "priority: 40\nslide: comet.yml\ntimeout: 20s\nhurry:\n  comet_value: {from: 90000, to: 10000, over: 20s}\non:\n  shot.scoop.hit: score += jackpot\n";
const SLIDE = "widgets:\n  - {type: label, text: COMET, font: display, size: 12, color: gold, h_align: center, y: 30}\n  - {type: label, name: value, text: '{jackpot}', size: 12, h_align: center, y: 90}\n";

// the starter with a mode comet that names its slide, and the variable the slide shows
function game(): Record<string, string> {
  const files = newGameFiles("Comet Run", { kind: "starter" });
  files["game.yml"] = files["game.yml"]!.replace("variables:\n", "variables:\n  jackpot: {value: 50000}\n  comet_value: 0\n");
  files["modes/comet.yml"] = COMET;
  files["slides/comet.yml"] = SLIDE;
  return files;
}

describe("a game's slides", () => {
  it("stand under the game's id and the file's name", () => {
    expect(slideNameOf("comet-run", "slides/comet.yml")).toBe("comet-run/comet");
    expect(slideNameOf("comet-run", "modes/comet.yml")).toBeNull();
    expect(slideNameOf("comet-run", "slides/old/comet.yml")).toBeNull();
    expect(slidePathOf("comet-run/comet")).toBe("slides/comet.yml");
    expect(Object.keys(slidesOf("comet-run", game()))).toEqual(["comet-run/comet"]);
  });

  it("are named by a mode's slide key", () => {
    expect(slideOfMode(COMET)).toBe("comet");
    expect(slideOfMode("priority: 10\n")).toBeNull();
    expect(slideOfMode("{broken")).toBeNull();
  });

  it("start with a variable's value, a hurry-up's from and a mode's timeout, and 0 otherwise", () => {
    const text = "widgets:\n  - {type: label, text: '{jackpot}'}\n  - {type: label, text: '{comet_value}'}\n  - {type: label, text: '{timer.comet}'}\n  - {type: label, text: '{unknown}'}\n";
    expect(startValues(game(), text)).toEqual({ jackpot: 50000, comet_value: 90000, "timer.comet": 20, unknown: 0 });
  });
});

describe("the Screens tab with the game the Rules tab edits", () => {
  it("lists its slides, opens the slide of the mode in focus with its start values, and writes an edit into the working copy", () => {
    const shown: string[] = [];
    const slides: [string, Record<string, number | string>][] = [];
    const module = {
      layoutNames: () => [],
      layoutLoad: () => ({ ok: true, problems: [] }),
      layoutBoxes: () => [],
      layoutValues: () => [],
      screenScene: (key: string) => (shown.push(key), true),
      setUp: () => true,
      checkGame: () => ({ title: "Comet Run", problems: [], rules: null }),
      layoutSlide: (name: string, values: Record<string, number | string>) => void slides.push([name, values]),
    } as unknown as EditorModule & GameSlideModule;
    createWorkspace("comet-run", game());
    expect(layoutTexts.value["comet-run/comet"]).toBe(SLIDE);
    expect(isGameSlide("comet-run/comet")).toBe(true);
    const stop = followFocus(module);
    focus.value = "comet";
    expect(layoutName.value).toBe("comet-run/comet");
    expect(scene.value).toBe(GAME_SLIDE_SCENE);
    expect(slides.at(-1)).toEqual(["comet-run/comet", { jackpot: 50000 }]);
    const edited = SLIDE.replace("COMET", "COMETS");
    applyLayout(module, "comet-run/comet", edited);
    expect(workspace.value!.files["slides/comet.yml"]).toBe(edited);
    expect(saved.value["comet-run/comet"]).not.toBe(edited);
    stop();
    focus.value = null;
    workspace.value = null;
    expect(layoutTexts.value["comet-run/comet"]).toBeUndefined();
  });
});

const wasm = resolve("src/wasm/simulator.wasm");
let built = false;
try {
  lightsOptions.wasmBinary = readFileSync(wasm);
  const probe = await loadSimulator<Partial<Module>>();
  built = typeof probe?.layoutSlide === "function";
} catch {
  built = false;
}

describe.runIf(built)("a game's slide in WebAssembly", () => {
  let m: Module;
  beforeAll(async () => {
    m = (await loadSimulator<Module>())!;
    expect(m.screenBegin()).toBe(true);
    m.screenAnimate(false);
  });

  it("builds every widget of the slide the loader read, with the values the game starts with", () => {
    const files = game();
    expect(readGameSlide(m, sources.configYml, "comet-run", files, "comet-run/comet")).toEqual([]);
    expect(m.screenScene(GAME_SLIDE_SCENE)).toBe(true);
    m.step(80);
    expect(m.layoutBoxes("comet-run/comet").map((b) => b.index)).toEqual([0, 1]);
  });

  it("names a mistake of the slide at its line, under the slide's name", () => {
    const files = { ...game(), "slides/comet.yml": "widgets:\n  - {type: label, wobble: 3}\n" };
    const problems = readGameSlide(m, sources.configYml, "comet-run", files, "comet-run/comet");
    expect(problems.length).toBeGreaterThan(0);
    expect(problems[0]).toMatchObject({ file: "comet-run/comet.yml", line: 2 });
  });
});
