// A run of a game: the recording's file with its ball track, the recorder, and the event feed of the module, built by
// "npm run wasm", which plays a run back so that the firmware takes the same events at the same
// times and shows the same screen. The tests of the module are skipped where it is not built.
import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { describe, expect, it } from "vitest";
import { laterUs, nowUs, spanUs, type LoggedEvent } from "../src/sim/feed";
import { lightsOptions, loadLights, readChains } from "../src/sim/lights";
import { isDriverEvent, parseRecording, readSetup, RUN_FORMAT, RUN_VERSION, serializeRecording, settingsText, type Recording, type RunSetup } from "../src/sim/recording";
import { ballAt, Recorder, runFast, runToGame, startPlayback, TRACK_PERIOD_US, virtualSum, type RunModule } from "../src/sim/run";
import { sources } from "../src/sources";

const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);
const probe = (await loadLights()) as unknown as Partial<RunModule> | null;
const built = typeof probe?.feedEvent === "function";

const run = (over: Partial<Recording> = {}): Recording => ({
  format: RUN_FORMAT,
  version: RUN_VERSION,
  firmware: "0.1.0 release",
  config: "lamps: {}\n",
  game: "free-play",
  seed: 7,
  lengthUs: 5000,
  events: [
    { at: 1000, type: "toggleSwitched", source: 0, payload: 1 },
    { at: 3000, type: "solenoidHit", source: 2, payload: 0 },
  ],
  virtual: [{ at: 2000, feature: "spinner", value: 1 }],
  ...over,
});

describe("a run's file", () => {
  it("reads back what it wrote", () => {
    const text = serializeRecording(run());
    expect(parseRecording(text)).toEqual({ run: run() });
    // one event to a line
    expect(text.split("\n").filter((l) => l.includes('"type"'))).toHaveLength(2);
  });

  it("names the first mistake", () => {
    const bad = (r: object) => (parseRecording(JSON.stringify(r)) as { error: string }).error;
    expect(bad({ format: "other" })).toMatch(/not a run/);
    expect(bad({ ...run(), version: 2 })).toMatch(/version 2/);
    expect(bad({ ...run(), seed: -1 })).toMatch(/seed/);
    expect(bad({ ...run(), events: [{ at: 5, type: "nothing", source: 0, payload: 0 }] })).toMatch(/no driver event nothing/);
    expect(bad({ ...run(), events: [{ at: 0, type: "touchDown", source: 300, payload: 0 }] })).toMatch(/source/);
    expect(bad({ ...run(), virtual: [{ at: 0, feature: "jet", value: 1 }] })).toMatch(/virtual record 0/);
    expect((parseRecording("{") as { error: string }).error).toMatch(/not JSON/);
  });

  it("takes the game's records among the events, in the host's order, and checks the order of driver events only", () => {
    const events: Recording["events"] = [
      { at: 0, record: "phase", phase: "play" },
      { at: 1000, type: "toggleSwitched", source: 0, payload: 1 },
      { at: 3000, type: "solenoidHit", source: 2, payload: 0 },
      { at: 2000, record: "score", player: 0, score: 500 },
      { at: 4000, record: "lost", count: 1 },
      { at: 4500, record: "limit" },
      { at: 4600, record: "mode", mode: "bowling", outcome: "started" },
      { at: 4700, record: "ball", player: 0, ball: 2 },
      { at: 5000, record: "phase", phase: "post_game" },
    ];
    expect(parseRecording(serializeRecording(run({ events })))).toEqual({ run: run({ events }) });
    const bad = (e: object) => (parseRecording(JSON.stringify(run({ events: [e as Recording["events"][number]] }))) as { error: string }).error;
    expect(bad({ at: 0, record: "jackpot" })).toMatch(/no game record jackpot/);
    expect(bad({ at: 0, record: "phase", phase: "tilt" })).toMatch(/phase record/);
    expect(bad({ at: 0, record: "score", player: 0 })).toMatch(/score record/);
    expect(bad({ at: 0, record: "score", player: 0, score: -1 })).toMatch(/score record/);
    const high = run({ events: [{ at: 0, record: "score", player: 0, score: 2 ** 40 }] });
    expect(parseRecording(serializeRecording(high))).toEqual({ run: high });
  });

  it("writes the header, the events, the length, then virtual play's records, as the machine streams them", () => {
    const keys = (text: string) => [...text.matchAll(/^ {2}"(\w+)":/gm)].map((m) => m[1]);
    const head = ["format", "version", "firmware", "config", "game", "seed", "events", "lengthUs"];
    expect(keys(serializeRecording(run({ virtual: [] })))).toEqual(head);
    expect(keys(serializeRecording(run()))).toEqual([...head, "virtual"]);
    expect(keys(serializeRecording(run({ virtual: [], ball: [{ at: 0 }] })))).toEqual([...head, "virtual", "ball"]);
    expect(parseRecording(serializeRecording(run({ virtual: [] })))).toEqual({ run: run({ virtual: [] }) });
  });

  it("writes a run's setup after its game and reads it back, and names a setup that is none", () => {
    const keys = (text: string) => [...text.matchAll(/^ {2}"(\w+)":/gm)].map((m) => m[1]);
    const setup: RunSetup = { options: { play: "race" }, settings: { level: "hard", balls: 5 } };
    const text = serializeRecording(run({ virtual: [], setup }));
    expect(keys(text).slice(0, 7)).toEqual(["format", "version", "firmware", "config", "game", "setup", "seed"]);
    expect(parseRecording(text)).toEqual({ run: run({ virtual: [], setup }) });
    const broken = text.replace('"balls":5', '"balls":5.5');
    expect(parseRecording(broken)).toEqual({ error: "setup is not {options, settings}" });
    expect(readSetup(JSON.stringify(setup))).toEqual(setup);
    expect([readSetup(""), readSetup("{"), readSetup('{"options":[]}')]).toEqual([undefined, undefined, undefined]);
  });

  it("writes a setup as the game's settings file, the settings first, then the picked choices", () => {
    const setup: RunSetup = { options: { play: "race", level: "hard" }, settings: { balls: 5, music: "off" } };
    expect(settingsText(setup)).toBe("balls: 5\nmusic: off\noptions:\n  play: race\n  level: hard\n");
    expect(settingsText({ options: {}, settings: { balls: 3 } })).toBe("balls: 3\n");
    expect(settingsText({ options: {}, settings: {} })).toBe("");
  });

  it("reads the replay the machine writes, whole and cut, and writes it back to the letter", () => {
    // the replay the firmware's recorder test expects, without the carriage returns of a Windows checkout
    const machine = readFileSync(resolve("../../firmware/tests/test_replay-recorder/replay.run.json"), "utf8").replaceAll("\r", "");
    const read = parseRecording(machine) as { run: Recording };
    expect(read.run.events).toHaveLength(9);
    expect(read.run.virtual).toEqual([]);
    expect(serializeRecording(read.run)).toBe(machine);
    const cut = parseRecording(machine.slice(0, machine.indexOf('"ballDrained"'))) as { run: Recording };
    expect([cut.run.cut, cut.run.events.length, cut.run.lengthUs]).toEqual([true, 6, 900]);
  });

  it("keeps driver events in the host's order where one driver stamped earlier than the event before", () => {
    const events: Recording["events"] = [run().events[1], run().events[0]];
    expect(parseRecording(serializeRecording(run({ events })))).toEqual({ run: run({ events }) });
  });

  it("reads a file cut off inside its events up to its last whole line, and marks the run as cut", () => {
    const text = serializeRecording(run({ virtual: [] }));
    const cut = text.slice(0, text.indexOf('"solenoidHit"') + 6);
    const read = parseRecording(cut) as { run: Recording };
    expect(read.run.cut).toBe(true);
    expect(read.run.events).toEqual([run().events[0]]);
    expect(read.run.lengthUs).toBe(1000);
    expect(read.run.game).toBe("free-play");
    // a file cut inside its header is no run
    expect((parseRecording(text.slice(0, text.indexOf('"seed"'))) as { error: string }).error).toMatch(/not JSON/);
  });

  it("reads back a ball track, a sample to a line, and leaves a run without one without one", () => {
    const ball = [
      { at: 0, x: 224.4, y: 201.7, z: 4.5, left: 0, right: 0 },
      { at: 16_667, x: 224.4, y: 190.25, z: 4.5, left: 0.84, right: -0.84 },
      { at: 33_334 },
    ];
    const text = serializeRecording(run({ ball }));
    expect(parseRecording(text)).toEqual({ run: run({ ball }) });
    expect(text.split("\n").filter((l) => l.includes('"at": 16667') || l.includes('"at":16667'))).toHaveLength(1);
    expect(serializeRecording(run())).not.toContain('"ball"');
    expect("ball" in (parseRecording(serializeRecording(run())) as { run: Recording }).run).toBe(false);
  });

  it("names a ball sample that is neither a place nor the ball's leaving", () => {
    const bad = (ball: unknown) => parseRecording(JSON.stringify({ ...run(), ball }));
    expect(bad({})).toEqual({ error: "ball is not a list" });
    expect(bad([{ at: 10, x: 1, y: 2 }])).toEqual({ error: "ball sample 0 is neither {at} nor {at, x, y, z, left, right}" });
    expect(bad([{ at: 10 }, { at: 5 }])).toEqual({ error: "ball sample 1: at is not a count after the sample before it" });
  });

  it("takes a run without virtual records as one with none", () => {
    const { virtual: _, ...plain } = run();
    expect(parseRecording(JSON.stringify(plain))).toEqual({ run: { ...run(), virtual: [] } });
  });
});

describe("the clock's arithmetic", () => {
  it("counts spans across the wrap of the module's 32-bit µs", () => {
    expect(spanUs(2 ** 32 - 500, 1500)).toBe(2000);
    expect(laterUs(2 ** 32 - 500, 2000)).toBe(1500);
    expect(nowUs({ nowMs: () => 4_294_968 })).toBe(704);
  });
});

describe("the recorder", () => {
  it("keeps each event at its time since the game started, the run's virtual records beside them", () => {
    const r = new Recorder({ firmware: "f", config: "c", game: "free-play", seed: 1 }, 2 ** 32 - 1000);
    const at = (time: number, type: LoggedEvent["type"] = "ballDrained"): LoggedEvent => ({ time, type, source: 0, payload: 0 });
    // an event stamped before the start that the host took after it plays at the start
    r.take([at(2 ** 32 - 1500), at(500), at(1000, "toggleSwitched")]);
    r.note("spinner", 2, 3000);
    const done = r.finish(9000);
    expect(done.events.filter(isDriverEvent).map((e) => [e.at, e.type])).toEqual([
      [0, "ballDrained"],
      [1500, "ballDrained"],
      [2000, "toggleSwitched"],
    ]);
    expect(done.lengthUs).toBe(10_000);
    expect(virtualSum(done, "spinner", 4000)).toBe(2);
    expect(virtualSum(done, "spinner", 3999)).toBe(0);
  });
});

describe("the ball track", () => {
  const place = (x: number) => ({ x, y: 300, z: 4.5, left: 0.1, right: -0.1 });

  it("samples the ball 60 times a second, and its leaving the table at once", () => {
    const r = new Recorder({ firmware: "f", config: "c", game: "free-play", seed: 1 }, 1_000_000);
    // one pass a millisecond for 50 ms, the ball moving a millimeter a pass
    for (let ms = 0; ms < 50; ++ms) r.sample(place(100 + ms), 1_000_000 + ms * 1000);
    r.sample(null, 1_050_500);
    r.sample(null, 1_060_000);
    const track = r.finish(1_100_000).ball!;
    expect(track.map((b) => b.at)).toEqual([0, 17_000, 34_000, 50_500]);
    expect(track.map((b) => b.x)).toEqual([100, 117, 134, undefined]);
    expect(track[1]!.at - track[0]!.at).toBeGreaterThanOrEqual(TRACK_PERIOD_US);
  });

  it("leaves a run in which no ball rolled without a track", () => {
    const r = new Recorder({ firmware: "f", config: "c", game: "free-play", seed: 1 }, 0);
    r.sample(null, 1000);
    expect(r.finish(5000).ball).toBeUndefined();
  });

  it("gives the place of the last sample at or before a time, and none before the track, after the ball left or without one", () => {
    const ball = [
      { at: 1000, ...place(10) },
      { at: 17_667, ...place(20) },
      { at: 30_000 },
      { at: 40_000, ...place(30) },
    ];
    expect(ballAt({ ball }, 999)).toBeNull();
    expect(ballAt({ ball }, 1000)).toEqual(place(10));
    // between two samples the earlier one holds, no place is made up
    expect(ballAt({ ball }, 17_666)).toEqual(place(10));
    expect(ballAt({ ball }, 20_000)).toEqual(place(20));
    expect(ballAt({ ball }, 35_000)).toBeNull();
    expect(ballAt({ ball }, 1e9)).toEqual(place(30));
    expect(ballAt({}, 20_000)).toBeNull();
    expect(ballAt({ ball: [] }, 20_000)).toBeNull();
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

// a game of the card with an option and a setting, whose high choice makes a bumper hit score more
const POINTS: Record<string, string> = {
  "game.yml": [
    "format: 1",
    "title: Points",
    "settings:",
    "  level: {label: Level, default: easy, options: [easy, hard]}",
    "variables: {score: 0, points: 10}",
    "options:",
    "  points:",
    "    label: POINTS",
    "    choices:",
    "      low: {label: LOW}",
    "      high: {label: HIGH, set: {points: 100}}",
  ].join("\n"),
  "modes/base.yml": ["priority: 0", "runs: play", "on:", "  bumper_hit: [score += points]"].join("\n"),
};
const putPoints = (m: { cardFile(path: string, bytes: Uint8Array): void }) => {
  for (const [path, text] of Object.entries(POINTS)) m.cardFile(`/games/points/${path}`, new TextEncoder().encode(text));
};

describe.runIf(built)("the module's event feed", () => {
  const FILM = { path: "/video/intro.rgb", bytes: new Uint8Array(320 * 240 * 2 * 20) };
  const config = sources.configYml;

  async function fresh(): Promise<RunModule> {
    const m = (await loadLights()) as unknown as RunModule;
    expect(m.setUp(config)).toBe(true);
    expect(m.screenBegin()).toBe(true);
    m.cardFile(FILM.path, FILM.bytes);
    m.screenScene("host");
    return m;
  }

  const pixels = (m: RunModule) => Array.from(m.screenPixels()).join(",");
  const lamps = (m: RunModule) => readChains(m).map((c) => Array.from(c).join(",")).join("|");

  it("publishes a fed event in the pass that reaches its time, with the time it was fed with", async () => {
    const m = await fresh();
    const start = runToGame(m, "free-play", 1);
    expect(start).not.toBeNull();
    m.dispatched();
    expect(m.feedEvent("ballDrained", 0, 0, laterUs(start!, 2500))).toBe(true);
    expect(m.feedEvent("nothing" as never, 0, 0, 0)).toBe(false);
    m.step(2);
    expect(m.dispatched().events).toEqual([]);
    expect(m.feedPending()).toBe(1);
    m.step(1);
    expect(m.dispatched().events).toEqual([{ time: laterUs(start!, 2500), type: "ballDrained", source: 0, payload: 0 }]);
    expect(m.feedPending()).toBe(0);
  });

  it("keeps the order fed for events of one time, and pulls a bumper's coil with its hit", async () => {
    const m = await fresh();
    const start = runToGame(m, "free-play", 1)!;
    m.dispatched();
    m.coilPulls();
    const t = laterUs(start, 1000);
    m.feedEvent("rotorMoved", 0, 7, t);
    m.feedEvent("solenoidHit", 1, 0, t);
    m.feedEvent("rotorStopped", 0, 7, t);
    m.step(1);
    expect(m.dispatched().events.map((e) => e.type)).toEqual(["rotorMoved", "solenoidHit", "rotorStopped"]);
    expect(m.coilPulls().map((p) => p.coil)).toEqual([1]);
    expect(m.firmwareVersion()).toMatch(/^\d+\.\d+\.\d+ (debug|release) [0-9a-f]{7}(-dirty)?$/);
    expect(m.contactsArmed()).toBe(true);
  });

  it("plays a recorded run back on a fresh module to the same events and the same screen", async () => {
    // the run: free play scores each move of the toggle switch, and the sea lion turns
    const a = await fresh();
    const startA = runToGame(a, "free-play", 3)!;
    a.dispatched();
    const rec = new Recorder({ firmware: a.firmwareVersion(), config, game: "free-play", seed: 3 }, startA);
    const inputs: [number, Parameters<RunModule["driverEvent"]>][] = [
      [400, ["toggleSwitched", 0, 1]],
      [900, ["rotorMoved", 0, 1024]],
      [901, ["rotorStopped", 0, 1024]],
      [1700, ["toggleSwitched", 0, 0]],
    ];
    let t = 0;
    for (const [ms, args] of inputs) {
      runFast(a, ms - t, (e) => rec.take(e));
      a.driverEvent(...args);
      t = ms;
    }
    runFast(a, 3000 - t, (e) => rec.take(e));
    const recorded = rec.finish(nowUs(a));
    expect(recorded.events.filter(isDriverEvent).map((e) => e.type)).toEqual(["toggleSwitched", "rotorMoved", "rotorStopped", "toggleSwitched"]);

    // the playback, from the file's text
    const read = parseRecording(serializeRecording(recorded));
    if (!("run" in read)) throw new Error(read.error);
    const b = await fresh();
    const startB = runToGame(b, read.run.game, read.run.seed)!;
    expect(startPlayback(b, read.run, startB)).toBe(true);
    const again = new Recorder({ firmware: "", config: "", game: "", seed: 0 }, startB);
    runFast(b, 3000, (e) => again.take(e));
    expect(again.finish(nowUs(b)).events).toEqual(recorded.events);
    expect(pixels(b)).toBe(pixels(a));
    expect(startPlayback(b, { ...read.run, game: "no-such-game" }, startB)).toBe(false);
  });

  it("starts a game with a run's setup, which the module gives back as a replay's header names it", async () => {
    const setup: RunSetup = { options: { points: "high" }, settings: { level: "hard" } };
    const a = await fresh();
    putPoints(a);
    expect(runToGame(a, "points", 1, setup)).not.toBeNull();
    expect(a.hostGame()).toBe("points");
    expect(readSetup(a.hostSetup())).toEqual(setup);
    // a run without a setup plays the settings the card holds, here the defaults
    const b = await fresh();
    putPoints(b);
    expect(runToGame(b, "points", 1)).not.toBeNull();
    expect(readSetup(b.hostSetup())).toEqual({ options: { points: "low" }, settings: { level: "easy" } });
  });

  it("plays a run of a game of the card back with its seed to the same lamps", async () => {
    // the run: a bumper hit, which lights one of the three lanes as the seed draws
    const a = await fresh();
    putLanes(a);
    const startA = runToGame(a, "lanes", 11)!;
    expect(a.hostGame()).toBe("lanes");
    a.dispatched();
    const rec = new Recorder({ firmware: a.firmwareVersion(), config, game: a.hostGame(), seed: 11 }, startA);
    runFast(a, 2000, (e) => rec.take(e));
    expect(a.contactClosed(0)).toBe(true);
    runFast(a, 300, (e) => rec.take(e));
    const recorded = rec.finish(nowUs(a));
    expect(recorded.events.filter(isDriverEvent).map((e) => e.type)).toEqual(["solenoidHit"]);

    // the playback on a fresh module, whose card holds the game as well
    const b = await fresh();
    putLanes(b);
    const startB = runToGame(b, recorded.game, recorded.seed)!;
    expect(startPlayback(b, recorded, startB)).toBe(true);
    runFast(b, 2300);
    expect(lamps(b)).toBe(lamps(a));

    // the same hit with another seed lights another lane
    const c = await fresh();
    putLanes(c);
    expect(startPlayback(c, recorded, runToGame(c, recorded.game, 12345)!)).toBe(true);
    runFast(c, 2300);
    expect(lamps(c)).not.toBe(lamps(a));
  });
});
