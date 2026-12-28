// @vitest-environment jsdom
// The Lights tab on the connected machine: the switch that hands the machine every frame of the
// studio's lamps, the reasons it ends, and the calibration's levels in the machine's config.
import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import figures from "../config/figures.json";
import { CardLink } from "../src/link/card-link";
import { liveFrame, readLiveLights } from "../src/link/live-lights";
import type { TeensyPort } from "../src/link/web-serial";
import { alongWire, drawingLampId, lampOf, putBefore, sectionOf, wiringOf, writeWiring } from "../src/model/lamp-wiring";
import { lightsOptions, loadLights } from "../src/sim/lights";
import { sources } from "../src/sources";
import { createState, loadModel, type State } from "../src/state";
import { addLine, connection, port } from "../src/ui/machine/connection";
import { LightsFiles, LightsSide, LightsStage, openLightsFile, studio, useStudioClock } from "../src/ui/studio/tabs/lights/Lights";
import { ambientBrightness, playfieldBrightness } from "../src/ui/studio/tabs/lights/lights-state";
import { live, REPEAT_MS } from "../src/ui/machine/live-lights";
import { bytes, FakeProgram, text } from "./fake-program";

const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);
const built = (await loadLights()) !== null;

const model = loadModel(sources);
const config = model.hw.configText.replace(/\r\n/g, "\n");
const wiring = wiringOf(config);
// the LEDs of the chains A to F
const LEDS = [..."ABCDEF"].map((c) => wiring.counts[Object.keys(wiring.chains).find((g) => wiring.chains[g] === c)!]!);
const TOTAL = 3 * LEDS.reduce((a, b) => a + b, 0);
const READY = `LIGHTS READY 2000 ${LEDS.join(" ")}`;

describe("the lines of the live lights", () => {
  it("name the cap and the chains, a refusal and the end, and nothing else", () => {
    expect(readLiveLights("LIGHTS READY 2000 79 79 26 21 9 7")).toEqual({ kind: "ready", capMa: 2000, leds: [79, 79, 26, 21, 9, 7] });
    expect(readLiveLights("LIGHTS FAIL a game runs")).toEqual({ kind: "fail", why: "a game runs" });
    expect(readLiveLights("LIGHTS END no frame came")).toEqual({ kind: "end", why: "no frame came" });
    expect(readLiveLights("LIGHTS READY 2000 79")).toBeUndefined();
    expect(readLiveLights("STATUS\tbeam=1")).toBeUndefined();
  });
  it("carry a frame as long as the machine's chains", () => {
    const frame = liveFrame([new Uint8Array([1, 2, 3, 4, 5, 6]), new Uint8Array([7, 8, 9])], [1, 2, 0, 0, 0, 0]);
    expect([...frame]).toEqual([...bytes("LIGHTS FRAME 9\n"), 1, 2, 3, 7, 8, 9, 0, 0, 0]);
  });
});

let root: HTMLElement;
let state: State;
let program: FakeProgram;
let lines: string[];
let frames: Uint8Array[];

function Tab({ state }: { state: State }) {
  useStudioClock(model, state);
  return (
    <div>
      <LightsFiles model={model} state={state} />
      <LightsStage model={model} state={state} />
      <LightsSide model={model} state={state} />
    </div>
  );
}

const $ = (sel: string) => root.querySelector(sel);
const click = (el: Element | null) => act(async () => void el!.dispatchEvent(new MouseEvent("click", { bubbles: true })));
const say = (line: string) => act(async () => addLine({ t: 0, dir: "in", text: line }));
const said = () => $('[data-testid="live-said"]')?.textContent ?? "";
const pause = (ms: number) => act(() => new Promise<void>((r) => setTimeout(r, ms)));
// the colors of the last frame sent, chain after chain
const lastFrame = () => {
  const frame = frames[frames.length - 1]!;
  expect(text(frame.subarray(0, frame.indexOf(10)))).toBe(`LIGHTS FRAME ${TOTAL}`);
  return frame.subarray(frame.indexOf(10) + 1);
};
const first = (chain: number) => 3 * LEDS.slice(0, chain).reduce((a, b) => a + b, 0);
const ask = async () => {
  const asked = lines.length;
  await click($('[data-action="live"]'));
  await vi.waitFor(() => expect(lines[asked]).toBe("LIGHTS LIVE"));
};
const goLive = async () => {
  await ask();
  await say(READY);
  expect(live.value).toBe("on");
};

beforeEach(async () => {
  if (!built) return;
  program = new FakeProgram();
  program.files.set("/config.yml", bytes(config));
  lines = [];
  frames = [];
  const link = new CardLink(program);
  port.value = { link, send: async (t: string) => void lines.push(t), sendBytes: async (b: Uint8Array) => void frames.push(b) } as unknown as TeensyPort;
  connection.value = { link, close: async () => {} };
  root = document.createElement("div");
  document.body.appendChild(root);
  state = createState(model);
  state.view.value = "studio";
  act(() => render(<Tab state={state} />, root));
  await act(async () => {
    await vi.waitFor(() => expect(studio.status.value).toBe("ready"));
  });
});

afterEach(async () => {
  if (!built) return;
  await act(async () => {
    openLightsFile(null);
    render(null, root);
  });
  connection.value = null;
  port.value = null;
  playfieldBrightness.value = 1;
  ambientBrightness.value = 1;
  root.remove();
});

describe.runIf(built)("the Lights tab on the connected machine", () => {
  it("hands the machine every frame while Live is on, a standing one as well, and the LEDs back at its end", async () => {
    await click($('[data-action="calibration"]'));
    await click($('[data-area="playfield"] [data-color="#ff0000"]'));
    await goLive();
    expect(lines).toEqual(["LIGHTS LIVE"]);
    await pause(300);
    expect(frames.length).toBeGreaterThan(3);
    // the scoop's LED in the calibration's red
    const scoop = first("ABCDEF".indexOf(wiring.chains[sectionOf(wiring, "scoop")!]!)) + 3 * lampOf(wiring, "scoop")!.leds[0]!;
    expect([...lastFrame().subarray(scoop, scoop + 3)]).toEqual([255, 0, 0]);
    act(() => void (studio.running.value = false));
    await pause(50);
    const standing = frames.length;
    await pause(REPEAT_MS + 200);
    expect(frames.length).toBeGreaterThan(standing);
    act(() => void (studio.running.value = true));
    await click($('[data-action="live"]'));
    expect(lines).toEqual(["LIGHTS LIVE", "LIGHTS STOP"]);
    const ended = frames.length;
    await pause(100);
    expect(frames.length).toBe(ended);
  });

  it("takes the adapter of the machine", async () => {
    await ask();
    await say(READY.replace("2000", String(figures.i_budget_6a.value)));
    expect(studio.adapter.value).toBe(6);
    await say("LIGHTS END a game runs");
    expect(live.value).toBe("off");
    expect(said()).toBe("a game runs");
    await goLive();
    expect(studio.adapter.value).toBe(3);
    expect(said()).toBe("");
  });

  it("names why it does not run: a refusal, an older firmware, and chains of other lengths", async () => {
    await ask();
    await say("LIGHTS FAIL the operator test runs");
    expect(said()).toBe("the operator test runs");
    await ask();
    await say("LIGHTS FAIL unknown command");
    expect(said()).toContain("takes no live lights yet");
    await ask();
    await say(`LIGHTS READY 2000 ${[...LEDS.slice(0, 5), 99].join(" ")}`);
    await pause(20);
    expect(live.value).toBe("off");
    expect(said()).toContain(`F 99 ≠ ${LEDS[5]}`);
    expect(frames).toEqual([]);
    expect(lines.at(-1)).toBe("LIGHTS STOP");
  });

  it("ends with the link, and stays off without the firmware", async () => {
    await goLive();
    await act(async () => {
      connection.value = null;
      port.value = null;
    });
    expect(live.value).toBe("off");
    expect(($('[data-action="live"]') as HTMLButtonElement).disabled).toBe(true);
  });

  it("gives the LEDs back as the tab closes", async () => {
    await goLive();
    await act(async () => render(null, root));
    expect(lines.at(-1)).toBe("LIGHTS STOP");
  });

  it("starts the studio's lamps with the machine's config", async () => {
    // the lower section's first lamp lies at the end of the wire on the machine
    const moved = alongWire(wiring, "playfield_lower")[0]!.name;
    const other = writeWiring(config, putBefore(wiring, moved, "playfield_lower", null));
    program.files.set("/config.yml", bytes(other));
    await click($('[data-action="calibration"]'));
    const before = studio.lights.value;
    await click($('[data-action="live"]'));
    await vi.waitFor(() => expect(lines).toEqual(["LIGHTS LIVE"]));
    expect(studio.lights.value).not.toBe(before);
    expect(model.hw.spans.get(drawingLampId(moved))!.leds).toEqual(lampOf(wiringOf(other), moved)!.leds);
    await say(READY);
    await pause(100);
    expect(Math.max(...lastFrame())).toBe(255);
    await click($('[data-action="live"]'));
    // the next start takes the first config back
    program.files.set("/config.yml", bytes(config));
    await goLive();
    expect(model.hw.configText).toBe(config);
  });

  it("starts the calibration from the machine's levels and saves them into its config", async () => {
    program.files.set("/config.yml", bytes(config.replace("\nlamps:\n", "\nlamps:\n  playfield_brightness: 0.4 # by night\n")));
    await click($('[data-action="calibration"]'));
    await vi.waitFor(() => expect(playfieldBrightness.value).toBe(0.4));
    act(() => {
      const slider = $('[data-field="ambient-brightness"]') as HTMLInputElement;
      slider.value = "0.65";
      slider.dispatchEvent(new Event("input", { bubbles: true }));
    });
    await click($('[data-action="save-levels"]'));
    await vi.waitFor(() => expect($('[data-testid="levels-said"]')?.textContent ?? "").toContain("Saved"));
    const saved = text(program.files.get("/config.yml")!);
    expect(saved).toContain("  playfield_brightness: 0.4 # by night\n");
    expect(saved).toContain("\n  ambient_brightness: 0.65\n");
    expect(wiringOf(saved)).toEqual(wiring);
  });
});
