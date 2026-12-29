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
import { loadConfig } from "../src/model/config";
import { COIL_PARTS, partEvent, ROTOR_STEPS } from "../src/sim/host";
import { lightsOptions, loadLights } from "../src/sim/lights";
import { SCREEN_HEIGHT, SCREEN_WIDTH } from "../src/sim/screen";
import { sources } from "../src/sources";
import { isDriverEvent, type Recording } from "../src/sim/recording";
import { createState, loadModel, type State } from "../src/state";
import type { GameRules } from "../src/sim/game-check";
import { checked } from "../src/ui/studio/tabs/rules/check";
import { SimulateSide, SimulateStage } from "../src/ui/studio/tabs/simulate/Simulate";
import { ball, ballOff, ballOn, moving, plungerPull, rollUnpowered, shown } from "../src/ui/studio/tabs/simulate/ball-state";
import {
  clickPart,
  currentRun,
  eventPart,
  flashed,
  flipToggle,
  followCoils,
  launchPicked,
  machine,
  noteVirtual,
  pickChanged,
  pickSetup,
  power,
  powerOff,
  powerOn,
  playRun,
  position,
  pulled,
  recording,
  replay,
  rotor,
  runMachine,
  seek,
  setups,
  stage,
  screenShown,
  toggle,
  virtualScore,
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
    cardFile: vi.fn((_path: string, _bytes: Uint8Array) => true),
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

  it("closes the contact of the hit target that the machine config places on a part", () => {
    const m = fakeHost();
    const rotor = { position: 0 };
    const config = loadConfig(sources.configYml);
    // the left target is target_hit:1 on E-4, the right bell bell_hit:2 on E-7
    expect(partEvent(asSimulate(m), "target-left", rotor, config)).toBe(true);
    expect(m.driverEvent).toHaveBeenLastCalledWith("contactClosed", 3, 0);
    expect(partEvent(asSimulate(m), "bell-right", rotor, config)).toBe(true);
    expect(m.driverEvent).toHaveBeenLastCalledWith("contactClosed", 6, 0);
    // without a config, and for a target the config leaves out, the part sets nothing off
    expect(partEvent(asSimulate(m), "target-left", rotor)).toBe(false);
    const without = loadConfig(sources.configYml.replace("{pin: 4, event: \"target_hit:1\"}", "{pin: 3, event: \"target_hit:1\"}"));
    expect(partEvent(asSimulate(m), "target-left", rotor, without)).toBe(false);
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

  it("waits for the game choice, and starts a game of the repository as one of the firmware", () => {
    const m = fakeHost();
    stage.value = "waiting";
    launchPicked(asSimulate(m), picked("firmware:free-play"));
    launchPicked(asSimulate(m), picked(null));
    expect(m.screenPlay).not.toHaveBeenCalled();
    stage.value = "choice";
    launchPicked(asSimulate(m), picked("repo:classic", "repo"));
    expect(m.screenPlay.mock.calls).toEqual([["classic"]]);
  });
});

describe("the setup the picked game starts in", () => {
  const rules = {
    options: [{ name: "play", label: "GAME", start: 0, choices: [{ name: "standard", label: "STANDARD" }, { name: "race", label: "RACE" }] }],
    settings: [
      { name: "rounds", label: "ROUNDS", start: 3, min: 1, max: 5, options: [] },
      { name: "music", label: "MUSIC", start: 1, min: 0, max: 1, options: ["off", "on"] },
    ],
  } as unknown as GameRules;
  const state = createState(model);
  let root: HTMLElement;

  beforeEach(() => {
    root = document.createElement("div");
    document.body.appendChild(root);
    pickChanged();
    stage.value = "choice";
    setups.value = new Map();
  });

  afterEach(() => {
    act(() => render(null, root));
    root.remove();
    checked.value = null;
    setups.value = new Map();
  });

  it("goes into the game's settings file on the card before the start, and a new setup starts the game again", () => {
    const m = fakeHost();
    const game = { value: { key: "repo:race", id: "race", source: "repo", title: "Race" } };
    launchPicked(asSimulate(m), { game } as unknown as Pick<State, "game">);
    expect(m.cardFile).not.toHaveBeenCalled();
    pickSetup("repo:race", { options: { play: "race" }, settings: { rounds: 2, music: "off" } });
    launchPicked(asSimulate(m), { game } as unknown as Pick<State, "game">);
    expect(m.cardFile.mock.calls.map(([path, bytes]) => [path, new TextDecoder().decode(bytes)])).toEqual([
      ["/games/race/settings.yml", "rounds: 2\nmusic: off\noptions:\n  play: race\n"],
    ]);
    expect(m.screenPlay.mock.calls).toEqual([["race"], ["race"]]);
  });

  it("offers each option's choices and each setting's values, the defaults first picked", () => {
    act(() => {
      state.madeGames.value = [{ key: "repo:race", id: "race", source: "repo", path: "", title: "Race", sections: [], text: "" }];
      state.selectedGame.value = "repo:race";
      checked.value = { title: "Race", problems: [], rules } as never;
      render(<SimulateSide model={model} state={state} />, root);
    });
    const option = root.querySelector('[data-option="play"]') as HTMLSelectElement;
    const rounds = root.querySelector('[data-setting="rounds"]') as HTMLSelectElement;
    const music = root.querySelector('[data-setting="music"]') as HTMLSelectElement;
    expect([...option.options].map((o) => o.textContent)).toEqual(["STANDARD", "RACE"]);
    expect([option.value, rounds.value, music.value]).toEqual(["standard", "3", "on"]);
    expect([...rounds.options].map((o) => o.value)).toEqual(["1", "2", "3", "4", "5"]);
    act(() => {
      option.value = "race";
      option.dispatchEvent(new Event("change", { bubbles: true }));
    });
    act(() => {
      rounds.value = "5";
      rounds.dispatchEvent(new Event("change", { bubbles: true }));
    });
    expect(setups.value.get("repo:race")).toEqual({ options: { play: "race" }, settings: { rounds: 5, music: "on" } });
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
  // Clicks a control and waits until the machine has finished starting, however long a busy
  // computer takes to make the instance.
  const click = async (el: Element | null) => {
    await act(async () => {
      el!.dispatchEvent(new MouseEvent("click", { bubbles: true }));
    });
    for (let t = 0; t < 20_000 && power.value === "starting"; t += 10) {
      await act(() => new Promise((r) => setTimeout(r, 10)));
    }
  };

  it("starts the machine with the switch on a fresh instance, and drops it with the switch, the display in 3D with it", async () => {
    expect($("[data-testid=screen-dark]")).not.toBeNull();
    expect($("[data-testid=power]")!.textContent).toBe("Off");
    expect(($("[data-action=toggle]") as HTMLButtonElement).disabled).toBe(true);
    await click($("[data-action=power]"));
    expect(power.value).toBe("on");
    const first = machine.value;
    expect(first).not.toBeNull();
    expect(screenShown.value).toBe(first);
    expect($("canvas.screen-canvas")).not.toBeNull();
    expect($("[data-action=power]")!.textContent).toBe("Switch off");
    expect($("[data-testid=stage]")!.textContent).not.toBe("–");
    await click($("[data-action=power]"));
    expect(power.value).toBe("off");
    expect(machine.value).toBeNull();
    expect(screenShown.value).toBeNull();
    expect($("[data-testid=screen-dark]")).not.toBeNull();
    // the machine off shows every lamp dark
    expect(state.glow.value?.size).toBe(0);
    await click($("[data-action=power]"));
    expect(machine.value).not.toBeNull();
    expect(machine.value).not.toBe(first);
  }, 20_000);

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

describe("the sensors that fired", () => {
  it("light the part of the drawing that holds them", () => {
    expect(eventPart({ type: "solenoidHit", source: 1 })).toBe(COIL_PARTS[1]);
    expect(eventPart({ type: "ballDrained", source: 0 })).toBe("drain");
    expect(eventPart({ type: "rotorMoved", source: 0 })).toBe("sea-lion");
    expect(eventPart({ type: "touchDown", source: 0 })).toBeNull();
  });

  it("light a hit target's part where the machine config places the target on one", () => {
    const config = loadConfig(sources.configYml);
    expect(eventPart({ type: "contactClosed", source: 4 }, config)).toBe("target-right");
    expect(eventPart({ type: "contactClosed", source: 5 }, config)).toBe("bell-top");
    // E-11's test target has no place, E-1 is a foil of the ball store, and no config places nothing
    expect(eventPart({ type: "contactClosed", source: 10 }, config)).toBeNull();
    expect(eventPart({ type: "contactClosed", source: 0 }, config)).toBeNull();
    expect(eventPart({ type: "contactClosed", source: 4 })).toBeNull();
  });
});

describe.runIf(built)("a run of the Simulate tab", () => {
  let state: State;

  beforeEach(() => {
    vi.stubGlobal("fetch", vi.fn(async () => new Response(null, { status: 404 })));
    state = createState(model);
  });

  afterEach(() => {
    powerOff();
    vi.unstubAllGlobals();
  });

  // Runs the machine until its host has started a game, for at most ms.
  function runToGame(ms: number) {
    for (let t = 0; t < ms && !recording.value; t += 10) runMachine(machine.value!, 10, model, state);
  }

  it("records the game the host starts, plays it back on a fresh instance and seeks both ways", async () => {
    await powerOn(model);
    runToGame(20_000);
    expect(recording.value).not.toBeNull();
    runMachine(machine.value!, 300, model, state);
    flipToggle();
    clickPart("sea-lion");
    runMachine(machine.value!, 10, model, state);
    // the sea lion turned a quarter and lights for a moment
    expect(rotor.value).toBe(ROTOR_STEPS / 4);
    expect(flashed.value.has("sea-lion")).toBe(true);
    runMachine(machine.value!, 690, model, state);
    expect(flashed.value.has("sea-lion")).toBe(false);
    const run = currentRun()!;
    expect(run.game).toBe("free-play");
    expect(run.events.filter(isDriverEvent).map((e) => e.type)).toEqual(["toggleSwitched", "rotorMoved", "rotorStopped"]);
    expect(run.lengthUs).toBeGreaterThanOrEqual(1_000_000);

    expect(await playRun(run)).toBeNull();
    expect(replay.value?.run).toBe(run);
    expect(rotor.value).toBe(0);
    // the run's inputs are the run's alone
    expect(clickPart("drain")).toBe(false);
    runMachine(machine.value!, 600, model, state);
    expect(rotor.value).toBe(ROTOR_STEPS / 4);
    await seek(100_000, model, state);
    expect(position.value).toBe(100_000);
    expect(rotor.value).toBe(0);
    await seek(900_000, model, state);
    expect(position.value).toBe(900_000);
    expect(rotor.value).toBe(ROTOR_STEPS / 4);
    // a run that catches up gives the page its turns on the way, here after every slice
    let clock = 0;
    const now = vi.spyOn(performance, "now").mockImplementation(() => (clock += 100));
    const seen: number[] = [];
    const looking = setInterval(() => seen.push(position.value), 0);
    expect(await playRun(run, 900_000)).toBeNull();
    clearInterval(looking);
    now.mockRestore();
    expect(seen.some((at) => at > 0 && at < 900_000)).toBe(true);
    expect(position.value).toBe(900_000);
    expect(rotor.value).toBe(ROTOR_STEPS / 4);
  });
});

// a game of the card: each bumper hit scores and lights one of the three top lanes, drawn at random
const LANES: Record<string, string> = {
  "game.yml": [
    "format: 1",
    "title: Lanes",
    "variables: {score: 0}",
    "shots:",
    '  lane_1: {event: "top_lane_passed:1", lamp: top_lane_1}',
    '  lane_2: {event: "top_lane_passed:2", lamp: top_lane_2}',
    '  lane_3: {event: "top_lane_passed:3", lamp: top_lane_3}',
    "groups: {lanes: [lane_1, lane_2, lane_3]}",
  ].join("\n"),
  "modes/base.yml": ["priority: 0", "runs: play", "on:", "  bumper_hit: [score += 10, light_random lanes]"].join("\n"),
};
const putLanes = (m: { cardFile(path: string, bytes: Uint8Array): void }) => {
  for (const [path, text] of Object.entries(LANES)) m.cardFile(`/games/lanes/${path}`, new TextEncoder().encode(text));
};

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

  it("lists the games in /games on the card beside the built-in one and plays one of them", async () => {
    const m = await start(false);
    putLanes(m);
    expect(m.screenPlay("nothing")).toBe(false);
    expect(m.screenPlay("lanes")).toBe(true);
    // two games make the host wait in the game choice, where a pick starts Lanes
    runUntil(m, "choice", 10000);
    m.step(100);
    expect(m.hostStage()).toBe("choice");
    expect(m.screenPlay("lanes")).toBe(true);
    runUntil(m, "playing", 10000);
    expect(m.hostStage()).toBe("playing");
    expect(m.hostGame()).toBe("lanes");
    // the host arms the bumpers' contacts for the game of the card as for the built-in one
    expect(m.contactClosed(0)).toBe(true);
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

describe.runIf(built)("the ball of the Simulate tab", () => {
  let root: HTMLElement;
  let state: State;
  const snapshot = readFileSync(resolve(__dirname, "../../../assets/videos/trailer/blender/physics-surfaces.json.gz"));

  beforeEach(() => {
    // the surfaces come from the snapshot, every other file is missing
    vi.stubGlobal(
      "fetch",
      vi.fn(async (url: string) => (String(url).includes("physics-surfaces") ? new Response(new Uint8Array(snapshot)) : new Response(null, { status: 404 }))),
    );
    // the page's frames run with their time standing still, so the ball rolls only as far as a test rolls it and
    // not on while the module loads
    const frame = window.requestAnimationFrame.bind(window);
    vi.stubGlobal("requestAnimationFrame", (callback: FrameRequestCallback) => frame(() => callback(0)));
    root = document.createElement("div");
    document.body.appendChild(root);
    state = createState(model);
    act(() => render(<SimulateSide model={model} state={state} />, root));
  });

  afterEach(() => {
    act(() => powerOff());
    render(null, root);
    root.remove();
    vi.unstubAllGlobals();
  });

  const $ = (sel: string) => root.querySelector(sel);
  const key = (type: "keydown" | "keyup", code: string) => act(() => void window.dispatchEvent(new KeyboardEvent(type, { code, bubbles: true })));

  it("works the plunger and the flippers with the machine off", async () => {
    expect(($("[data-action=ball]") as HTMLButtonElement).disabled).toBe(false);
    await act(() => ballOn(model));
    expect(ball.value).toBe("on");
    expect(machine.value).toBeNull();
    const rest = moving.value.ball!;
    key("keydown", "Space");
    act(() => rollUnpowered(1000));
    expect(plungerPull.value).toBeGreaterThan(0.9);
    key("keyup", "Space");
    act(() => rollUnpowered(500));
    expect(moving.value.ball![1]).toBeLessThan(rest[1] - 50);
    key("keydown", "KeyZ");
    act(() => rollUnpowered(100));
    expect(shown.value.turned.find((t) => t.id === "flipper-left-bat")!.radians).not.toBe(0);
    key("keyup", "KeyZ");
    // the ball stays where it rolled when the machine comes on
    const at = moving.value.ball!;
    await act(() => powerOn(model));
    expect(ball.value).toBe("on");
    expect(moving.value.ball).toEqual(at);
    act(() => ballOff());
  }, 60_000);

  it("rolls from the plunger when the launch key lets go, records what the virtual mode scores, and leaves for a replay", async () => {
    await act(() => powerOn(model));
    for (let t = 0; t < 20_000 && !recording.value; t += 10) runMachine(machine.value!, 10, model, state);
    expect(recording.value).not.toBeNull();
    await act(() => ballOn(model));
    expect(ball.value).toBe("on");
    expect($("[data-testid=ball-state]")!.textContent).toBe("In play");
    const rest = moving.value.ball!;
    key("keydown", "Space");
    act(() => runMachine(machine.value!, 1000, model, state));
    expect(plungerPull.value).toBeGreaterThan(0.9);
    key("keyup", "Space");
    act(() => runMachine(machine.value!, 500, model, state));
    expect(moving.value.ball![1]).toBeLessThan(rest[1] - 50);

    act(() => noteVirtual("spinner", 300));
    expect(virtualScore.value).toBe(300);
    const run = currentRun()!;
    expect(run.virtual.map((v) => v.value)).toEqual([300]);
    // the run's ball track holds the roll, 60 samples a second
    const track = run.ball!;
    expect(track.length).toBeGreaterThan(40);
    expect(track.at(-1)!.y!).toBeLessThan(rest[1] - 50);
    await act(async () => void (await playRun(run)));
    expect(ball.value).toBe("off");
    expect(moving.value.ball).toBeNull();
    runMachine(machine.value!, Math.ceil(run.lengthUs / 1000) + 10, model, state);
    expect(virtualScore.value).toBe(300);
  }, 60_000);

  // Plays a run back and runs it to a time in µs after its game started. Gets the ball the views show.
  async function playTo(run: Recording, atUs: number) {
    await act(async () => void (await playRun(run)));
    act(() => runMachine(machine.value!, Math.round(atUs / 1000), model, state));
    return shown.value.ball;
  }

  it("draws the ball where the run's track has it and hands the 3D view the same, and none for a run without a track", async () => {
    await act(() => powerOn(model));
    for (let t = 0; t < 20_000 && !recording.value; t += 10) runMachine(machine.value!, 10, model, state);
    const plain = currentRun()!;
    act(() => powerOff());
    const ball = [
      { at: 0, x: 224.4, y: 201.7, z: 4.5, left: 0, right: 0 },
      { at: 100_000, x: 150, y: 120, z: 4.5, left: 0.8, right: 0 },
      { at: 200_000, x: 60, y: 300, z: 4.5, left: 0, right: -0.8 },
      { at: 300_000 },
    ];
    const tracked: Recording = { ...plain, lengthUs: 400_000, ball };
    const stage = document.createElement("div");
    document.body.appendChild(stage);
    act(() => render(<SimulateStage model={model} state={state} />, stage));
    const mark = () => stage.querySelector("[data-testid=ball]");

    expect(await playTo(tracked, 150_000)).toEqual([150, 120, 4.5]);
    expect([mark()!.getAttribute("cx"), mark()!.getAttribute("cy")]).toEqual(["150", "120"]);
    expect(shown.value.turned.find((t) => t.id === "flipper-left-bat")!.radians).toBe(0.8);
    act(() => runMachine(machine.value!, 100, model, state));
    expect([mark()!.getAttribute("cx"), mark()!.getAttribute("cy")]).toEqual(["60", "300"]);
    act(() => runMachine(machine.value!, 100, model, state));
    // the ball left the table
    expect(shown.value.ball).toBeNull();
    expect(mark()).toBeNull();

    expect(await playTo({ ...plain, lengthUs: 400_000 }, 150_000)).toBeNull();
    expect(mark()).toBeNull();
    render(null, stage);
    stage.remove();
  }, 60_000);
});
