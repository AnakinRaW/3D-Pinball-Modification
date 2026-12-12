// @vitest-environment jsdom
// The play view: a game of the firmware played on the simulated machine, built by "npm run wasm",
// with the ball of virtual play on the keys, its display and the game's buttons, and none of the
// studio's tools. A ball lies on the plunger from the start, Start switches the machine on, the pause
// key stops the clock, and the game records as a run with its ball track. The
// tests are skipped where the module is not built.
import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { lightsOptions, loadLights } from "../src/sim/lights";
import { gamesFromFiles } from "../src/model/games";
import { sources } from "../src/sources";
import { createState, loadModel, type State } from "../src/state";
import { PlayView } from "../src/ui/play/Play";
import { ball, moving } from "../src/ui/studio/tabs/simulate/ball-state";
import { lastRun, machine, paused, power, powerOff, recording, runMachine, speed } from "../src/ui/studio/tabs/simulate/simulate-state";

const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);
const simulator = await loadLights();
const built = simulator !== null && typeof (simulator as unknown as Record<string, unknown>).hostStage === "function";
const model = loadModel(sources);

describe.runIf(built)("the play view", () => {
  let root: HTMLElement;
  let state: State;
  const snapshot = readFileSync(resolve(__dirname, "../../../assets/videos/trailer/blender/physics-surfaces.json.gz"));

  beforeEach(() => {
    vi.stubGlobal(
      "fetch",
      vi.fn(async (url: string) => (String(url).includes("physics-surfaces") ? new Response(new Uint8Array(snapshot)) : new Response(null, { status: 404 }))),
    );
    root = document.createElement("div");
    document.body.appendChild(root);
    state = createState(model);
    state.threeD.value = false;
    state.view.value = "play";
    state.selectedGame.value = "firmware:free-play";
    act(() => render(<PlayView model={model} state={state} />, root));
  });

  afterEach(() => {
    act(() => render(null, root));
    root.remove();
    vi.unstubAllGlobals();
  });

  const $ = (sel: string) => root.querySelector(sel);
  const key = (type: "keydown" | "keyup", code: string) => act(() => void window.dispatchEvent(new KeyboardEvent(type, { code, bubbles: true })));
  const run = (ms: number) => act(() => runMachine(machine.value!, ms, model, state));

  it("shows the game's buttons and the keys, and none of the studio's tools", () => {
    expect($("[data-action=play-start]")).not.toBeNull();
    expect($("[data-action=play-pause]")).not.toBeNull();
    expect($("[data-action=play-leave]")).not.toBeNull();
    const keys = $("[data-testid=play-keys]")!.textContent!;
    for (const k of ["Left flipper", "Right flipper", "Launch", "Nudge", "Pause", "Space", "Z", "/"]) expect(keys).toContain(k);
    for (const tool of ["power", "toggle", "ball", "step", "speed", "open-run"]) expect($(`[data-action=${tool}]`)).toBeNull();
    expect($("[data-hand]")).toBeNull();
    expect($("[data-testid=play-dark]")).not.toBeNull();
  });

  it("starts a game of the repository and none of the memory card, which the simulated card lacks", () => {
    const repo = gamesFromFiles("repo", { "games/lanes/game.yml": "title: Lanes\n" });
    const card = gamesFromFiles("card", { "games/sky/game.yml": "title: Sky\n" });
    act(() => render(null, root));
    state = createState({ ...model, repoGames: repo });
    state.view.value = "play";
    state.threeD.value = false;
    state.cardGames.value = card;
    for (const [key, enabled] of [["repo:lanes", true], ["card:sky", false]] as const) {
      state.selectedGame.value = key;
      expect(state.game.value?.key).toBe(key);
      act(() => render(<PlayView model={model} state={state} />, root));
      expect(($("[data-action=play-start]") as HTMLButtonElement).disabled).toBe(!enabled);
    }
  });

  it("starts the game at real time, puts a ball on the plunger, launches it on the keys, pauses, and records the game with its ball track", async () => {
    speed.value = 4;
    await act(async () => ($("[data-action=play-start]") as HTMLButtonElement).click());
    for (let t = 0; t < 40 && power.value !== "on"; ++t) await act(() => new Promise((r) => setTimeout(r, 10)));
    expect(power.value).toBe("on");
    expect(speed.value).toBe(1);
    for (let t = 0; t < 20_000 && !recording.value; t += 10) run(10);
    expect(recording.value).not.toBeNull();
    for (let t = 0; t < 2000 && ball.value !== "on"; ++t) await act(() => new Promise((r) => setTimeout(r, 10)));
    expect(ball.value).toBe("on");
    expect($("[data-testid=play-screen]")).not.toBeNull();

    const rest = moving.value.ball!;
    key("keydown", "Space");
    run(1000);
    key("keyup", "Space");
    run(500);
    expect(moving.value.ball![1]).toBeLessThan(rest[1] - 50);

    // a click on the machine sets nothing off and picks nothing
    act(() => void ($("svg.drawing") as SVGElement | null)?.dispatchEvent(new MouseEvent("click", { bubbles: true })));
    expect(state.picked.value).toBeNull();

    key("keydown", "KeyP");
    expect(paused.value).toBe(true);
    expect($("[data-testid=play-paused]")).not.toBeNull();
    key("keydown", "Escape");
    expect(paused.value).toBe(false);

    act(() => ($("[data-action=play-leave]") as HTMLButtonElement).click());
    expect(state.view.value).toBe("games");
    expect(power.value).toBe("off");
    expect(lastRun.value!.ball!.length).toBeGreaterThan(40);
    powerOff();
  }, 60_000);
});
