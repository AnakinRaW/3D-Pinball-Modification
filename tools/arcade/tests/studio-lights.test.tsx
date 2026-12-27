// @vitest-environment jsdom
// The studio's Lights tab on the firmware's lamps and show player, built by "npm run wasm": the
// playground's targets, effects and stack, the shows opened from the file list with their timeline,
// the properties of a step, the text beside the timeline, Undo, Redo and Save, and the dev server's
// writer of the shows' files. The tests of the module are skipped where it is not built.
import { existsSync, mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import type { IncomingMessage, ServerResponse } from "node:http";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { Readable } from "node:stream";
import { EditorView } from "@codemirror/view";
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { writeShow } from "../server/light-files";
import { lightsOptions, loadLights } from "../src/sim/lights";
import { sources } from "../src/sources";
import { createState, loadModel, type State } from "../src/state";
import {
  LightsFiles,
  LightsSide,
  LightsStage,
  openLightsFile,
  studio,
  useStudioClock,
} from "../src/ui/studio/tabs/lights/Lights";
import { clearPlayground, tried } from "../src/ui/studio/tabs/lights/Playground";
import { showOf } from "../src/ui/studio/tabs/lights/show-edit";
import { foldedTracks, looping, openText, revertShows, runClock, savedShows, setShowText, showHeight, spreadTracks, textShown, textWidth, zoom, zoomFit } from "../src/ui/studio/tabs/lights/show-state";
import { rowsOf } from "../src/ui/studio/tabs/lights/Timeline";

// jsdom lays nothing out, so the text editor measures ranges without rectangles
Range.prototype.getClientRects ??= () => [] as unknown as DOMRectList;
Range.prototype.getBoundingClientRect ??= () => new DOMRect();

const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);
const built = (await loadLights()) !== null;

const model = loadModel(sources);
const attract = readFileSync(resolve("lights/attract.lights"), "utf8").replace(/\r\n/g, "\n");
let root: HTMLElement;
let state: State;

// the tab's three columns as tabs.tsx lays them out, with the clock the app runs
function Tab({ state }: { state: State }) {
  useStudioClock(model, state);
  return (
    <div class="features-view">
      <LightsFiles model={model} state={state} />
      <LightsStage model={model} state={state} />
      <div class="side">
        <LightsSide model={model} state={state} />
      </div>
    </div>
  );
}

// Expects a color within the steps a lamp of several LEDs rounds by.
function expectNear(seen: number[], wanted: number[]) {
  expect(Math.max(...seen.map((v, i) => Math.abs(v - wanted[i]!))), `${seen} is not ${wanted}`).toBeLessThan(4);
}

beforeEach(() => {
  root = document.createElement("div");
  document.body.appendChild(root);
  state = createState(model);
  state.view.value = "studio";
  act(() => render(<Tab state={state} />, root));
});

afterEach(() => {
  act(() => openLightsFile(null));
  render(null, root);
  root.remove();
  vi.unstubAllGlobals();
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
// presses the mouse on an element at x, moves it by dx and lets go
const drag = (el: Element | null, x: number, dx: number) =>
  act(() => {
    el!.dispatchEvent(new MouseEvent("mousedown", { bubbles: true, clientX: x }));
    window.dispatchEvent(new MouseEvent("mousemove", { clientX: x + dx }));
    window.dispatchEvent(new MouseEvent("mouseup", {}));
  });
const targets = () => $$(".targets .chip").map((c) => c.getAttribute("data-target"));
const glow = (id: string) => state.glow.value!.get(id);
const button = (text: string) => $$("button").find((b) => b.textContent === text)!;
const steps = () => showOf(openText()).steps;

// Every click renders the whole tab, which takes jsdom up to half a second on a busy computer.
const TAB_MS = 20_000;

const open = async () => {
  for (let i = 0; i < 100 && studio.status.value === "loading"; i++) await new Promise((r) => setTimeout(r, 10));
  await act(async () => {});
  act(() => {
    studio.running.value = false;
    revertShows();
    looping.value = true;
    textShown.value = false;
    zoom.value = 0.1;
    zoomFit.value = false;
    spreadTracks.value = [];
    foldedTracks.value = [];
    showHeight.value = 260;
    textWidth.value = 420;
    tried.value = null;
    studio.selection.value = [{ kind: "playfield" }];
    clearPlayground(studio.lights.value!);
  });
};
const advance = () => click(button("+10 ms"));
// starts steady light in a color on the targets
const set = (color: string) => {
  click($(`.swatch[data-color="${color}"]`));
  click($('[data-kind="set"]'));
};
const openShow = (name: string) => click($(`[data-file="${name}"]`));

describe.runIf(built)("the Lights tab's playground", () => {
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
    expect(glow("lamp-scoop")).toEqual([0, 0, 255]);
    expect($$(".layers li").map((l) => l.textContent)).toEqual([expect.stringContaining("· p2"), expect.stringContaining("· p1")]);
    const [top, bottom] = $$(".layers li");
    fire(bottom, "dragstart");
    fire(top, "drop");
    advance();
    expect(glow("lamp-scoop")).toEqual([255, 0, 0]);
    expect(studio.layers.value.map((l) => l.specs[0].priority)).toEqual([2, 1]);
  });

  it("takes a muted effect off the lamps and keeps its place", async () => {
    await open();
    set("#ff0000");
    set("#0000ff");
    click($('.layers li [data-action="mute"]'));
    advance();
    expect(glow("lamp-scoop")).toEqual([255, 0, 0]);
    expect(studio.layers.value.map((l) => l.muted)).toEqual([true, false]);
    click($('.layers li [data-action="mute"]'));
    advance();
    expect(glow("lamp-scoop")).toEqual([0, 0, 255]);
  });

  it("takes the playground's effects off the lamps while a show is open and puts them back afterwards", async () => {
    await open();
    set("#0000ff");
    advance();
    openShow("sync-demo");
    expect(glow("lamp-scoop")).toEqual([0, 0, 0]);
    expect($(".lights-timeline")).not.toBeNull();
    openShow("");
    expect($(".lights-timeline")).toBeNull();
    act(() => {
      studio.running.value = false;
    });
    advance();
    expect(glow("lamp-scoop")).toEqual([0, 0, 255]);
  });

  it("adds the effect tried last as a step to the show picked and opens the show on it", async () => {
    await open();
    expect(($('[data-action="add-as-step"]') as HTMLButtonElement).disabled).toBe(true);
    click($('.swatch[data-color="#ff0000"]'));
    click($('[data-kind="blink"]'));
    choose('[data-field="add-to"]', "sync-demo");
    click($('[data-action="add-as-step"]'));
    expect(studio.openShow.value).toBe("sync-demo");
    expect(studio.selectedStep.value).toBe(2);
    expect(openText().trimEnd().split("\n").pop()).toBe("  - {at: 0, track: 0, lamps: playfield, effect: blink, a: red, b: black, on: 300, off: 300, for: 1000}");
    expect(studio.showInfo.value!.ok).toBe(true);
  });

  it("calibrates the brightness of the playfield and of the ambient strips in white and in colors", async () => {
    await open();
    const m = studio.lights.value!;
    const spy = vi.spyOn(m, "setBrightness");
    const slide = (field: string, value: number) =>
      act(() => {
        const el = $(`[data-field="${field}-brightness"]`) as HTMLInputElement;
        el.value = String(value);
        el.dispatchEvent(new Event("input", { bubbles: true }));
      });
    const held = () => $('[data-testid="ambient-held"]')!.textContent;
    const coils = () => $('[data-testid="current-coils"]')!.textContent;
    // an effect of the playground leaves the lamps while the calibration shows
    click($('.swatch[data-color="#ff0000"]'));
    click($('[data-kind="set"]'));
    click($('[data-action="calibration"]'));
    expect(glow("lamp-scoop")).toEqual([255, 255, 255]);
    expect(coils()).toBe("2.17 A");
    // the adapter cannot carry both in white, and says what the ambient lights reach
    const white = m.ambientLimit();
    expect(white).toBeLessThan(255);
    expect(held()).toBe(`Held at ${Math.round((white / 255) * 100)} %`);
    // a single color draws less and reaches more
    click($('[data-area="ambient"] [data-color="#ff0000"]'));
    advance();
    expect(m.ambientLimit()).toBeGreaterThan(white);
    expect(held()).toBe("");
    slide("playfield", 0.5);
    slide("ambient", 0.2);
    expect(spy).toHaveBeenLastCalledWith(0.5, 0.2);
    advance();
    expect(glow("lamp-scoop")![0]).toBeLessThan(140);
    click($('[data-field="coils-pull"]'));
    expect(coils()).toBe("0 mA");
    click($('[data-field="coils-pull"]'));
    // the playground gets its effect and the full brightness back
    click($('[data-file=""]'));
    expect(spy).toHaveBeenLastCalledWith(1, 1);
    advance();
    expect(glow("lamp-scoop")).toEqual([255, 0, 0]);
    expect($('[data-action="add-as-step"]')).not.toBeNull();
    // the levels stand again as the calibration opens
    click($('[data-action="calibration"]'));
    expect(spy).toHaveBeenLastCalledWith(0.5, 0.2);
    slide("playfield", 1);
    slide("ambient", 1);
  });
}, TAB_MS);

describe.runIf(built)("the Lights tab's LED places", () => {
  const LEFT = "lights-perimeter-left";
  const RIGHT = "lights-perimeter-right";
  const anchors = (strip = LEFT) => [...state.places.value[strip].anchors].sort((a, b) => a[0] - b[0]);
  const openPlaces = async () => {
    await open();
    click($('[data-action="led-places"]'));
  };
  const typeInto = (sel: string, value: string) =>
    act(() => {
      const el = $(sel) as HTMLInputElement;
      el.value = value;
      el.dispatchEvent(new Event("change", { bubbles: true }));
    });

  it("keeps the playground's effect and its stack in the left panel, and its clock and the current in the right", async () => {
    await open();
    expect($(".lights-files .lights-effect")).not.toBeNull();
    expect($(".lights-files .layers")).not.toBeNull();
    expect($(".lights-side .lights-effect")).toBeNull();
    expect($(".lights-side .pace")).not.toBeNull();
    expect($(".lights-side .lights-adapter")).not.toBeNull();
  });

  it("lists a strip's anchors, marks every LED it shows on the machine, and switches the strip", async () => {
    await openPlaces();
    expect($$("[data-anchor]").length).toBe(anchors().length);
    const left = model.pf.items.get(LEFT) as { leds: { hidden: boolean }[] };
    expect(state.placeMarks.value!.leds.length).toBe(left.leds.filter((l) => !l.hidden).length);
    expect(state.placeMarks.value!.anchors.length).toBe(anchors().length);
    click($(`[data-strip="${RIGHT}"]`));
    expect($$("[data-anchor]").length).toBe(anchors(RIGHT).length);
    // Done goes back to the playground and takes the marks off the machine
    click($('[data-action="close-places"]'));
    expect(state.placeMarks.value).toBeNull();
    expect($(".lights-files .lights-effect")).not.toBeNull();
  });

  it("moves the picked anchor to a click on the machine, takes the move back with Undo, and marks the places changed", async () => {
    await openPlaces();
    click($('[data-anchor="1"]'));
    const led = anchors()[1][0];
    act(() => void (state.pointed.value = [12.34, 300.06]));
    expect(anchors()[1]).toEqual([led, 12.3, 300.1]);
    expect(state.placeMarks.value!.picked).toBe(1);
    expect(($('[data-action="save"]') as HTMLButtonElement).disabled).toBe(false);

    click($('[data-action="undo"]'));
    expect(anchors()).toEqual(model.places[LEFT].anchors);
    click($('[data-action="redo"]'));
    expect(anchors()[1]).toEqual([led, 12.3, 300.1]);
    click($('[data-action="close-places"]'));
    expect($('[data-action="led-places"]')!.textContent).toContain("•");
  });

  it("keeps an anchor's LED between its neighbors', adds an anchor halfway and deletes the picked one", async () => {
    await openPlaces();
    click($('[data-anchor="0"]'));
    const [first, second] = anchors();
    typeInto('[data-field="anchor-led"]', "500");
    expect(anchors()[0][0]).toBe(second[0] - 1);
    typeInto('[data-field="anchor-led"]', String(first[0]));
    typeInto('[data-field="anchor-x"]', "50.04");
    expect(anchors()[0]).toEqual([first[0], 50, first[2]]);
    const count = anchors().length;
    click($('[data-action="add-anchor"]'));
    expect(anchors().length).toBe(count + 1);
    expect(anchors()[1][0]).toBe(Math.round((first[0] + second[0]) / 2));
    click($('[data-action="delete-anchor"]'));
    expect(anchors().length).toBe(count);
  });

  it("hides the LEDs of a stretch added, and puts the drawing's places back with Reset", async () => {
    await openPlaces();
    const shown = state.placeMarks.value!.leds.length;
    click($('[data-action="add-hidden"]'));
    const runs = $$("[data-hidden]");
    typeInto(`[data-hidden="${runs.length - 1}"] [data-field="hidden-count"]`, "5");
    expect(state.placeMarks.value!.leds.length).toBe(shown - 5);
    click($('[data-action="reset"]'));
    expect(state.placeMarks.value!.leds.length).toBe(shown);
  });
}, TAB_MS);

describe.runIf(built)("a show in the Lights tab", () => {
  it("lists the playground and the shows, and the open show's tracks with their steps", async () => {
    await open();
    expect($$("[data-file]").map((b) => b.textContent)).toEqual(["Playground", "attract.lights", "sync-demo.lights"]);
    openShow("attract");
    expect($$(".lights-tracks > li").map((l) => l.getAttribute("data-track"))).toEqual(["3", "2", "1", "0"]);
    expect($$('.lights-tracks > li[data-track="0"] [data-step]').length).toBe(3);
    expect($$(".lights-bar-step").length).toBe(25);
    expect($('.lights-bar-step[data-step="0"]')!.classList.contains("open")).toBe(true);
    expect($('.lights-bar-step[data-step="3"]')!.classList.contains("open")).toBe(false);
    expect($('[data-testid="show-summary"]')!.textContent).toBe("attract · 3 tracks · 26 effects");
    // a show without a mistake lists none
    expect($('[data-testid="show-problems"]')).toBeNull();
    expect($$("h3").map((h) => h.textContent)).not.toContain("Problems");
  });

  it("moves a step by dragging its bar, keeps the step after it at its time, and takes the drag back with Undo", async () => {
    await open();
    openShow("attract");
    drag($('.lights-bar-step[data-step="3"]'), 50, 50);
    expect(studio.selectedStep.value).toBe(3);
    expect(steps()[3].atMs).toBe(1000);
    expect(steps()[4].atMs).toBe(620);
    const changed = openText()
      .split("\n")
      .filter((line, i) => line !== attract.split("\n")[i]);
    expect(changed).toEqual([
      "  - {at: 1000, track: 1, lamps: star_100, effect: set, a: amber, for: 2900}",
      "  - {at: 620, track: 1, lamps: star_200, effect: set, a: amber, for: 2780}",
    ]);
    click($('[data-action="undo"]'));
    expect(openText()).toBe(attract);
    click($('[data-action="redo"]'));
    expect(steps()[3].atMs).toBe(1000);
  });

  it("names each track in its head and spreads one track or every track, zooming with the buttons and with Ctrl and the wheel", async () => {
    await open();
    openShow("attract");
    expect($$(".lights-track-head span").map((h) => h.textContent)).toEqual(["Track 3", "Track 2", "Track 1", "Track 0"]);
    const track = (t: number) => $(`.lights-track[data-track="${t}"]`) as HTMLElement;
    const tops = (t: number) => $$(`.lights-track[data-track="${t}"] .lights-bar-step`).map((b) => (b as HTMLElement).style.top);
    expect(track(0).style.height).toBe("24px");
    expect(new Set(tops(0))).toEqual(new Set(["3px"]));
    // the head of track 0 spreads track 0 alone
    click($('[data-spread="0"]'));
    expect($('[data-spread="0"]')!.getAttribute("aria-pressed")).toBe("true");
    expect(new Set(tops(0)).size).toBeGreaterThan(1);
    expect(track(0).style.height).toBe(`${24 * new Set(tops(0)).size}px`);
    expect(new Set(tops(1))).toEqual(new Set(["3px"]));
    expect($('[data-action="spread"]')!.getAttribute("aria-pressed")).toBe("false");
    // Spread in the bar spreads every track, and again folds every track
    click($('[data-action="spread"]'));
    expect($('[data-action="spread"]')!.getAttribute("aria-pressed")).toBe("true");
    expect(new Set(tops(1)).size).toBeGreaterThan(1);
    click($('[data-action="spread"]'));
    expect(new Set(tops(0))).toEqual(new Set(["3px"]));
    click($('[data-spread="0"]'));
    click($('[data-spread="0"]'));
    expect(new Set(tops(0))).toEqual(new Set(["3px"]));
    expect($$(".lights-bar-step").length).toBe(25);
    click($('.lights-bar [data-action="zoom-in"]'));
    expect(zoom.value).toBe(0.2);
    click($('.lights-bar [data-action="zoom-out"]'));
    click($('.lights-bar [data-action="zoom-out"]'));
    expect(zoom.value).toBe(0.05);
    const wheel = (ctrlKey: boolean) =>
      act(() => {
        $('[data-testid="timeline"]')!.dispatchEvent(new WheelEvent("wheel", { bubbles: true, cancelable: true, ctrlKey, deltaY: -100 }));
      });
    wheel(true);
    expect(zoom.value).toBeCloseTo(0.0625);
    // the wheel without Ctrl scrolls and leaves the zoom
    wheel(false);
    expect(zoom.value).toBeCloseTo(0.0625);
  });

  it("fills the timeline's width with the show until a zoom sets the scale, and Fit fills it again", async () => {
    await open();
    act(() => {
      zoomFit.value = true;
    });
    // 92 px of heads and 9 px on the right leave 1000 px for the show's 8 s
    vi.spyOn(HTMLElement.prototype, "clientWidth", "get").mockReturnValue(1101);
    openShow("attract");
    const left = () => ($('.lights-bar-step[data-step="3"]') as HTMLElement).style.left;
    expect(left()).toBe("62.5px");
    expect($('[data-action="fit"]')!.getAttribute("aria-pressed")).toBe("true");
    click($('.lights-bar [data-action="zoom-in"]'));
    expect(zoomFit.value).toBe(false);
    expect(left()).toBe("125px");
    click($('[data-action="fit"]'));
    expect(left()).toBe("62.5px");
    vi.restoreAllMocks();
  });

  it("folds the steps of a track away in the left panel and opens them again", async () => {
    await open();
    openShow("attract");
    const list = () => $('.lights-tracks > li[data-track="1"] ul') as HTMLElement;
    expect(list().hidden).toBe(false);
    click($('.lights-tracks [data-fold="1"]'));
    expect(list().hidden).toBe(true);
    expect($('.lights-tracks [data-fold="1"]')!.getAttribute("aria-expanded")).toBe("false");
    expect(($('.lights-tracks > li[data-track="0"] ul') as HTMLElement).hidden).toBe(false);
    click($('.lights-tracks [data-fold="1"]'));
    expect(list().hidden).toBe(false);
  });

  it("gives the show the height the grip between it and the machine is dragged to", async () => {
    await open();
    openShow("attract");
    const stage = $(".lights-stage")!;
    vi.spyOn(stage, "getBoundingClientRect").mockReturnValue({ top: 0, bottom: 800, height: 800 } as DOMRect);
    const grip = (y: number) =>
      act(() => {
        $('[data-testid="show-grip"]')!.dispatchEvent(new MouseEvent("mousedown", { bubbles: true, clientY: 540 }));
        window.dispatchEvent(new MouseEvent("mousemove", { clientY: y }));
        window.dispatchEvent(new MouseEvent("mouseup", {}));
      });
    grip(400);
    expect(($(".lights-show") as HTMLElement).style.height).toBe("400px");
    // the machine keeps 160 px above the show, and the show keeps 120 px
    grip(10);
    expect(showHeight.value).toBe(640);
    grip(790);
    expect(showHeight.value).toBe(120);
  });

  it("gives the show's text the width the line between it and the timeline is dragged to", async () => {
    await open();
    openShow("attract");
    expect($('[data-testid="text-grip"]')).toBeNull();
    click($('[data-action="show-text"]'));
    const work = $(".lights-work") as HTMLElement;
    expect(work.style.gridTemplateColumns).toBe("minmax(0, 1fr) 6px 420px");
    vi.spyOn(work, "getBoundingClientRect").mockReturnValue({ left: 0, right: 1000, width: 1000 } as DOMRect);
    const grip = (x: number) =>
      act(() => {
        $('[data-testid="text-grip"]')!.dispatchEvent(new MouseEvent("mousedown", { bubbles: true, clientX: 580 }));
        window.dispatchEvent(new MouseEvent("mousemove", { clientX: x }));
        window.dispatchEvent(new MouseEvent("mouseup", {}));
      });
    grip(400);
    expect(work.style.gridTemplateColumns).toBe("minmax(0, 1fr) 6px 600px");
    // the timeline keeps 200 px beside the text, and the text keeps 240 px
    grip(50);
    expect(textWidth.value).toBe(800);
    grip(990);
    expect(textWidth.value).toBe(240);
  });

  it("takes Undo and Redo of a show from Ctrl+Z and Ctrl+Y", async () => {
    await open();
    openShow("attract");
    drag($('.lights-bar-step[data-step="3"]'), 50, 50);
    const key = (init: KeyboardEventInit) =>
      act(() => {
        document.body.dispatchEvent(new KeyboardEvent("keydown", { bubbles: true, cancelable: true, ctrlKey: true, ...init }));
      });
    key({ key: "z" });
    expect(openText()).toBe(attract);
    key({ key: "y" });
    expect(steps()[3].atMs).toBe(1000);
    key({ key: "z" });
    key({ key: "z", shiftKey: true });
    shift(false);
    expect(steps()[3].atMs).toBe(1000);
  });

  it("moves a step's start by dragging the bar's left end and keeps its end", async () => {
    await open();
    openShow("attract");
    drag($('.lights-bar-start[data-start="3"]'), 50, 10);
    expect([steps()[3].atMs, steps()[3].forMs]).toEqual([600, 2800]);
    // the start stays 10 ms before the end
    drag($('.lights-bar-start[data-start="3"]'), 60, 400);
    expect([steps()[3].atMs, steps()[3].forMs]).toEqual([3390, 10]);
    // an open step keeps lasting until the round ends
    const open0 = steps()[0];
    drag($('.lights-bar-start[data-start="0"]'), 0, 20);
    expect([steps()[0].atMs, steps()[0].forMs]).toEqual([open0.atMs + 200, null]);
  });

  it("shows the effect, its targets, its colors and its length on a bar", async () => {
    await open();
    openShow("attract");
    const bar = $('.lights-bar-step[data-step="3"]') as HTMLElement;
    expect(bar.querySelector("b")!.textContent).toBe("set");
    expect(bar.querySelector(".lights-bar-label")!.textContent).toContain("star_100");
    expect((bar.querySelector('[data-paint="a"]') as HTMLElement).style.background).toBe("rgb(255, 120, 0)");
    expect(bar.querySelector(".lights-bar-time")!.textContent).toBe("2.90 s");
    expect(bar.title).toBe("set star_100 · amber · at 0.50 s, for 2.90 s");
    expect($('.lights-bar-step[data-step="0"] .lights-bar-time')!.textContent).toBe("until the end");
  });

  it("changes a step's length by dragging the bar's right end", async () => {
    await open();
    openShow("attract");
    drag($('.lights-bar-end[data-end="3"]'), 340, 10);
    expect(steps()[3].forMs).toBe(3000);
    drag($('.lights-bar-end[data-end="0"]'), 800, -300);
    expect(steps()[0].forMs).toBe(5000);
  });

  it("shows the show at the playhead's time, dragged along the ruler", async () => {
    await open();
    openShow("attract");
    drag($('[data-testid="ruler"]'), 70, 0);
    expect(studio.playhead.value).toBe(700);
    expectNear(glow("lamp-star-200")!, [255, 120, 0]);
    expect(glow("lamp-star-300")).not.toEqual([255, 120, 0]);
    drag($('[data-testid="ruler"]'), 70, -60);
    expect(studio.playhead.value).toBe(100);
    expect(glow("lamp-star-200")).not.toEqual([255, 120, 0]);
  });

  it("puts the playhead where a press between the bars lands and drags it, as a drag of the playhead does", async () => {
    await open();
    openShow("attract");
    drag($('.lights-lane[data-lane="2"]'), 120, 30);
    expect(studio.playhead.value).toBe(1500);
    // a press on a bar picks the step and leaves the playhead
    drag($('.lights-bar-step[data-step="3"]'), 60, 0);
    expect(studio.playhead.value).toBe(1500);
    drag($('[data-testid="playhead-line"]'), 300, -50);
    expect(studio.playhead.value).toBe(1000);
  });

  it("takes the show off the lamps while another tab shows and puts it back at the playhead", async () => {
    await open();
    openShow("attract");
    drag($('[data-testid="ruler"]'), 70, 0);
    act(() => render(<p />, root));
    expect(studio.running.value).toBe(true);
    expect(studio.lights.value!.showPlaying()).toBe(false);
    act(() => runClock(500));
    expect(studio.playhead.value).toBe(700);
    act(() => render(<Tab state={state} />, root));
    expect(studio.running.value).toBe(false);
    expect(studio.playhead.value).toBe(700);
    expectNear(glow("lamp-star-200")!, [255, 120, 0]);
  });

  it("starts the show again at its end while Loop is on, and stops it there otherwise", async () => {
    await open();
    openShow("sync-demo");
    expect(studio.playhead.value).toBe(10);
    click($('[data-action="play"]'));
    expect(studio.running.value).toBe(true);
    act(() => runClock(1500));
    expect(studio.playhead.value).toBe(510);
    click($('[data-action="loop"]'));
    expect(looping.value).toBe(false);
    act(() => runClock(1500));
    expect(studio.running.value).toBe(false);
    expect(studio.playhead.value).toBe(1000);
    click($('[data-action="play"]'));
    expect(studio.playhead.value).toBe(10);
    act(() => {
      studio.running.value = false;
    });
  });

  it("adds a step to the track picked at the playhead", async () => {
    await open();
    openShow("attract");
    click(button("Track 2"));
    drag($('[data-testid="ruler"]'), 100, 0);
    click($('[data-action="add-step"]'));
    expect(studio.selectedStep.value).toBe(25);
    expect(openText().trimEnd().split("\n").pop()).toBe("  - {at: 1000, track: 2, lamps: playfield, effect: set, a: white, for: 1000}");
    expect(studio.showInfo.value!.effects).toBe(27);
  });

  it("edits the picked step's effect, paint and times in place", async () => {
    await open();
    openShow("attract");
    click($('.lights-tracks [data-step="3"]'));
    expect($(".lights-step")!.getAttribute("data-step")).toBe("3");
    choose('.lights-step [data-key="effect"]', "blink");
    expect(openText().split("\n")[12]).toBe("  - {at: 500, track: 1, lamps: star_100, effect: blink, a: amber, for: 2900, on: 100, off: 100}");
    choose('.lights-step [data-key="a"]', "red");
    act(() => {
      const el = $('.lights-step [data-key="on"]') as HTMLInputElement;
      el.value = "250";
      el.dispatchEvent(new Event("change", { bubbles: true }));
    });
    expect(openText().split("\n")[12]).toBe("  - {at: 500, track: 1, lamps: star_100, effect: blink, a: red, for: 2900, on: 250, off: 100}");
    expect(studio.showInfo.value!.ok).toBe(true);
  });

  it("sets the picked step's targets by a click on a lamp or a strip of the machine, and adds a lamp with Shift held", async () => {
    await open();
    openShow("attract");
    click($('.lights-tracks [data-step="3"]'));
    click($('svg.drawing [id="lamp-scoop"]'));
    expect(steps()[3].lamps).toEqual(["scoop"]);
    shift(true);
    click($('svg.drawing [id="lamp-drain"]'));
    shift(false);
    expect(steps()[3].lamps).toEqual(["scoop", "drain"]);
    expect(openText().split("\n")[12]).toBe("  - {at: 500, track: 1, lamps: [scoop, drain], effect: set, a: amber, for: 2900}");
    act(() => {
      state.picked.value = model.pf.items.get("lights-ceiling") ?? null;
    });
    expect(openText().split("\n")[12]).toBe("  - {at: 500, track: 1, strip: ceiling, effect: set, a: amber, for: 2900}");
  });

  it("names the player's mistakes with file, line and column", async () => {
    await open();
    openShow("attract");
    act(() => setShowText("attract", attract.replace("lamps: star_100", "lamps: nowhere"), "edit"));
    expect($$('[data-testid="show-problems"] li').map((l) => l.textContent)).toEqual(['attract.lights:13:25: lamp "nowhere" unknown']);
    expect(studio.showInfo.value!.ok).toBe(false);
  });

  it("shows the text beside the timeline, and both edit the same file", async () => {
    await open();
    openShow("attract");
    click($('[data-action="show-text"]'));
    const view = EditorView.findFromDOM($('[data-editor="lights"]') as HTMLElement)!;
    expect(view.state.doc.toString()).toBe(attract);
    drag($('.lights-bar-step[data-step="3"]'), 50, 10);
    expect(view.state.doc.toString()).toBe(openText());
    expect(steps()[3].atMs).toBe(600);
    act(() => {
      const at = view.state.doc.toString().indexOf("lamps: star_200") + "lamps: ".length;
      view.dispatch({ changes: { from: at, to: at + "star_200".length, insert: "drain" } });
    });
    expect(steps()[4].lamps).toEqual(["drain"]);
    expect(openText().split("\n")[1]).toBe(attract.split("\n")[1]);
    click($('[data-action="undo"]'));
    expect(steps()[4].lamps).toEqual(["star_200"]);
    expect(view.state.doc.toString()).toBe(openText());
  });

  it("writes the open show through the dev server and marks it saved", async () => {
    await open();
    const posted = vi.fn(async () => ({ ok: true, text: async () => "attract.lights written" }));
    vi.stubGlobal("fetch", posted);
    openShow("attract");
    expect(($('[data-action="save"]') as HTMLButtonElement).disabled).toBe(true);
    drag($('.lights-bar-step[data-step="3"]'), 50, 10);
    expect(($('[data-action="save"]') as HTMLButtonElement).disabled).toBe(false);
    click($('[data-action="save"]'));
    await act(() => new Promise((r) => setTimeout(r, 0)));
    expect(posted).toHaveBeenCalledWith("/lights/attract", { method: "POST", body: openText() });
    expect(savedShows.value.attract).toBe(openText());
    expect(($('[data-action="save"]') as HTMLButtonElement).disabled).toBe(true);
  });
}, TAB_MS);

if (!built) it.skip("the Lights tab needs npm run wasm", () => {});

describe("the dev server's writer of the shows' files", () => {
  const post = (folder: string, url: string, body: string, method = "POST") =>
    new Promise<{ status: number; text: string; handled: boolean }>((done) => {
      const request = Object.assign(Readable.from([Buffer.from(body)]), { url, method }) as unknown as IncomingMessage;
      let status = 200;
      const response = {
        set statusCode(s: number) {
          status = s;
        },
        setHeader: () => undefined,
        end: (text: string) => done({ status, text, handled: true }),
      } as unknown as ServerResponse;
      if (!writeShow(folder, request, response)) done({ status: 0, text: "", handled: false });
    });

  it("writes a file that stands there with the line ends it has, refuses any other, and leaves a read to the page", async () => {
    const folder = mkdtempSync(join(tmpdir(), "lights-"));
    writeFileSync(join(folder, "attract.lights"), "name: attract\r\nsteps:\r\n");
    const written = await post(folder, "/lights/attract", "name: attract\nloop: false\n");
    expect(written.status).toBe(200);
    expect(readFileSync(join(folder, "attract.lights"), "utf8")).toBe("name: attract\r\nloop: false\r\n");
    expect((await post(folder, "/lights/new-show", "steps: []")).status).toBe(404);
    expect((await post(folder, "/lights/..%2Fsecret", "x")).status).toBe(404);
    expect((await post(folder, "/lights/attract.lights?raw", "", "GET")).handled).toBe(false);
    expect((await post(folder, "/teensy", "")).handled).toBe(false);
  });
});

describe("the rows of a track", () => {
  const step = (index: number, atMs: number, forMs: number | null) => ({ index, atMs, forMs }) as Parameters<typeof rowsOf>[0][number];
  it("puts a step into the first row free at its start, and an open step until the round's end", () => {
    const { row, rows } = rowsOf([step(0, 0, 1000), step(1, 500, 1000), step(2, 1000, 200), step(3, 1600, null), step(4, 2000, 100)], 3000);
    expect([...row.entries()]).toEqual([[0, 0], [1, 1], [2, 0], [3, 0], [4, 1]]);
    expect(rows).toBe(2);
    expect(rowsOf([], 3000).rows).toBe(1);
  });
});
