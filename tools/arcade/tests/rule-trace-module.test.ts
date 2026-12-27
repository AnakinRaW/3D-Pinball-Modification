// The trace of the rules in the module, built by "npm run wasm": the steps the interpreter of the
// game the host runs took, each with its handlers, their places and their points, and the game
// after it, and a start from a situation, which sets the ball and the values of the running game.
// The tests are skipped where the module is not built.
import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { describe, expect, it } from "vitest";
import { lightsOptions, loadLights } from "../src/sim/lights";
import { hasTrace, type TraceModule } from "../src/sim/rule-trace";
import { runFast, runToGame, type RunModule } from "../src/sim/run";
import { sources } from "../src/sources";

const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);
const built = hasTrace(await loadLights());

// a game of the card whose base mode scores 10 for each bumper hit and counts the hits, and scores 100
// for each target hit
const GAME: Record<string, string> = {
  "game.yml": ["format: 1", "title: Bumps", "variables: {score: 0}"].join("\n"),
  "modes/base.yml": [
    "priority: 0",
    "runs: play",
    "counters: {hits: {events: [bumper_hit], target: 5}}",
    "on:",
    "  bumper_hit: [score += 10]",
    "  target_hit: [score += 100]",
  ].join("\n"),
};

type Module = RunModule & TraceModule;

async function fresh(): Promise<Module> {
  const m = (await loadLights()) as unknown as Module;
  expect(m.setUp(sources.configYml)).toBe(true);
  expect(m.screenBegin()).toBe(true);
  m.cardFile("/video/intro.rgb", new Uint8Array(320 * 240 * 2 * 20));
  for (const [path, text] of Object.entries(GAME)) m.cardFile(`/games/bumps/${path}`, new TextEncoder().encode(text));
  m.screenScene("host");
  return m;
}

// Hits the first bumper and lets the machine run on, then gets the steps of the hit.
function hit(m: Module) {
  m.ruleTrace();
  expect(m.contactClosed(0)).toBe(true);
  runFast(m, 300, () => {});
  return m.ruleTrace().filter((s) => s.event.startsWith("bumper_hit"));
}

describe.runIf(built)("the trace of the module's rules", () => {
  it("takes a step for each event, with the handler that ran, its place, its points and the game after it", async () => {
    const m = await fresh();
    expect(runToGame(m, "bumps", 5)).not.toBeNull();
    runFast(m, 2000, () => {});
    const steps = m.ruleTrace();
    expect(steps.length).toBeGreaterThan(0);
    // the game's time counts from its first event, also where that event carries an earlier cause
    expect(steps[0]!.us).toBe(0);
    expect(steps.every((s, i) => i === 0 || s.us >= steps[i - 1]!.us)).toBe(true);
    expect(steps.at(-1)!.us).toBeLessThan(5_000_000);
    expect(steps.flatMap((s) => s.started)).toContain("base");

    const [step] = hit(m);
    expect(step).toBeDefined();
    expect(step!.handlers).toEqual([{ mode: "base", priority: 0, event: "bumper_hit", file: "modes/base.yml", line: 5, score: 10 }]);
    expect(step!.state).toMatchObject({ player: 0, ball: 1, scores: [10], values: { score: 10 }, counts: { "base.hits": 1 } });
    expect(step!.state.modes.map((x) => x.name)).toContain("base");
    // the steps went to the browser, which the next call does not get again
    expect(m.ruleTrace().filter((s) => s.event.startsWith("bumper_hit"))).toEqual([]);
  });

  it("takes a closure of a hit target's contact as the target's event, from the pin the config names", async () => {
    const m = await fresh();
    expect(runToGame(m, "bumps", 5)).not.toBeNull();
    runFast(m, 2000, () => {});
    m.ruleTrace();
    // E-11 takes target_hit:3 in the machine config, E-9 is the left flipper's button
    expect(m.driverEvent("contactClosed", 10, 0)).toBe(true);
    expect(m.driverEvent("contactClosed", 8, 0)).toBe(true);
    runFast(m, 300, () => {});
    const steps = m.ruleTrace().filter((s) => s.event.startsWith("target_hit") || s.event.startsWith("bell_hit"));
    expect(steps.map((s) => s.event)).toEqual(["target_hit:3"]);
    expect(steps[0]!.handlers).toEqual([{ mode: "base", priority: 0, event: "target_hit", file: "modes/base.yml", line: 6, score: 100 }]);
  });

  it("starts the running game from a ball and values, and refuses while no game runs", async () => {
    const m = await fresh();
    expect(m.ruleSituation({ ball: 2, values: { score: 500 } })).toBe(false);
    expect(runToGame(m, "bumps", 5)).not.toBeNull();
    runFast(m, 2000, () => {});
    expect(m.ruleSituation({ ball: 2, values: { score: 500, unknown: 3, label: "lit" } })).toBe(true);
    const [step] = hit(m);
    expect(step!.state).toMatchObject({ ball: 2, scores: [510], values: { score: 510 } });
  });
});
