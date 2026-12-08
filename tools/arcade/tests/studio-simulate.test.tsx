// @vitest-environment jsdom
// The studio's Simulate tab: the power switch that starts a fresh instance of the module and drops it,
// the game picked at the top left started from the game choice, the events a click on a part sets
// off, the coils that hold parts pulled, and the firmware's host in the module, built by "npm run
// wasm", with its boot film after the config, its film's coils and the stand-ins for the
// playfield's drivers. The tests of the module are skipped where it is not built.
import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { COIL_PARTS, partEvent, ROTOR_STEPS } from "../src/sim/host";
import { lightsOptions, loadLights } from "../src/sim/lights";
import { SCREEN_HEIGHT, SCREEN_WIDTH } from "../src/sim/screen";
import { sources } from "../src/sources";
import { createState, loadModel, type State } from "../src/state";
import { SimulateSide, SimulateStage } from "../src/ui/studio/tabs/simulate/Simulate";
import {
  clickPart,
  flipToggle,
  followCoils,
  launchPicked,
  machine,
  pickChanged,
  power,
  powerOff,
  powerOn,
  pulled,
  stage,
  toggle,
  type SimulateModule,
} from "../src/ui/studio/tabs/simulate/simulate-state";

const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);
const simulator = await loadLights();
const built = simulator !== null && typeof (simulator as unknown as Record<string, unknown>).hostStage === "function";

const model = loadModel(sources);
const FRAME_BYTES = SCREEN_WIDTH * SCREEN_HEIGHT * 2; // a frame of a film, RGB565
const FILM_FRAMES = 100; // past the last frame the boot film fires a coil at
const BOOT_COILS = [1, 3, 2]; // boot-film-coils.h: bumper-2, the scoop, bumper-3

// A module that records what the Simulate tab hands it.
function fakeHost() {
  const m = {
    contactClosed: vi.fn((_solenoid: number) => true),
    driverEvent: vi.fn((_type: string, _source: number, _value: number) => true),
    hostStage: () => "choice",
    screenPlay: vi.fn((_id: string) => true),
    nowMs: () => 0,
    pulls: [] as { coil: number; ms: number; pullMs: number }[],
    coilPulls() {
      const out = m.pulls;
      m.pulls = [];
      return out;
    },
  };
  return m;
}

const asSimulate = (m: unknown) => m as SimulateModule;

describe("a click on the machine", () => {
  it("closes a bumper's contact, breaks the drain's beam and turns the sea lion a quarter, and sets nothing off elsewhere", () => {
    const m = fakeHost();
    const rotor = { position: 0 };
    expect(partEvent(asSimulate(m), "bumper-2", rotor)).toBe(true);
    expect(m.contactClosed).toHaveBeenLastCalledWith(1);
    expect(partEvent(asSimulate(m), "drain", rotor)).toBe(true);
    expect(m.driverEvent).toHaveBeenLastCalledWith("ballDrained", 0, 0);
    expect(partEvent(asSimulate(m), "sea-lion", rotor)).toBe(true);
    expect(partEvent(asSimulate(m), "sea-lion", rotor)).toBe(true);
    expect(m.driverEvent.mock.calls.slice(-2)).toEqual([
      ["rotorMoved", 0, ROTOR_STEPS / 2],
      ["rotorStopped", 0, ROTOR_STEPS / 2],
    ]);
    // the scoop has no contact, and the lanes wait for the IR driver's events
    expect(partEvent(asSimulate(m), "ball-scoop", rotor)).toBe(false);
    expect(partEvent(asSimulate(m), "bumper-plate", rotor)).toBe(false);
  });

  it("reaches no machine while the power is off", () => {
    powerOff();
    expect(clickPart("bumper-1")).toBe(false);
  });
});

describe("the game picked at the top left", () => {
  const picked = (key: string | null, source = "firmware") =>
    ({ game: { value: key ? { key, id: key.replace(/^.*:/, ""), source, title: key } : null } }) as unknown as Pick<State, "game">;

  beforeEach(() => {
    pickChanged();
    stage.value = "choice";
  });

  it("starts from the game choice once, and again after a new pick", () => {
    const m = fakeHost();
    launchPicked(asSimulate(m), picked("firmware:free-play"));
    launchPicked(asSimulate(m), picked("firmware:free-play"));
    expect(m.screenPlay.mock.calls).toEqual([["free-play"]]);
    pickChanged();
    launchPicked(asSimulate(m), picked("firmware:free-play"));
    expect(m.screenPlay).toHaveBeenCalledTimes(2);
  });

  it("waits for the game choice, and starts no game the firmware does not carry", () => {
    const m = fakeHost();
    stage.value = "waiting";
    launchPicked(asSimulate(m), picked("firmware:free-play"));
    stage.value = "choice";
    launchPicked(asSimulate(m), picked("repo:classic", "repo"));
    launchPicked(asSimulate(m), picked(null));
    expect(m.screenPlay).not.toHaveBeenCalled();
  });
});

describe("the coils on the machine", () => {
  it("hold the parts of the coils pulled until their pull ends", () => {
    const m = fakeHost();
    let now = 1000;
    m.nowMs = () => now;
    pulled.value = new Map();
    m.pulls = [
      { coil: 0, ms: 1000, pullMs: 50 },
      { coil: 3, ms: 1000, pullMs: 100 },
    ];
    expect(followCoils(asSimulate(m))).toBe(true);
    expect([...pulled.value.keys()]).toEqual([COIL_PARTS[0], COIL_PARTS[3]]);
    now = 1060;
    followCoils(asSimulate(m));
    expect([...pulled.value.keys()]).toEqual([COIL_PARTS[3]]);
    now = 1100;
    followCoils(asSimulate(m));
    expect(pulled.value.size).toBe(0);
    expect(followCoils(asSimulate(m))).toBe(false);
  });
});

describe.runIf(built)("the Simulate tab", () => {
  let root: HTMLElement;
  let state: State;

  beforeEach(() => {
    // jsdom fetches no file, so the boot film is missing from the card and ends at once
    vi.stubGlobal("fetch", vi.fn(async () => new Response(null, { status: 404 })));
    root = document.createElement("div");
    document.body.appendChild(root);
    state = createState(model);
    state.view.value = "studio";
    act(() =>
      render(
        <div class="features-view">
          <SimulateStage model={model} state={state} />
          <SimulateSide model={model} state={state} />
        </div>,
        root,
      ),
    );
  });

  afterEach(() => {
    act(() => powerOff());
    render(null, root);
    root.remove();
    vi.unstubAllGlobals();
  });

  const $ = (sel: string) => root.querySelector(sel);
  const click = async (el: Element | null) =>
    act(async () => {
      el!.dispatchEvent(new MouseEvent("click", { bubbles: true }));
      await new Promise((r) => setTimeout(r, 50));
    });

  it("starts the machine with the switch on a fresh instance, and drops it with the switch", async () => {
    expect($("[data-testid=screen-dark]")).not.toBeNull();
    expect($("[data-testid=power]")!.textContent).toBe("Off");
    expect(($("[data-action=toggle]") as HTMLButtonElement).disabled).toBe(true);
    await click($("[data-action=power]"));
    expect(power.value).toBe("on");
    const first = machine.value;
    expect(first).not.toBeNull();
    expect($("canvas.screen-canvas")).not.toBeNull();
    expect($("[data-action=power]")!.textContent).toBe("Switch off");
    expect($("[data-testid=stage]")!.textContent).not.toBe("–");
    await click($("[data-action=power]"));
    expect(power.value).toBe("off");
    expect(machine.value).toBeNull();
    expect($("[data-testid=screen-dark]")).not.toBeNull();
    // the machine off shows every lamp dark
    expect(state.glow.value?.size).toBe(0);
    await click($("[data-action=power]"));
    expect(machine.value).not.toBeNull();
    expect(machine.value).not.toBe(first);
  });

  it("flips the toggle switch, which publishes the position it moved to", async () => {
    await act(() => powerOn(model));
    const sent = vi.spyOn(machine.value!, "driverEvent");
    await click($("[data-action=toggle]"));
    expect(toggle.value).toBe(1);
    expect(sent).toHaveBeenLastCalledWith("toggleSwitched", 0, 1);
    act(() => flipToggle());
    expect(sent).toHaveBeenLastCalledWith("toggleSwitched", 0, 0);
  });
});

describe.runIf(built)("the firmware's host in the browser", () => {
  // Starts the host on a fresh instance with the config's host.boot_film, and a film of
  // FILM_FRAMES black frames on the card.
  async function start(bootFilm: boolean): Promise<SimulateModule> {
    const m = (await loadLights()) as unknown as SimulateModule;
    expect(m.setUp(sources.configYml.replace(/boot_film: \w+/, `boot_film: ${bootFilm}`))).toBe(true);
    expect(m.screenBegin()).toBe(true);
    m.cardFile("/video/intro.rgb", new Uint8Array(FRAME_BYTES * FILM_FRAMES));
    expect(m.hostStage()).toBe("");
    m.screenScene("host");
    return m;
  }

  // Runs the machine until its screen shows a stage, for at most ms. Gets the coils pulled meanwhile.
  function runUntil(m: SimulateModule, wanted: string, ms: number): number[] {
    const coils: number[] = [];
    for (let t = 0; t < ms && m.hostStage() !== wanted; t += 10) {
      m.step(10);
      coils.push(...m.coilPulls().map((p) => p.coil));
    }
    return coils;
  }

  it("plays the boot film where the config says so and fires its coils in their order, the contacts still disarmed", async () => {
    const m = await start(true);
    m.step(10);
    expect(m.hostStage()).toBe("waiting");
    expect(m.contactClosed(0)).toBe(false);
    const coils = runUntil(m, "playing", FILM_FRAMES * 40 + 10000);
    expect(coils).toEqual(BOOT_COILS);
    expect(m.hostStage()).toBe("playing");
  });

  it("goes past the boot film where the config turns it off", async () => {
    const m = await start(false);
    m.step(10);
    expect(m.hostStage()).not.toBe("waiting");
    expect(runUntil(m, "playing", 10000)).toEqual([]);
    expect(m.hostStage()).toBe("playing");
  });

  it("pulls a bumper whose contact a ball closes while a game plays, and takes the drivers' events", async () => {
    const m = await start(false);
    runUntil(m, "playing", 10000);
    expect(m.contactClosed(2)).toBe(true);
    expect(m.coilPulls().map((p) => [p.coil, p.pullMs > 0])).toEqual([[2, true]]);
    expect(m.contactClosed(3)).toBe(false);
    for (const type of ["ballDrained", "toggleSwitched", "rotorMoved", "rotorStopped"] as const) expect(m.driverEvent(type, 0, 1)).toBe(true);
    expect(m.driverEvent("nothing" as never, 0, 0)).toBe(false);
    m.step(100);
    expect(m.hostStage()).toBe("playing");
  });
});
