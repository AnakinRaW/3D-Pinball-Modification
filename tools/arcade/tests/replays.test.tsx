// @vitest-environment jsdom
// The Replays view: the machine's replays on the card in the Teensy, listed newest first over the card
// service and fetched once picked, runs opened from files, the game as a replay's records leave it at
// a time, and a picked replay played back on the simulated machine, built by "npm run wasm", whose
// firmware turns the sea lion and lights the bumpers from the replay's events. The drawing lights
// the parts that fired and turns the sea lion. The tests of the module are skipped where it is not
// built.
import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { CardLink } from "../src/link/card-link";
import { ROTOR_STEPS } from "../src/sim/host";
import { lightsOptions, loadLights } from "../src/sim/lights";
import { parseRecording, serializeRecording, type Recording, type RunEntry } from "../src/sim/recording";
import { cardReplays, gameAt, gameAtEnd, listCardReplays, replayName } from "../src/sim/replays";
import { FLIPPER_STROKE } from "../src/sim/flippers";
import { flippersAt } from "../src/sim/run";
import { sources } from "../src/sources";
import { createState, loadModel, type State } from "../src/state";
import { Drawing } from "../src/ui/Drawing";
import { addLine, connection, port } from "../src/ui/machine/connection";
import { live } from "../src/ui/replays/live-state";
import type { TeensyPort } from "../src/link/web-serial";
import { ReplaysView, clock } from "../src/ui/replays/Replays";
import { cardItems, diskItems, fetched, openFiles, playItem, problem } from "../src/ui/replays/replays-state";
import { shown } from "../src/ui/studio/tabs/simulate/ball-state";
import { flashed, machine, paused, position, power, powerOff, replay, rotor, runMachine } from "../src/ui/studio/tabs/simulate/simulate-state";
import { bytes, FakeProgram } from "./fake-program";

const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);
const simulator = await loadLights();
const built = simulator !== null && typeof (simulator as unknown as Record<string, unknown>).hostStage === "function";
const model = loadModel(sources);

const until = async (done: () => boolean, ms = 10_000) => {
  for (let t = 0; t < ms && !done(); t += 10) await act(() => new Promise((r) => setTimeout(r, 10)));
  expect(done()).toBe(true);
};

// A replay as the machine writes it: the machine config, free play, a bumper and the drain, the sea
// lion turned a quarter, and the records of the game's phases and scores.
function machineReplay(events: RunEntry[] = []): Recording {
  return {
    format: "pinball-run",
    version: 1,
    firmware: "0.1.0 release f1ac42a",
    config: model.hw.configText,
    game: "free-play",
    seed: 7,
    events: [
      { at: 0, record: "phase", phase: "play" },
      { at: 200_000, type: "solenoidHit", source: 0, payload: 0 },
      { at: 200_000, record: "score", player: 0, score: 1_000 },
      { at: 400_000, type: "rotorMoved", source: 0, payload: ROTOR_STEPS / 4 },
      { at: 450_000, type: "rotorStopped", source: 0, payload: ROTOR_STEPS / 4 },
      { at: 600_000, record: "score", player: 0, score: 25_000_000_000 },
      ...events,
    ],
    lengthUs: 1_000_000,
    virtual: [],
  };
}

describe("a replay's records", () => {
  it("give the phase, the ball, the scores, the lost balls, the modes and the size limit up to a time", () => {
    const run: Pick<Recording, "events" | "lengthUs"> = {
      lengthUs: 900,
      events: [
        { at: 0, record: "phase", phase: "intro" },
        { at: 100, record: "phase", phase: "play" },
        { at: 100, record: "ball", player: 0, ball: 1 },
        { at: 200, record: "score", player: 1, score: 50 },
        { at: 300, record: "mode", mode: "multiball", outcome: "started" },
        { at: 300, record: "mode", mode: "frenzy", outcome: "started" },
        { at: 400, record: "mode", mode: "multiball", outcome: "completed" },
        { at: 500, record: "mode", mode: "frenzy", outcome: "failed" },
        { at: 600, record: "lost", count: 2 },
        { at: 700, type: "ballDrained", source: 0, payload: 1 },
        { at: 800, record: "limit" },
      ],
    };
    expect(gameAt(run, 0)).toEqual({ phase: "intro", player: null, ball: null, scores: [], lost: 0, modes: [], completed: [], limit: false });
    expect(gameAt(run, 300)).toMatchObject({ phase: "play", player: 0, ball: 1, scores: [0, 50], modes: ["multiball", "frenzy"] });
    expect(gameAt(run, 450)).toMatchObject({ modes: ["frenzy"], completed: ["multiball"] });
    expect(gameAtEnd(run)).toMatchObject({ modes: [], completed: ["multiball"], lost: 2, limit: true });
  });

  it("raise a bat while its flipper button is held and let it fall once let go, at the pace of the ball's physics", () => {
    const up = FLIPPER_STROKE.up * 1e6;
    const down = FLIPPER_STROKE.down * 1e6;
    const run = {
      events: [
        { at: 1_000_000, type: "flipperButton", source: 0, payload: 1 },
        { at: 1_000_000 + up / 2, type: "solenoidHit", source: 0, payload: 0 },
        { at: 2_000_000, type: "flipperButton", source: 0, payload: 0 },
        { at: 3_000_000, type: "flipperButton", source: 1, payload: 1 },
      ] as RunEntry[],
    };
    expect(flippersAt(run, 0)).toEqual({ left: 0, right: 0 });
    expect(flippersAt(run, 1_000_000 + up / 2).left).toBeCloseTo(-FLIPPER_STROKE.angle / 2);
    expect(flippersAt(run, 1_500_000)).toEqual({ left: -FLIPPER_STROKE.angle, right: 0 });
    expect(flippersAt(run, 2_000_000 + down / 4).left).toBeCloseTo(-FLIPPER_STROKE.angle * 0.75);
    expect(flippersAt(run, 2_500_000).left).toBeCloseTo(0);
    expect(flippersAt(run, 4_000_000)).toEqual({ left: 0, right: FLIPPER_STROKE.angle });
  });

  it("read a time as minutes, seconds and tenths", () => {
    expect(clock(0)).toBe("0:00.0");
    expect(clock(1_250_000)).toBe("0:01.2");
    expect(clock(61_900_000)).toBe("1:01.9");
  });
});

describe("the replays on the card", () => {
  it("are the files of /replays named after a game and a number of six digits, the newest first", () => {
    expect(replayName("free-play-000042.run.json")).toEqual({ game: "free-play", number: 42 });
    expect(replayName("star-hunt-2-000007.run.json")).toEqual({ game: "star-hunt-2", number: 7 });
    for (const name of ["free-play-42.run.json", "free-play-000042.json", "notes.txt"]) expect(replayName(name)).toBeNull();
    const list = cardReplays([
      { name: "free-play-000002.run.json", dir: false, bytes: 20 },
      { name: "star-000010.run.json", dir: false, bytes: 30 },
      { name: "old-000003.run.json", dir: true, bytes: 0 },
      { name: "free-play-000001.run.json", dir: false, bytes: 10 },
    ]);
    expect(list.map((r) => [r.path, r.number, r.bytes])).toEqual([
      ["/replays/star-000010.run.json", 10, 30],
      ["/replays/free-play-000002.run.json", 2, 20],
      ["/replays/free-play-000001.run.json", 1, 10],
    ]);
  });

  it("are none on a card without the folder, and read over the card service", async () => {
    const program = new FakeProgram();
    program.files.set("/config.yml", bytes("a: 1\n"));
    const link = new CardLink(program);
    expect(await listCardReplays(link)).toEqual([]);
    program.files.set("/replays/free-play-000001.run.json", bytes("{}"));
    expect((await listCardReplays(link)).map((r) => r.game)).toEqual(["free-play"]);
  });
});

describe("the drawing", () => {
  let root: HTMLElement;
  beforeEach(() => {
    root = document.createElement("div");
    document.body.appendChild(root);
  });
  afterEach(() => {
    act(() => render(null, root));
    root.remove();
  });

  it("lights the parts that fired and turns the sea lion about its pivot from where it rests", () => {
    const state = createState(model);
    const draw = (fired: string[], radians: number) =>
      act(() => render(<Drawing model={model} state={state} fired={new Set(fired)} turned={[{ id: "sea-lion", pivot: [120.43, 169.65], radians }]} />, root));
    draw(["bumper-1"], Math.PI / 2);
    const seaLion = root.querySelector('[id="sea-lion"]')!;
    const rest = seaLion.getAttribute("data-rest")!;
    expect(rest).toContain("rotate(36.6)");
    expect(seaLion.getAttribute("transform")).toBe(`rotate(90.00 120.43 169.65) ${rest}`);
    expect(root.querySelector('[id="bumper-1"]')!.classList.contains("sim-fired")).toBe(true);
    draw([], 0);
    expect(seaLion.getAttribute("transform")).toBe(`rotate(0.00 120.43 169.65) ${rest}`);
    expect(root.querySelectorAll(".sim-fired")).toHaveLength(0);
  });
});

describe.runIf(built)("the Replays view", () => {
  let root: HTMLElement;
  let state: State;
  let program: FakeProgram;

  beforeEach(async () => {
    vi.stubGlobal("fetch", vi.fn(async () => new Response(null, { status: 404 })));
    program = new FakeProgram();
    program.files.set("/replays/free-play-000001.run.json", bytes(serializeRecording(machineReplay())));
    program.files.set("/replays/free-play-000002.run.json", bytes(serializeRecording(machineReplay([{ at: 900_000, record: "phase", phase: "stopped" }]))));
    program.files.set("/replays/notes.txt", bytes("x"));
    // the machine runs only as far as a test runs it, since the page's frames would run it on by
    // the computer's speed and carry the clock past what a test reads
    vi.stubGlobal("requestAnimationFrame", vi.fn(() => 0));
    vi.stubGlobal("cancelAnimationFrame", vi.fn());
    root = document.createElement("div");
    document.body.appendChild(root);
    state = createState(model);
    state.threeD.value = false;
    state.view.value = "replays";
    act(() => render(<ReplaysView model={model} state={state} />, root));
  });

  afterEach(() => {
    act(() => render(null, root));
    root.remove();
    connection.value = null;
    cardItems.value = [];
    diskItems.value = [];
    vi.unstubAllGlobals();
  });

  const $ = (sel: string) => root.querySelector(sel);
  // Runs the replay that plays to a time in µs since its game started, with the view's clock held.
  const runTo = (us: number) => {
    paused.value = true;
    act(() => runMachine(machine.value!, Math.round((us - position.value) / 1000), model, state));
  };
  const rows = (pane: string) => [...root.querySelectorAll(`[data-testid=replays-${pane}] .replays-item`)] as HTMLButtonElement[];

  it("lists the card's replays newest first once the Teensy is linked, each fetched and played once picked", async () => {
    expect($("[data-testid=replays-card]")!.textContent).toContain("Not connected");
    await act(() => {
      connection.value = { link: new CardLink(program), close: async () => {} };
    });
    await until(() => rows("card").length === 2);
    expect(rows("card").map((r) => r.dataset.key)).toEqual(["card:/replays/free-play-000002.run.json", "card:/replays/free-play-000001.run.json"]);
    expect(rows("card")[0]!.textContent).toContain("#2");
    expect(rows("card")[0]!.textContent).toMatch(/[0-9.]+ KB$/);
    // Follow is offered once the Teensy is linked
    expect(($("[data-action=replays-live]") as HTMLButtonElement).disabled).toBe(false);

    await act(async () => rows("card")[0]!.click());
    await until(() => replay.value !== null && power.value === "on");
    expect(problem.value).toBeNull();
    expect(program.commands.filter((c) => c.startsWith("CARD GET"))).toHaveLength(1);
    // the row then holds the replay's length and its final score
    expect(rows("card")[0]!.textContent).toContain("0:01.0");
    expect(rows("card")[0]!.textContent).toContain("P1 25,000,000,000");
    expect($("[data-testid=replays-title]")!.textContent).not.toBe("No replay");
    expect($("[data-action=replays-play]")!.textContent).toContain("Pause");

    // the firmware plays the replay's events: the bumper lights and the sea lion turns, and no ball shows
    runTo(250_000);
    expect(flashed.value.has("bumper-1")).toBe(true);
    expect($("[data-testid=replays-score-0]")!.textContent).toBe("1,000");
    runTo(650_000);
    expect(rotor.value).toBe(ROTOR_STEPS / 4);
    expect(shown.value.ball).toBeNull();
    expect($("[data-testid=replays-score-0]")!.textContent).toBe("25,000,000,000");
    expect($("[data-testid=replays-time]")!.textContent).toBe(clock(position.value));

    // the clock stops at the replay's end, and Play starts it again from the start
    paused.value = false;
    act(() => runMachine(machine.value!, 400, model, state));
    expect(position.value).toBeGreaterThanOrEqual(1_000_000);
    expect(paused.value).toBe(true);
    expect($("[data-testid=replays-phase]")!.textContent).toBe("stopped");
    await act(async () => ($("[data-action=replays-play]") as HTMLButtonElement).click());
    await until(() => !paused.value && position.value < 100_000);
    expect(rotor.value).toBe(0);
  }, 60_000);

  it("plays a run opened from a file, and names the mistake of a file that is no run", async () => {
    const run = machineReplay();
    run.firmware = "9.9.9 debug 0000000";
    await act(() => openFiles([new File([serializeRecording(run)], "mine.run.json"), new File(["{"], "broken.run.json")]));
    await until(() => replay.value !== null && power.value === "on");
    expect(rows("disk").map((r) => r.textContent)).toEqual([expect.stringContaining("mine.run.json"), expect.stringContaining("not JSON")]);
    // the replay's firmware differs from the Arcade's
    expect($("[data-testid=replays-header] .replays-differs")!.textContent).toBe("9.9.9 debug 0000000");
    await act(async () => rows("disk")[1]!.click());
    expect($("[data-testid=replays-problem]")!.textContent).toContain("not JSON");
  }, 60_000);

  it("names a game the firmware does not carry", async () => {
    const run = machineReplay();
    run.game = "no-such-game";
    const read = parseRecording(serializeRecording(run));
    expect("run" in read).toBe(true);
    await act(() => openFiles([new File([serializeRecording(run)], "other.run.json")]));
    await until(() => problem.value !== null);
    expect($("[data-testid=replays-problem]")!.textContent).toContain("no-such-game");
  }, 60_000);

  const link = () =>
    act(() => {
      connection.value = { link: new CardLink(program), close: async () => {} };
    });

  it("tells how far a replay of the card has loaded", async () => {
    await link();
    await until(() => rows("card").length === 2);
    const seen: ({ bytes: number; total: number } | null)[] = [];
    const stop = fetched.subscribe((f) => seen.push(f));
    await act(async () => rows("card")[1]!.click());
    await until(() => replay.value !== null);
    stop();
    const total = program.files.get("/replays/free-play-000001.run.json")!.length;
    expect(seen.at(1)).toEqual({ bytes: 0, total });
    expect(seen).toContainEqual({ bytes: total, total });
    expect(seen.at(-1)).toBeNull();
  }, 60_000);

  it("deletes a replay from the card once confirmed, and names the refusal for the one a game writes", async () => {
    await link();
    await until(() => rows("card").length === 2);
    const asked = vi.fn(() => false);
    vi.stubGlobal("confirm", asked);
    const deletes = () => [...root.querySelectorAll("[data-testid=replays-card] [data-action=replays-delete]")] as HTMLButtonElement[];
    await act(async () => deletes()[1]!.click());
    expect(asked).toHaveBeenCalledWith("Delete free-play-000001.run.json from the card? This cannot be undone.");
    expect(program.files.has("/replays/free-play-000001.run.json")).toBe(true);
    asked.mockReturnValue(true);
    await act(async () => deletes()[1]!.click());
    await until(() => rows("card").length === 1);
    expect(program.files.has("/replays/free-play-000001.run.json")).toBe(false);
    program.guarded.add("/replays/free-play-000002.run.json");
    await act(async () => deletes()[0]!.click());
    await until(() => problem.value !== null);
    expect($("[data-testid=replays-problem]")!.textContent).toContain("the running game uses the path");
    expect(rows("card")).toHaveLength(1);
  }, 60_000);

  it("follows the game the machine runs from the bytes of its replay so far, then from each entry, starts over from an entry it would play late and asks again on a new connection", async () => {
    await link();
    const sent: string[] = [];
    port.value = { link: connection.value!.link, send: async (t: string) => void sent.push(t) } as unknown as TeensyPort;
    const say = (text: string) => act(() => addLine({ t: Date.now(), dir: "in", text }));
    // the machine has written the game up to the sea lion's stop at 0.45 s
    const path = "/replays/free-play-000001.run.json";
    const file = new TextDecoder().decode(program.files.get(path)!);
    const bytesSoFar = file.indexOf(",\n", file.indexOf('"rotorStopped"'));
    await act(async () => ($("[data-action=replays-live]") as HTMLButtonElement).click());
    expect(sent).toEqual(["REPLAY WATCH"]);
    expect($("[data-action=replays-live]")!.textContent).toContain("Stop");

    say(`REPLAY FILE ${path} ${bytesSoFar}`);
    // an entry that comes while the join runs plays once it has
    say(`REPLAY ENTRY {"at":600000,"type":"rotorMoved","source":0,"payload":${ROTOR_STEPS / 2}}`);
    await until(() => live.value.state === "live");
    paused.value = true;
    expect(replay.value!.live).toBeDefined();
    // the join played the file to its end, short of the entry that came meanwhile
    expect(position.value).toBeGreaterThanOrEqual(450_000);
    expect(position.value).toBeLessThanOrEqual(550_000);
    expect(rotor.value).toBe(ROTOR_STEPS / 4);
    expect($("[data-testid=replays-live-state]")!.textContent).toBe("Live");
    // the clock of a live replay offers no play, start or seek
    expect(($("[data-action=replays-play]") as HTMLButtonElement).disabled).toBe(true);
    expect(($("[data-action=replays-seek]") as HTMLInputElement).disabled).toBe(true);

    say('REPLAY ENTRY {"at":610000,"record":"score","player":0,"score":7000}');
    say('REPLAY ENTRY {"at":620000,"type":"flipperButton","source":1,"payload":1}');
    say("REPLAY TIME 700000");
    act(() => runMachine(machine.value!, 200, model, state));
    expect(rotor.value).toBe(ROTOR_STEPS / 2);
    expect($("[data-testid=replays-score-0]")!.textContent).toBe("7,000");
    // the right bat stands up while its button is held
    expect(shown.value.turned.find((t) => t.id === "flipper-right-bat")!.radians).toBeCloseTo(FLIPPER_STROKE.angle);

    // an entry the module's time has passed asks the machine to start over
    say('REPLAY ENTRY {"at":100000,"type":"solenoidHit","source":0,"payload":0}');
    expect(sent).toEqual(["REPLAY WATCH", "REPLAY WATCH"]);
    expect(live.value.state).toBe("joining");

    // the game's stop plays the replay to its length
    say(`REPLAY FILE ${path} ${bytesSoFar}`);
    await until(() => live.value.state === "live");
    say("REPLAY END 800000");
    expect(live.value.state).toBe("ended");
    expect(replay.value!.run.lengthUs).toBe(800_000);
    expect(replay.value!.run.cut).toBeUndefined();

    say("REPLAY IDLE");
    expect($("[data-testid=replays-live-state]")!.textContent).toBe("No game is being recorded");
    say("REPLAY FAIL unknown command");
    expect($("[data-testid=replays-live-state]")!.textContent).toBe("unknown command");

    // a Teensy that restarts forgets the watch, so Follow waits and asks again on the new connection
    const cardLink = connection.value!.link;
    await act(() => {
      connection.value = null;
    });
    expect($("[data-testid=replays-live-state]")!.textContent).toBe("Waiting for the Teensy to return");
    const asked = sent.length;
    await act(() => {
      connection.value = { link: cardLink, close: async () => {} };
    });
    expect(sent.slice(asked)).toEqual(["REPLAY WATCH"]);
    expect(live.value.state).toBe("joining");
    say(`REPLAY FILE ${path} ${bytesSoFar}`);
    await until(() => live.value.state === "live");

    await act(async () => ($("[data-action=replays-live]") as HTMLButtonElement).click());
    expect(sent.at(-1)).toBe("REPLAY STOP");
    expect(live.value.state).toBe("off");
    expect(replay.value!.live).toBeUndefined();
    port.value = null;
  }, 60_000);

  it("switches the machine off as the view goes", async () => {
    await act(() => playItem("none"));
    await act(() => openFiles([new File([serializeRecording(machineReplay())], "a.run.json")]));
    await until(() => power.value === "on");
    act(() => render(null, root));
    expect(power.value).toBe("off");
    expect(replay.value).toBeNull();
    powerOff();
  }, 60_000);
});
