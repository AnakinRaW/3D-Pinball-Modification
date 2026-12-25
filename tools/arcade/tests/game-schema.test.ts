// The JSON Schema of a game's files from the firmware's WebAssembly module, built by "npm run wasm":
// it takes free play and a game with options written as files, and refuses what the firmware's
// loader refuses.
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import Ajv2020 from "ajv/dist/2020";
import { parse } from "yaml";
import { beforeAll, describe, expect, it } from "vitest";
import { lightsOptions, loadSimulator } from "../src/sim/lights";

// the module's function, as firmware/sim/game-schema.cpp binds it
interface GameSchemaModule {
  gameSchema(gameFile: boolean): object; // game.yml, or a mode's file where gameFile is false
}

const wasm = resolve("src/wasm/simulator.wasm");
let built = false;
try {
  lightsOptions.wasmBinary = readFileSync(wasm);
  const probe = await loadSimulator<Partial<GameSchemaModule>>();
  built = typeof probe?.gameSchema === "function";
} catch {
  built = false;
}

const FIXTURES = resolve("../../firmware/tests/test_game-loader/free-play");
const fixture = (name: string) => parse(readFileSync(resolve(FIXTURES, name), "utf8"));

describe.skipIf(!built)("game files' schema", () => {
  let m: GameSchemaModule;
  beforeAll(async () => {
    m = (await loadSimulator<GameSchemaModule>()) as GameSchemaModule;
  });

  it("takes free play written as files and refuses what the loader refuses", () => {
    const ajv = new Ajv2020({ allErrors: true, strict: false });
    const game = ajv.compile(m.gameSchema(true));
    const mode = ajv.compile(m.gameSchema(false));
    expect(game(fixture("game.yml")), JSON.stringify(game.errors)).toBe(true);
    expect(mode(fixture("modes/play.yml")), JSON.stringify(mode.errors)).toBe(true);

    const base = { format: 1, title: "Test" };
    expect(game({ ...base, variables: { lives: 3, bonus: { value: 0, scope: "ball", size: 4 } } })).toBe(true);
    expect(game({ title: "Test" })).toBe(false); // format missing
    expect(game({ ...base, format: 2 })).toBe(false);
    expect(game({ ...base, players: 5 })).toBe(false);
    expect(game({ ...base, colour: "red" })).toBe(false);
    expect(game({ ...base, settings: { level: { label: "Level" } } })).toBe(false); // no default
    expect(game({ ...base, variables: { bonus: { scope: "team" } } })).toBe(false);
    expect(game({ ...base, variables: { prices: { value: [250, 500, 750] } } })).toBe(true);
    expect(game({ ...base, variables: { prices: { value: [250, "much"] } } })).toBe(false);
    // a machine shot takes no event, so the loader alone knows whether one is missing
    expect(game({ ...base, shots: { sea_lion: { title: "Whirlpool" } } })).toBe(true);
    expect(game({ ...base, shots: { left: { event: "orbit_passed", from: "middle" } } })).toBe(false);
    const options = {
      ...base,
      balls: 3,
      high_scores: "none",
      settings: { music: { label: "Music", default: "on", options: ["off", "on"], scores: "shared" } },
      goal: { reach: "score >= 1000" },
      options: {
        play: {
          label: "GAME",
          choices: {
            standard: { label: "STANDARD", about: "Reach 1000 points." },
            challenge: { label: "1000 CHALLENGE", high_scores: "time", goal: { reach: "score >= 1000", within: "3min", pause: "drain" } },
          },
        },
        difficulty: { label: "DIFFICULTY", default: "normal", scores: "shared", choices: { easy: { label: "EASY", set: { balls: 5, save_s: 10 } }, normal: { label: "NORMAL" } } },
      },
      card: [{ title: "RACE", text: "Beat the clock.", when: "option.play.challenge" }],
    };
    expect(game(options), JSON.stringify(game.errors)).toBe(true);
    expect(game({ ...base, balls: "unlimited", goal: { within: "2min" } })).toBe(true);
    expect(game({ ...base, high_scores: "best" })).toBe(false);
    expect(game({ ...base, needs: ["bells", "flipper_buttons"] })).toBe(true);
    expect(game({ ...base, needs: ["magnet"] })).toBe(false);
    expect(game({ ...base, goal: { reach: "score >= 10", pause: "tilt" } })).toBe(false);
    expect(game({ ...base, goal: { win: "score >= 10" } })).toBe(false);
    expect(game({ ...base, options: { play: { choices: { a: { label: "A" } } } } })).toBe(false); // label missing
    expect(game({ ...base, options: { play: { label: "GAME", choices: { a: { title: "A" } } } } })).toBe(false);
    expect(game({ ...base, options: { play: { label: "GAME", scores: "own", choices: { a: { label: "A" } } } } })).toBe(false);

    expect(mode({ priority: 10, timers: { hurry: "20s", clock: { time: 1500, tick: "1s" } } })).toBe(true);
    expect(mode({ timers: { clock: { tick: "1s" } } })).toBe(false); // time missing
    expect(mode({ timers: { clock: "save_s * 1s" } })).toBe(true); // a time from an expression
    expect(mode({ timers: { clock: ["20s"] } })).toBe(false);
    expect(mode({ counters: { hits: { events: "hit", target: 3 } } })).toBe(true);
    expect(mode({ accruals: { lanes: { events: ["a", "b"], target: 3 } } })).toBe(false);
    expect(mode({ lamps: { lane_1: "purple" } })).toBe(false);
    expect(mode({ slide: "board" })).toBe(false); // names no .yml file
    expect(
      mode({
        on: {
          screen_tapped: ["score += 10", { "after 100ms": ["score += 5"] }],
          screen_held: { do: "ball.end", take: true },
        },
      }),
    ).toBe(true);
    expect(mode({ on: { screen_tapped: [{ "later 100ms": "score += 5" }] } })).toBe(false);
    expect(mode({ on: { screen_held: { take: true } } })).toBe(false); // do missing
    expect(mode({ lights: "sparkle.lights" })).toBe(true);
    expect(mode({ lights: "sparkle" })).toBe(false); // names no .lights file
    expect(mode({ kind: "bonus" })).toBe(true);
    expect(mode({ kind: "wizard" })).toBe(false); // bonus is the only kind
  }, 20_000);

  it("takes the rule card, the words of the shots and the steps of a mode", () => {
    const ajv = new Ajv2020({ allErrors: true, strict: false });
    const game = ajv.compile(m.gameSchema(true));
    const mode = ajv.compile(m.gameSchema(false));
    const base = { format: 1, title: "Test" };
    const scoop = { event: "ball_in_scoop", title: "Scoop", place: "scoop", from: "right", path: ["spinner"] };
    expect(game({ ...base, shots: { scoop }, card: [{ title: "SCOOP", text: "Starts it.", shots: ["scoop"], explore: "rescue" }] })).toBe(true);
    expect(game({ ...base, shots: { scoop: { ...scoop, from: "middle" } } })).toBe(false);
    expect(game({ ...base, card: [{ title: "SCOOP" }] })).toBe(false); // text missing
    expect(game({ ...base, card: { scoop: { title: "SCOOP", text: "Starts it." } } })).toBe(false); // a list
    expect(mode({ title: "Rescue", about: "Free the sea lion.", steps: [{ text: "Hit it {hits.target} times.", shots: "sea_lion", object: "hits" }] })).toBe(true);
    expect(mode({ steps: [{ shots: ["scoop"] }] })).toBe(false); // text missing
  });
});
