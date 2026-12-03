// @vitest-environment jsdom
// The studio's Lights tab on the firmware's lamps, built by "npm run wasm": the targets picked by
// name or by a click in the drawing, an effect started with one click, and the stack of running
// effects reordered and muted. Skipped where the module is not built.
import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it } from "vitest";
import { App } from "../src/app";
import { lightsOptions, loadLights } from "../src/sim/lights";
import { sources } from "../src/sources";
import { createState, loadModel, type State } from "../src/state";
import { studio } from "../src/ui/studio/tabs/lights/Lights";
import { tab as studioTab } from "../src/ui/studio/state";

const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);
const built = (await loadLights()) !== null;

const model = loadModel(sources);
let root: HTMLElement;
let state: State;

beforeEach(() => {
  root = document.createElement("div");
  document.body.appendChild(root);
  state = createState(model);
  act(() => render(<App model={model} state={state} />, root));
});

afterEach(() => {
  render(null, root);
  root.remove();
  studioTab.value = "lights";
});

const $ = (sel: string) => root.querySelector(sel);
const $$ = (sel: string) => [...root.querySelectorAll(sel)];
const fire = (el: Element | null, type: string) =>
  act(() => {
    el!.dispatchEvent(type === "click" ? new MouseEvent(type, { bubbles: true }) : new Event(type, { bubbles: true }));
  });
const click = (el: Element | null) => fire(el, "click");
const shift = (down: boolean) =>
  act(() => {
    window.dispatchEvent(new KeyboardEvent(down ? "keydown" : "keyup", { key: "Shift", shiftKey: down }));
  });
const choose = (sel: string, value: string) =>
  act(() => {
    const el = $(sel) as HTMLSelectElement;
    el.value = value;
    el.dispatchEvent(new Event("change", { bubbles: true }));
  });
const targets = () => $$(".targets .chip").map((c) => c.getAttribute("data-target"));
const scoop = () => state.glow.value!.get("lamp-scoop");

const open = async () => {
  click($('[data-view="studio"]'));
  for (let i = 0; i < 100 && studio.status.value === "loading"; i++) await new Promise((r) => setTimeout(r, 10));
  await act(async () => {});
  studio.running.value = false;
  studio.selection.value = [{ kind: "playfield" }];
  click($$(".actions button").find((b) => b.textContent === "Clear")!);
};
const advance = () => click($$(".pace button").find((b) => b.textContent === "+10 ms")!);
// starts steady light in a color on the targets
const set = (color: string) => {
  click($(`.swatch[data-color="${color}"]`));
  click($('[data-kind="set"]'));
};

describe.runIf(built)("the Lights tab", () => {
  it("takes a click in the drawing as the target, and adds a click with Shift held", async () => {
    await open();
    click($('svg.drawing [id="lamp-scoop"]'));
    expect(targets()).toEqual(["lamp:scoop"]);
    shift(true);
    click($('svg.drawing [id="lamp-drain"]'));
    shift(false);
    expect(targets()).toEqual(["lamp:scoop", "lamp:drain"]);
    click($('svg.drawing [id="lamp-target-left"]'));
    expect(targets()).toEqual(["lamp:target_left"]);
  });

  it("adds a named group, a lamp and a strip by name, and removes a target by its chip", async () => {
    await open();
    choose('[data-field="target"]', "group:stars");
    choose('[data-field="target"]', "lamp:scoop");
    choose('[data-field="target"]', "strip:ceiling");
    choose('[data-field="target"]', "group:stars");
    expect(targets()).toEqual(["playfield", "group:stars", "lamp:scoop", "strip:ceiling"]);
    click($('.chip[data-target="playfield"] .close'));
    expect(targets()).toEqual(["group:stars", "lamp:scoop", "strip:ceiling"]);
    click($('[data-kind="blink"]'));
    expect(studio.layers.value[0].label).toBe("Blink · stars, scoop, Ceiling");
    expect(studio.layers.value[0].specs.map((s) => s.target)).toEqual(["group", "playfield", "ceiling"]);
  });

  it("starts nothing without a target", async () => {
    await open();
    click($('.chip[data-target="playfield"] .close'));
    expect(($('[data-kind="set"]') as HTMLButtonElement).disabled).toBe(true);
  });

  it("puts a new effect on top and gives a dragged effect the priority of its new place", async () => {
    await open();
    set("#ff0000");
    set("#0000ff");
    advance();
    expect(scoop()).toEqual([0, 0, 255]);
    expect($$(".layers li").map((l) => l.textContent)).toEqual([
      expect.stringContaining("· p2"),
      expect.stringContaining("· p1"),
    ]);
    const [top, bottom] = $$(".layers li");
    fire(bottom, "dragstart");
    fire(top, "drop");
    advance();
    expect(scoop()).toEqual([255, 0, 0]);
    expect(studio.layers.value.map((l) => l.specs[0].priority)).toEqual([2, 1]);
  });

  it("takes a muted effect off the lamps and keeps its place", async () => {
    await open();
    set("#ff0000");
    set("#0000ff");
    click($('.layers li [data-action="mute"]'));
    advance();
    expect(scoop()).toEqual([255, 0, 0]);
    expect(studio.layers.value.map((l) => l.muted)).toEqual([true, false]);
    click($('.layers li [data-action="mute"]'));
    advance();
    expect(scoop()).toEqual([0, 0, 255]);
  });
});

if (!built) it.skip("the Lights tab needs npm run wasm", () => {});
