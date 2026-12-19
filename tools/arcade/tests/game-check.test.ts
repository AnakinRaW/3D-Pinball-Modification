// Reads games with the firmware's loader and the interpreter's check, built by "npm run wasm", as the
// machine reads a game of the card, and checks the words the rules view draws them with. Skipped
// where the module is not built.
import { execFileSync } from "node:child_process";
import { existsSync, mkdirSync, mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { describe, expect, it } from "vitest";
import { readGame } from "../src/model/games";
import { checkGame, loadGameCheck, mistakesOf, problemLine } from "../src/sim/game-check";
import { lightsOptions } from "../src/sim/lights";
import { duration, objectSummary } from "../src/ui/GameRules";
import type { RuleObject } from "../src/sim/game-check";

const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);
const config = readFileSync(resolve("../../firmware/src/resources/config.yml"), "utf8");
const module = existsSync(wasm) ? await loadGameCheck(config) : null;
const built = module !== null && typeof module.checkGame === "function";

const freePlay = resolve("../../firmware/tests/test_game-loader/free-play");
const freePlayFiles = {
  "game.yml": readFileSync(join(freePlay, "game.yml"), "utf8"),
  "modes/play.yml": readFileSync(join(freePlay, "modes/play.yml"), "utf8"),
};

// a game with a goal and an option of two choices, the second keeping a list of times
const raceFiles = {
  "game.yml":
    "format: 1\ntitle: Race\nvariables:\n  score: 0\n  points: 10\nsettings:\n  bonus: {label: Bonus, default: 1, min: 1, max: 3}\n" +
    "goal:\n  reach: score >= 50\noptions:\n  play:\n    label: GAME\n    choices:\n      standard: {label: STANDARD}\n" +
    '      race: {label: RACE, about: "Reach 50 points.", high_scores: time, set: {points: 20}}\n',
  "modes/base.yml": "priority: 0\nruns: play\non:\n  bumper_hit: score += points * setting.bonus\n",
};

describe.skipIf(!built)("checkGame", () => {
  it("reads a sound game with its title and its rules", () => {
    const r = module!.checkGame("free-play", freePlayFiles);
    expect(mistakesOf(r)).toEqual([]);
    expect(r.title).toBe("FREE PLAY");
    expect(r.rules!.players).toBe(4);
    expect(r.rules!.variables.map((v) => [v.name, v.scope, v.start])).toEqual([
      ["score", "player", 0],
      ["points", "game", 1000],
    ]);
    const play = r.rules!.modes[0];
    expect(play).toMatchObject({ name: "play", priority: 0, slide: "play" });
    expect(play.lamps).toEqual([{ lamp: "perimeter_left", color: "rainbow", when: null, effect: "steady", with: null, periodMs: 0 }]);
    expect(play.handlers.map((h) => [h.event, h.actions])).toContainEqual(["screen_held", ["ball.end"]]);
  });

  it("reports a file's mistake with its place and draws no rules", () => {
    const r = module!.checkGame("broken", { "game.yml": "format: 1\ntitle: Broken\nplayers: 9\n" });
    expect(r.rules).toBeNull();
    expect(r.problems).toEqual([
      { file: "game.yml", line: 3, column: 1, text: '"9": a whole number from 1 to 4 expected', severity: "mistake", entry: null, also: null, seed: null },
    ]);
  });

  it("reports the check's mistakes against the machine config's lamps", () => {
    const r = module!.checkGame("lamps", {
      "game.yml": "format: 1\ntitle: Lamps\nvariables: {score: 0}\n",
      "modes/a.yml": "priority: 5\non:\n  screen_taped: score += 1\n  screen_held: lamp nowhere red\n",
    });
    expect(r.problems.map((p) => [p.file, p.line, p.text])).toEqual([
      ["modes/a.yml", 3, 'mode "a": event "screen_taped" unknown'],
      ["modes/a.yml", 4, '"lamp nowhere red": word unknown to the command at column 6'],
    ]);
  });

  it("draws every key of a mode and the objects no mode holds", () => {
    const r = module!.checkGame("full", {
      "game.yml":
        "format: 1\ntitle: Full\nplayers: 2\nballs: 3\nvariables:\n  score: 0\n  bonus: {value: 0, scope: ball}\n" +
        'shots:\n  lane: {event: "screen_tapped:0", stay: true}\ngroups:\n  lanes: [lane]\n',
      "modes/base.yml": "priority: 0\nruns: play\ncounters:\n  taps: {events: screen_tapped, target: 3}\non:\n  screen_held: ball.end\n",
      "modes/tally.yml": "priority: 40\nkind: bonus\ntimeout: 3s\non:\n  ball.ended: score += bonus * 100\n",
      "modes/jackpot.yml":
        "priority: 30\nstart_on: toggle_switched\nstop_on: screen_held\ntimeout: 20s\nonce: game\n" +
        "hurry:\n  bonus: {from: 500, to: 100, over: 20s}\non:\n  screen_tapped: {do: [score += bonus], take: true}\n",
    });
    expect(mistakesOf(r)).toEqual([]);
    const rules = r.rules!;
    expect(rules.objects.filter((o) => !o.machine).map((o) => `${o.kind}.${o.name}`)).toEqual(["shot.lane", "group.lanes"]);
    // the machine config's shots and groups stand in every game
    expect(rules.objects.find((o) => o.name === "sea_lion")).toMatchObject({ kind: "shot", event: "sea_lion_shot", machine: true });
    expect(rules.objects.find((o) => o.name === "top_lanes")).toMatchObject({ kind: "group", texts: ["lane_1", "lane_2", "lane_3"], machine: true });
    const mode = (name: string) => rules.modes.find((m) => m.name === name)!;
    expect(mode("tally")).toMatchObject({ bonus: true, timeoutMs: 3000 });
    expect(mode("jackpot")).toMatchObject({ once: true, startOn: ["toggle_switched"], stopOn: ["screen_held"] });
    expect(mode("jackpot").handlers[0]).toMatchObject({ event: "screen_tapped", take: true });
    expect(mode("jackpot").objects[0]).toMatchObject({ kind: "hurry", name: "bonus", from: 500, to: 100, ms: 20000 });
    expect(mode("base").objects[0]).toMatchObject({ kind: "counter", target: 3, texts: ["screen_tapped"] });
  });

  it("reads a game anew after another", () => {
    module!.checkGame("broken", { "game.yml": "title: x\n" });
    expect(mistakesOf(module!.checkGame("free-play", freePlayFiles))).toEqual([]);
  });

  it("gives the rule analysis's findings as warnings after a check without a mistake", () => {
    const r = module!.checkGame("free-play", freePlayFiles);
    const warning = r.problems.find((p) => p.text.includes('"points"'));
    expect(warning).toMatchObject({ file: "game.yml", severity: "warning", entry: "variable points", also: null, seed: null });
    expect(warning!.line).toBeGreaterThan(0);
  });

  it("plays a game with random events and repeats a run from its seed", () => {
    const a = module!.playGame("free-play", freePlayFiles, 5, 7);
    const b = module!.playGame("free-play", freePlayFiles, 5, 7);
    expect(a.runs).toBe(5);
    expect(a.spread).toEqual(b.spread);
    expect(a.spread!.find((s) => s.mode === "play")!.runs).toBe(5);
    expect(a.handlers!.length).toBeGreaterThan(0);
    for (const p of a.problems) expect(p.severity).toBe("warning");
  });

  it("gives a game's goal, its list and its options with what each choice sets", () => {
    const r = module!.checkGame("race", raceFiles);
    expect(mistakesOf(r)).toEqual([]);
    expect(r.rules!.goal).toMatchObject({ reach: "score >= 50", withinMs: 0, pauseOnDrain: false });
    expect(r.rules!.scores).toBe("score");
    expect(r.rules!.options.map((o) => [o.name, o.label, o.start, o.choices.map((c) => c.name)])).toEqual([["play", "GAME", 0, ["standard", "race"]]]);
    expect(r.rules!.options[0].choices[1]).toMatchObject({ label: "RACE", about: "Reach 50 points.", scores: "time", balls: null, goal: null, set: [{ variable: "points", value: 20 }] });
    expect(r.rules!.settings[0].shared).toBe(false);
  });

  it("plays the setup it is given and counts the games that reached its goal", () => {
    const standard = module!.playSetup("race", raceFiles, 5, 1, null);
    expect(standard.setup).toEqual({ options: { play: "standard" }, settings: { bonus: 1 } });
    const race = module!.playSetup("race", raceFiles, 5, 1, { play: "race", bonus: "3" });
    expect(race.runs).toBe(5);
    expect(race.setup).toEqual({ options: { play: "race" }, settings: { bonus: 3 } });
    expect(race.goal!.games).toBe(5);
    expect(race.goal!.reached).toBeGreaterThan(0);
    expect(race.goal!.medianMs).toBeGreaterThan(0);
    expect(module!.playGame("free-play", freePlayFiles, 2, 1).goal).toBeNull();
    for (const [choose, text] of [
      [{ play: "sprint" }, 'option "play" has no choice "sprint"'],
      [{ bonus: "9" }, 'setting "bonus" takes no value "9"'],
      [{ speed: "fast" }, 'the game has no option and no setting "speed"'],
    ] as const) {
      const r = module!.playSetup("race", raceFiles, 5, 1, choose);
      expect(r.runs).toBe(0);
      expect(r.problems).toMatchObject([{ file: "game.yml", line: 0, severity: "mistake", text }]);
    }
  });

  it("plays no run of a game with a mistake", () => {
    const r = module!.playGame("broken", { "game.yml": "format: 1\ntitle: Broken\nplayers: 9\n" }, 5, 1);
    expect(r.runs).toBe(0);
    expect(r.problems[0].severity).toBe("mistake");
  });

  it("gives the rules of a game the firmware carries", () => {
    const game = { ...readGame("repo", "free-play", "", ""), source: "firmware" as const };
    const r = checkGame(module!, game);
    expect(r.problems).toEqual([]);
    expect(r.rules!.modes.length).toBeGreaterThan(0);
    expect(module!.firmwareRules("nowhere")).toBeNull();
  });

  it("runs as a command in Node", () => {
    const dir = mkdtempSync(join(tmpdir(), "game-"));
    const game = join(dir, "lamps");
    mkdirSync(join(game, "modes"), { recursive: true });
    writeFileSync(join(game, "game.yml"), "format: 1\ntitle: Lamps\n");
    writeFileSync(join(game, "modes", "a.yml"), "priority: 5\non:\n  screen_held: lamp nowhere red\n");
    let out = "";
    let code = 0;
    try {
      execFileSync("node", ["scripts/check-game.mjs", game], { encoding: "utf8" });
    } catch (e) {
      const failed = e as { status: number; stdout: string };
      code = failed.status;
      out = failed.stdout;
    }
    expect(code).toBe(1);
    expect(out).toMatch(/^modes\/a\.yml:3:\d+: "lamp nowhere red": word unknown/m);
    expect(out).toContain("Lamps: 1 mistake,");
    const clean = execFileSync("node", ["scripts/check-game.mjs", freePlay], { encoding: "utf8" });
    expect(clean).toMatch(/^game\.yml:\d+:\d+: warning: variable "points"/m);
    expect(clean).toContain("FREE PLAY: no mistakes, 1 warning");
    let strict = 0;
    try {
      execFileSync("node", ["scripts/check-game.mjs", freePlay, "--strict"], { encoding: "utf8" });
    } catch (e) {
      strict = (e as { status: number }).status;
    }
    expect(strict).toBe(1);
    const played = execFileSync("node", ["scripts/check-game.mjs", freePlay, "--play", "3", "--seed", "4"], { encoding: "utf8" });
    expect(played).toContain("3 runs played");
    expect(played).toMatch(/^score of play: /m);
    const race = join(dir, "race");
    mkdirSync(join(race, "modes"), { recursive: true });
    for (const [path, text] of Object.entries(raceFiles)) writeFileSync(join(race, path), text);
    const every = execFileSync("node", ["scripts/check-game.mjs", race, "--play", "4"], { encoding: "utf8" });
    expect(every).toMatch(/^play=standard:\n {2}goal held in \d+ of 4 games/m);
    expect(every).toMatch(/^play=race:\n {2}goal held in \d+ of 4 games(, \d+:\d\d\.\d in the middle)?\n {2}score of base: /m);
    expect(every).toContain("8 runs played in 2 setups");
    const one = execFileSync("node", ["scripts/check-game.mjs", race, "--play", "4", "--choose", "play=race,bonus=2"], { encoding: "utf8" });
    expect(one).toMatch(/^play=race,bonus=2:$/m);
    expect(one).toContain("4 runs played");
    expect(one).not.toContain("play=standard");
  }, 30_000);
});

if (!built) it.skip("the game check needs npm run wasm", () => {});

describe("the rules view's words", () => {
  const object = (o: Partial<RuleObject>): RuleObject => ({
    kind: "timer",
    name: "t",
    machine: false,
    ms: 0,
    tickMs: 0,
    from: 0,
    to: 0,
    target: 0,
    line: null,
    msLine: null,
    toLine: null,
    repeat: false,
    flag: false,
    event: null,
    lamp: null,
    order: "listed",
    weights: [],
    texts: [],
    breaks: [],
    conditions: [],
    at: { file: "", line: 0, column: 0 },
    ...o,
  });

  it("writes a time as the files write it", () => {
    expect([duration(20000), duration(1500), duration(200)]).toEqual(["20s", "1500ms", "200ms"]);
  });

  it("sums up each kind of object", () => {
    expect(objectSummary(object({ ms: 20000, tickMs: 100 }))).toBe("20s, tick 100ms");
    expect(objectSummary(object({ kind: "counter", texts: ["screen_tapped"], target: 3, repeat: true }))).toBe("screen_tapped × 3, repeats");
    expect(objectSummary(object({ kind: "sequence", texts: ["a", "b"], ms: 2000, flag: true }))).toBe("a → b within 2s");
    expect(objectSummary(object({ kind: "shot", event: "top_lane_passed:1", lamp: "left", flag: true }))).toBe("top_lane_passed:1, lamp left, stays lit");
    expect(objectSummary(object({ kind: "awards", target: 3, order: "weighted", weights: [1, 2, 3] }))).toBe("3 awards, weighted 1:2:3");
    expect(objectSummary(object({ kind: "hurry", from: 500, to: 100, ms: 20000 }))).toBe("500 → 100 over 20s");
    expect(objectSummary(object({ kind: "hurry", line: "base * 2", to: 100, ms: 20000 }))).toBe("base * 2 → 100 over 20s");
    expect(objectSummary(object({ kind: "counter", texts: ["ramp_passed"], line: "need + 1" }))).toBe("ramp_passed × need + 1");
    expect(objectSummary(object({ kind: "hurry", from: 500, toLine: "base / 2", msLine: "span * 1s" }))).toBe("500 → base / 2 over span * 1s");
    expect(objectSummary(object({ kind: "timer", msLine: "save_s * 1s" }))).toBe("save_s * 1s");
    expect(objectSummary(object({ kind: "sequence", texts: ["a", "b"], breaks: ["c"] }))).toBe("a + b, broken by c");
    expect(objectSummary(object({ kind: "awards", target: 2, conditions: [null, "lock == 1"] }))).toBe("2 awards, listed, 1 if lock == 1");
    expect(objectSummary(object({ kind: "combo", texts: ["orbit", "ramp"], ms: 3000, flag: true }))).toBe("orbit → ramp within 3s");
    expect(
      objectSummary(object({ kind: "choice", texts: ["yes", "no"], conditions: [null, "score > 0"], event: "yes", ms: 5000 })),
    ).toBe("yes | no if score > 0, default yes, within 5s");
  });

  it("writes a mistake without a place without one", () => {
    expect(problemLine({ file: "game.yml", line: 0, column: 0, text: "missing", severity: "mistake", entry: null, also: null, seed: null })).toBe("game.yml: missing");
  });
});
