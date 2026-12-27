// @vitest-environment jsdom
// The Machine view's Lamps page: the wires on the drawing, the lamps wired by clicks, the picked
// lamp's keys, the chains and the groups, a strip's count and gaps, the text it shares with the page
// config.yml, the config on the card and in the repository, and the picked lamp or strip lit on the
// machine.
import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { CardLink } from "../src/link/card-link";
import type { TeensyPort } from "../src/link/web-serial";
import { wiringOf } from "../src/model/lamp-wiring";
import { lightsOptions } from "../src/sim/lights";
import { sources } from "../src/sources";
import { loadModel } from "../src/state";
import { config, setText } from "../src/ui/machine/config-text";
import { addLine, connection, port } from "../src/ui/machine/connection";
import { live } from "../src/ui/machine/live-lights";
import { MachineView, open } from "../src/ui/machine/Machine";
import { openAs, pickedLamp, wireByClick } from "../src/ui/machine/pages/Lamps/wiring-state";
import { bytes, FakeProgram, text } from "./fake-program";
import lampsConfig from "./lamps-config.yml?raw";

const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);

const model = loadModel(sources);
const defaults = model.hw.configText.replace(/\r\n/g, "\n");
const repo = lampsConfig.replace(/\r\n/g, "\n");
const wiring = wiringOf(repo);
// the LEDs of the chains A to F
const LEDS = [..."ABCDEF"].map((c) => wiring.counts[Object.keys(wiring.chains).find((g) => wiring.chains[g] === c)!]!);
let root: HTMLElement;

const $ = (sel: string) => root.querySelector(sel);
const $$ = (sel: string) => [...root.querySelectorAll(sel)];
const click = (el: Element | null) => act(async () => void el!.dispatchEvent(new MouseEvent("click", { bubbles: true })));
const onDrawing = (id: string) => click($(`[id="${id}"]`));
const wire = () => $$(".lamps-wire [data-lamp]").map((e) => e.getAttribute("data-lamp"));
const number = (lamp: string) => $(`[data-wired="${lamp}"]`)?.textContent;
const disabled = (action: string) => ($(`[data-action="${action}"]`) as HTMLButtonElement).disabled;
const type = (field: string, value: string) =>
  act(async () => {
    const el = $(`[data-field="${field}"]`) as HTMLInputElement;
    el.value = value;
    el.dispatchEvent(new Event(field === "lamp-count" ? "input" : "change", { bubbles: true }));
  });
const undoAll = async () => {
  for (let i = 0; i < 50 && !disabled("undo"); i++) await click($('[data-action="undo"]'));
};
const page = async (key: string, sel: string) => {
  await act(async () => void (open.value = key));
  await vi.waitFor(() => expect($(sel)).not.toBeNull(), 10000);
};

beforeEach(async () => {
  root = document.createElement("div");
  document.body.appendChild(root);
  open.value = "lamps";
  setText(repo);
  await act(async () => render(<MachineView model={model} />, root));
  await vi.waitFor(() => expect($("[data-page=lamps]")).not.toBeNull(), 10000);
});

afterEach(async () => {
  await act(async () => render(null, root));
  root.remove();
  openAs("playfield_lower");
  pickedLamp.value = null;
  wireByClick.value = false;
  connection.value = null;
  port.value = null;
  setText("");
  open.value = "devices";
});

describe("the Lamps page", () => {
  it("shows each section's wire on the drawing with its LEDs, and picks the lamp clicked", async () => {
    expect(wire().slice(0, 3)).toEqual(["star_1000", "star_100", "star_800"]);
    expect(number("star_100")).toBe("1");
    expect(number("target_left")).toBe("5–6");
    expect($$("[data-wire]").map((e) => e.getAttribute("data-wire")).sort()).toEqual(["playfield_lower", "playfield_middle", "playfield_upper"]);
    expect($$(".lamp-numbers")).toEqual([]);
    await onDrawing("score-300-star");
    expect($(".lamps-side h3")!.textContent).toBe("star_300");
    expect($('[data-group="stars"]')!.className).toBe("chip on");
  });

  it("wires the lamps in the order they are clicked, and takes each step back", async () => {
    await click($('[data-list="playfield_middle"]'));
    await click($('[data-action="wire"]'));
    for (const id of ["diffuser-scoop", "arrow-right", "diffuser-target-right"]) await onDrawing(id);
    expect(wire()).toEqual(["arrow_left_outer", "arrow_left_inner", "arrow_center", "target_left", "scoop", "arrow_right", "target_right"]);
    expect(number("target_left")).toBe("3–4");
    expect(number("target_right")).toBe("7–8");
    // a lamp of another section comes along with a click
    await onDrawing("insert-1");
    expect(number("insert_1")).toBe("9");
    expect(number("insert_2")).toBe("3");
    await click($('[data-action="wire"]'));
    await onDrawing("insert-2");
    expect(wire()).not.toContain("insert_2");
    await undoAll();
    expect(wire()[4]).toBe("scoop");
    expect(config.value).toBe(repo);
    await click($('[data-action="redo"]'));
    expect(config.value).not.toBe(repo);
  });

  it("sets the picked lamp's LEDs, its share, its groups and its section, and names a doubled LED", async () => {
    await onDrawing("score-100-star");
    await type("lamp-count", "3");
    expect(number("star_100")).toBe("1–3");
    expect(number("star_800")).toBe("4");
    await type("lamp-share", "50");
    expect(($('[data-field="lamp-share"]') as HTMLInputElement).value).toBe("50");
    await click($('[data-group="stars"]'));
    expect($('[data-group="stars"]')!.className).toBe("chip");
    await type("lamp-leds", "0, 9");
    expect($('[data-testid="wiring-problems"]')!.textContent).toContain("take an LED an earlier lamp takes");
    await click($('[data-action="undo"]'));
    expect($('[data-testid="wiring-problems"]')).toBeNull();
    await click($('[data-section=""]:not(.rail-entry)'));
    expect($('[data-testid="not-wired"]')!.textContent).toBe("star_100");
    expect(number("star_100")).toBe("?");
    await click($('[data-section="playfield_upper"]'));
    expect(number("star_100")).toBe("7");
  });

  it("sets which LEDs of a lamp light with the 3 A adapter, at least one of them", async () => {
    const lit = () => $$("[data-lit]").map((e) => [e.textContent, e.getAttribute("aria-pressed")]);
    await onDrawing("score-100-star");
    expect(lit()).toEqual([]);
    await type("lamp-count", "3");
    expect(lit()).toEqual([["1", "true"], ["2", "false"], ["3", "true"]]);
    expect(config.value).not.toContain("leds_3a");
    await onDrawing("diffuser-target-left");
    expect(lit()).toEqual([["5", "true"], ["6", "true"]]);
    await click($('[data-lit="6"]'));
    expect(config.value).toContain("  leds_3a:\n    target_left: [5]\n");
    expect(($('[data-lit="5"]') as HTMLButtonElement).disabled).toBe(true);
    await click($('[data-lit="6"]'));
    expect(config.value).not.toContain("leds_3a");
  });

  it("swaps two chains, and orders a new group by clicks", async () => {
    await act(async () => {
      const el = $('[data-chain="ceiling"]') as HTMLSelectElement;
      el.value = "D";
      el.dispatchEvent(new Event("change", { bubbles: true }));
    });
    expect(($('[data-chain="playfield_lower"]') as HTMLSelectElement).value).toBe("C");
    await click($('[data-action="add-group"]'));
    await click($('[data-action="wire"]'));
    await onDrawing("insert-3");
    await onDrawing("diffuser-scoop");
    expect(wire()).toEqual(["insert_3", "scoop"]);
    expect(number("scoop")).toBe("2");
    await type("group-name", "finale");
    expect($('.chip.on[data-list="finale"]')).not.toBeNull();
    await click($('[data-action="delete-group"]'));
    expect($('[data-list="finale"]')).toBeNull();
  });

  it("shares its text with config.yml, and takes no step back past a text from elsewhere", async () => {
    await onDrawing("diffuser-scoop");
    await click($('[data-section="playfield_upper"]'));
    await page("config", "[data-editor=config] .cm-content");
    // the editor draws only the lines in view, so the text itself is held to the page's
    expect(config.value).toContain("      insert_4: 6\n      scoop: 7\n");
    expect($(".card-problems .size")!.textContent).toBe(`${bytes(config.value).length} bytes`);
    await click($('[data-action="defaults"]'));
    expect($('[data-check="changed"]')!.textContent).toMatch(/^\d+ lines differ/);
    await page("lamps", "[data-page=lamps]");
    expect(config.value).toBe(defaults);
    expect(disabled("undo")).toBe(true);
  });

  it("names a missing config and one that is no YAML", async () => {
    await act(async () => setText(""));
    expect($('[data-testid="no-lamps"]')!.textContent).toBe("No config loaded");
    await act(async () => setText("lamps: ["));
    expect($('[data-testid="no-lamps"]')).not.toBeNull();
    await click($('[data-action="defaults"]'));
    expect($('[data-testid="no-lamps"]')).toBeNull();
  });
});

describe("a strip on the Lamps page", () => {
  const led = (n: number) => $(`[data-led="${n}"]`);
  const gaps = () => $$("[data-gap]").map((e) => e.getAttribute("data-gap"));

  beforeEach(() => click($('[data-list="perimeter_left"]')));

  it("shows its LEDs with the config's gaps, and makes a gap by two clicks", async () => {
    expect($$("[data-led]").length).toBe(79);
    expect(gaps()).toEqual(["43-61"]);
    expect(led(43)!.getAttribute("class")).toContain("gap");
    expect(led(42)!.getAttribute("class") ?? "").not.toContain("gap");
    await click($('[data-action="gap"]'));
    await click(led(12));
    await click(led(10));
    expect(gaps()).toEqual(["10-12", "43-61"]);
    expect(config.value).toContain("gaps: [[10, 3], [43, 19]]");
    // a click without the button only picks
    await click(led(20));
    expect(gaps()).toEqual(["10-12", "43-61"]);
    expect(($('[data-field="strip-led"]') as HTMLInputElement).value).toBe("20");
  });

  it("moves a gap's ends, joins two that touch, and takes one away", async () => {
    await type("gap-first-0", "40");
    await type("gap-last-0", "60");
    expect(config.value).toContain("gaps: [[40, 21]]");
    await type("gap-last-0", "500");
    expect(gaps()).toEqual(["40-60"]);
    await click($('[data-action="gap"]'));
    await click(led(61));
    await click(led(65));
    expect(gaps()).toEqual(["40-65"]);
    await click($('[data-action="delete-gap-0"]'));
    expect(gaps()).toEqual([]);
    await undoAll();
    expect(config.value).toBe(repo);
  });

  it("sets its count, and hands over to the lamp clicked beside it", async () => {
    await type("strip-count", "70");
    expect($$("[data-led]").length).toBe(70);
    expect(config.value).toContain("perimeter_left:  { chain: A, leds: 70, gaps: [[43, 19]]");
    await onDrawing("diffuser-scoop");
    expect($$("[data-led]")).toEqual([]);
    expect($(".lamps-side h3")!.textContent).toBe("scoop");
    expect(wire()).toContain("scoop");
  });
});

describe("the defaults", () => {
  afterEach(() => vi.unstubAllGlobals());

  it("takes the text into the repository, and names a refusal", async () => {
    const posts: [string, string][] = [];
    let ok = false;
    vi.stubGlobal("fetch", async (url: string, init: { body: string }) => {
      posts.push([url, init.body]);
      return { ok, text: async () => (ok ? "config.yml written" : "it holds no lamps") };
    });
    await click($('[data-action="save-defaults"]'));
    await vi.waitFor(() => expect($('[data-testid="defaults-said"]')?.textContent).toBe("it holds no lamps"));
    expect(disabled("save-defaults")).toBe(false);
    ok = true;
    await click($('[data-action="save-defaults"]'));
    expect(posts).toEqual([["/machine-config", repo], ["/machine-config", repo]]);
    await vi.waitFor(() => expect($('[data-testid="defaults-said"]')?.textContent).toBe("config.yml written"));
    expect(disabled("save-defaults")).toBe(true);
    // Load defaults gives what was saved
    await onDrawing("diffuser-scoop");
    await click($('[data-section="playfield_upper"]'));
    expect(disabled("save-defaults")).toBe(false);
    await click($('[data-action="defaults"]'));
    expect(config.value).toBe(repo);
  });

  it("keeps the text for the tab over a reload", async () => {
    await onDrawing("diffuser-scoop");
    await click($('[data-section="playfield_upper"]'));
    expect(sessionStorage.getItem("machine-config")).toBe(config.value);
  });
});

describe("the Lamps page with the machine connected", () => {
  let program: FakeProgram;
  let lines: string[];
  let frames: Uint8Array[];

  beforeEach(async () => {
    program = new FakeProgram();
    lines = [];
    frames = [];
    program.files.set("/config.yml", bytes(repo.replace("\nlamps:\n", "\n# this machine\nlamps:\n")));
    await act(async () => setText(""));
    const link = new CardLink(program);
    await act(async () => {
      port.value = { link, send: async (t: string) => void lines.push(t), sendBytes: async (b: Uint8Array) => void frames.push(b) } as unknown as TeensyPort;
      connection.value = { link, close: async () => {} };
    });
    await vi.waitFor(() => expect($("[data-page=lamps]")).not.toBeNull());
  });

  it("edits the machine's config and writes it onto the card", async () => {
    expect(config.value).toContain("# this machine\n");
    await onDrawing("diffuser-scoop");
    await click($('[data-section="playfield_upper"]'));
    await click($('[data-action="write"]'));
    await vi.waitFor(() => expect($("[data-status]")!.textContent).toContain("The machine reads it at its next start"));
    const written = text(program.files.get("/config.yml")!);
    expect(written).toContain("# this machine\n");
    expect(written).toContain("      insert_4: 6\n      scoop: 7\n");
    // a config with a doubled LED stays off the card
    await type("lamp-leds", "0");
    expect(disabled("write")).toBe(true);
  });

  it("lights the open strip, dark in its gaps, with the picked LED in white", async () => {
    await click($('[data-list="perimeter_left"]'));
    await click($('[data-action="live"]'));
    await act(async () => addLine({ t: 0, dir: "in", text: `LIGHTS READY 2000 ${LEDS.join(" ")}` }));
    await click($('[data-led="50"]'));
    const color = (led: number) => {
      const frame = frames.at(-1)!;
      return [...frame.subarray(frame.indexOf(10) + 1).subarray(3 * led, 3 * led + 3)];
    };
    await vi.waitFor(() => expect(color(50)).toEqual([255, 255, 255]));
    expect(color(49)).toEqual([0, 0, 0]);
    expect(Math.max(...color(42))).toBeGreaterThan(0);
    await click($('[data-action="live"]'));
  });

  it("lights the picked lamp alone, and names an LED the machine's chain lacks", async () => {
    await click($('[data-action="live"]'));
    expect(lines).toEqual(["LIGHTS LIVE"]);
    await act(async () => addLine({ t: 0, dir: "in", text: `LIGHTS READY 2000 ${LEDS.join(" ")}` }));
    expect(live.value).toBe("on");
    await onDrawing("diffuser-target-left");
    const lit = () => {
      const frame = frames.at(-1)!;
      const colors = frame.subarray(frame.indexOf(10) + 1);
      return [...colors.keys()].filter((i) => colors[i]! > 0);
    };
    const chain = 3 * LEDS.slice(0, "ABCDEF".indexOf(wiring.chains.playfield_middle!)).reduce((a, b) => a + b, 0);
    await vi.waitFor(() => expect(lit()).toEqual([15, 16, 17, 18, 19, 20].map((i) => chain + i)));
    // the machine's 3 A adapter leaves the LED dark, and the other takes the whole color
    await click($('[data-lit="5"]'));
    await vi.waitFor(() => expect(lit()).toEqual([18, 19, 20].map((i) => chain + i)));
    expect(frames.at(-1)!.subarray(frames.at(-1)!.indexOf(10) + 1)[chain + 18]).toBe(255);
    expect($('[data-testid="past-the-chain"]')).toBeNull();
    await click($('[data-section="playfield_upper"]'));
    expect($('[data-testid="past-the-chain"]')!.textContent).toContain(`${wiring.counts.playfield_upper} LEDs on chain ${wiring.chains.playfield_upper}`);
    expect(live.value).toBe("on");
    await page("config", "[data-editor=config]");
    expect(live.value).toBe("off");
    expect(lines.at(-1)).toBe("LIGHTS STOP");
  });
});
