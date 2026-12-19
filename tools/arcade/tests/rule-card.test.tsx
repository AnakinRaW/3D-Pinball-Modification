// @vitest-environment jsdom
// The rules explorer's card, read from the example game Star Hunt with the firmware's loader in
// WebAssembly: its lines, marked by color, the badges at the shots' places on the drawing, the flipper each
// shot is made from, and the focus that dims the playfield around a line's shots. A rule explored step
// by step fills its braces from the definition, draws each step's arrow from its flipper along its way
// and lays the arrows down by a clock. Skipped where the module is not built.
import { render } from "preact";
import { act } from "preact/test-utils";
import { existsSync, readdirSync, readFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { badgesOf, cardHeading, LINE_COLORS, ruleCard, wordsOf } from "../src/model/rule-card";
import { chevronsOf, coversOf, exploreOf, figureOf, smoothWay, trailAt, TRAIL, wayOf } from "../src/model/rule-steps";
import { checkGame, loadGameCheck } from "../src/sim/game-check";
import { lightsOptions } from "../src/sim/lights";
import { sources } from "../src/sources";
import { createState, loadModel } from "../src/state";
import { RulesExplorer } from "../src/ui/rules/RulesExplorer";
import { readGame } from "../src/model/games";

const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);
const config = readFileSync(resolve("../../firmware/src/resources/config.yml"), "utf8");
const module = existsSync(wasm) ? await loadGameCheck(config) : null;
const built = module !== null && typeof module.checkGame === "function";

const folder = resolve("../../firmware/tests/test_game-loader/star-hunt");
const files: Record<string, string> = { "game.yml": readFileSync(join(folder, "game.yml"), "utf8") };
for (const f of readdirSync(join(folder, "modes"))) files[`modes/${f}`] = readFileSync(join(folder, "modes", f), "utf8");
const game = { ...readGame("test", "star-hunt", "firmware/tests/test_game-loader/star-hunt/game.yml", files["game.yml"]!), files };

describe.skipIf(!built)("the rule card", () => {
  const model = loadModel(sources);
  const rules = () => checkGame(module!, game).rules!;

  it("gives each line of card a color and places a badge in it at each shot", () => {
    const card = ruleCard(game.title, rules(), wordsOf(files, model.hw.config.shots), model.pf);
    expect(card.lines.map((l) => [l.number, l.title, l.explore])).toEqual([
      [1, "TOP LANES", null],
      [2, "SEA LION", null],
      [3, "SCOOP", "rescue"],
      [4, "BLUE RAMP", null],
    ]);
    expect(cardHeading(card)).toBe("3 balls per player · 1 to 4 players");
    expect(card.lines.map((l) => l.color)).toEqual(LINE_COLORS.slice(0, 4));
    // the group stands for its three lanes, and each shot stands at the placement the machine config gives it
    expect(badgesOf(card).every((b) => b.color === card.lines[b.number - 1]!.color)).toBe(true);
    expect(badgesOf(card).map((b) => [b.number, b.id])).toEqual([
      [1, "diffuser-top-lane-1"],
      [1, "diffuser-top-lane-2"],
      [1, "diffuser-top-lane-3"],
      [2, "sea-lion"],
      [3, "ball-scoop"],
      [4, "arrow-center"],
    ]);
  });

  it("fills the figures in braces of a line's text with the game's values", () => {
    const card = ruleCard(game.title, rules(), wordsOf(files, model.hw.config.shots), model.pf);
    expect(files["game.yml"]).toContain("{ramp_points}");
    expect(card.lines.map((l) => l.text)).toEqual([
      "Roll over all three lanes to light the next star.",
      "Every spin scores 1,000. 5 spins light the scoop.",
      "Starts the lit mission.",
      "Scores 2,500, and the bonus while the rescue runs.",
    ]);
  });

  it("takes the flipper a shot names, and the far one otherwise", () => {
    const card = ruleCard(game.title, rules(), wordsOf(files, model.hw.config.shots), model.pf);
    const shots = new Map(card.lines.flatMap((l) => l.shots).map((s) => [s.name, s]));
    expect(shots.get("scoop")).toMatchObject({ title: "Scoop", from: "right", path: [] });
    expect(shots.get("sea_lion")!.from).toBe("right");
    const left = shots.get("lane_1")!;
    expect(left.from).toBe(left.at![0] < 115 ? "right" : "left");
  });

  it("reads the steps of a mode with their shots and objects", () => {
    const rescue = wordsOf(files, model.hw.config.shots).modes.get("rescue")!;
    expect(rescue.title).toBe("Sea Lion Rescue");
    expect(rescue.steps.map((s) => [s.shots, s.object ?? null])).toEqual([
      [["scoop"], null],
      [["sea_lion"], "hits"],
      [["blue"], "bonus"],
      [[], null],
    ]);
  });

  it("fills a step's braces, its count and its time from the definition", () => {
    const r = rules();
    const rule = exploreOf(r, wordsOf(files, model.hw.config.shots), model.pf, "rescue")!;
    expect(rule.title).toBe("Sea Lion Rescue");
    expect(rule.steps.map((s) => [s.text, s.count, s.time])).toEqual([
      ["Shoot the scoop to start the mission.", null, null],
      ["Hit the sea lion 3 times within 30s.", 3, "30s"],
      ["Shoot the blue ramp for 50,000, falling to 10,000.", null, "30s"],
      ["Each rescue counts toward the sea lions rescued.", null, null],
    ]);
    const rescue = r.modes.find((m) => m.name === "rescue")!;
    expect(figureOf(r, rescue, "rescue.timeout")).toBe("30s");
    expect(figureOf(r, rescue, "score")).toBe("0");
    expect(figureOf(r, rescue, "rounds")).toBe("3");
    expect(figureOf(r, rescue, "hits.from")).toBe("{hits.from}");
    expect(exploreOf(r, wordsOf(files, model.hw.config.shots), model.pf, "base")).toBeNull();
  });

  it("runs a shot's arrow from its flipper through its path to the shot", () => {
    const rule = exploreOf(rules(), wordsOf(files, model.hw.config.shots), model.pf, "rescue")!;
    const scoop = rule.steps[0]!.shots[0]!;
    expect(wayOf(scoop, model.pf)!.ids).toEqual(["flipper-right-bat", "ball-scoop"]);
    expect(wayOf({ ...scoop, path: ["spinner"] }, model.pf)!.ids).toEqual(["flipper-right-bat", "spinner", "ball-scoop"]);
    const seaLion = rule.steps[1]!.shots[0]!;
    expect(wayOf(seaLion, model.pf)!.ids).toEqual(["flipper-right-bat", "sea-lion"]);
  });

  it("sets chevrons along the corners and lays the arrows down one after another", () => {
    const line = chevronsOf([
      [0, 0],
      [30, 0],
      [30, 20],
    ]);
    expect(line.map((c) => [c.dist, c.at[0], c.at[1]])).toEqual([
      [5, 5, 0],
      [15, 15, 0],
      [25, 25, 0],
      [35, 30, 5],
      [45, 30, 15],
    ]);
    // the smoothed way passes every corner, and a way of two corners stays straight
    const bent = smoothWay([
      [0, 0],
      [30, 0],
      [30, 20],
    ]);
    expect(bent.at.map((k) => bent.points[k])).toEqual([
      [0, 0],
      [30, 0],
      [30, 20],
    ]);
    const straight = smoothWay([
      [0, 0],
      [0, 40],
    ]);
    expect(straight.points.every((p) => Math.abs(p[0]) < 1e-9)).toBe(true);
    const clock = { chevronMs: 10, holdMs: 50 };
    expect(trailAt(0, [3, 2], clock)).toEqual([0, 0]);
    expect(trailAt(25, [3, 2], clock)).toEqual([2.5, 0]);
    expect(trailAt(45, [3, 2], clock)).toEqual([3, 1.5]);
    expect(trailAt(40, [3, 2], clock)).toEqual([3, 1]);
    expect(trailAt(90, [3, 2], clock)).toEqual([3, 2]);
    expect(trailAt(100, [3, 2], clock)).toEqual([0, 0]);
  });

  it("names the ramps above the shot an arrow points at, and none it runs along", () => {
    const arrow = (ids: string[]) => ({ step: 1, ids, corners: [], points: [], dists: [], length: 0, chevrons: [], faded: false });
    const ramps = new Set(model.hw.map.ramps.map((r) => r.id));
    // the scoop lies under the left orbit's ramp, and its cover stays, since it is no ramp
    expect(coversOf([arrow(["flipper-right-bat", "ball-scoop"])], model.pf, ramps)).toEqual(["ramp-orbit-left"]);
    // the left top lane's lamp sits on its diffuser, which lies under three ramps
    expect(coversOf([arrow(["flipper-left-bat", "lamp-top-lane-1"])], model.pf, ramps)).toEqual(["ramp-blue", "ramp-orbit-left", "ramp-orbit-right"]);
    // a way along the left orbit's ramp keeps the ramp, and the middle top lane lies under no ramp
    expect(coversOf([arrow(["flipper-right-bat", "ramp-orbit-left", "ball-scoop"])], model.pf, ramps)).toEqual([]);
    expect(coversOf([arrow(["flipper-left-bat", "lamp-top-lane-2"])], model.pf, ramps)).toEqual([]);
  });

  describe("in the explorer", () => {
    let root: HTMLElement;
    beforeEach(() => {
      root = document.createElement("div");
      document.body.appendChild(root);
    });
    afterEach(() => {
      render(null, root);
      root.remove();
    });

    it("dims the playfield around the shots of the line under the pointer", async () => {
      const state = createState(model);
      state.view.value = "games";
      await act(() =>
        render(<RulesExplorer model={model} state={state} game={game} rules={rules()} onClose={() => {}} />, root),
      );
      expect(root.querySelectorAll(".rule-badge")).toHaveLength(6);
      // the card numbers nothing: a line shows a dot, a badge a disc in the line's color
      expect([...root.querySelectorAll(".rule-dot, .rule-badge")].map((e) => e.textContent).join("")).toBe("");
      expect(root.querySelector<SVGElement>('[data-badge="2"] circle')!.style.fill).toBe("rgb(47, 111, 224)");
      expect(root.querySelector(".rule-shade")).toBeNull();
      const line = root.querySelector('[data-line="1"]')!;
      await act(() => void line.dispatchEvent(new MouseEvent("mouseenter")));
      expect(root.querySelector(".rule-shade")!.getAttribute("data-focus")).toBe("1");
      expect(root.querySelectorAll(".rule-badge.focus")).toHaveLength(3);
      expect(root.querySelectorAll(".rule-badge.faded")).toHaveLength(3);
      expect(root.querySelector('[data-explore="rescue"]')).not.toBeNull();
      await act(() => void line.dispatchEvent(new MouseEvent("mouseleave")));
      expect(root.querySelector(".rule-shade")).toBeNull();
    });

    it("explores a rule step by step and lays its arrows down by the clock", async () => {
      vi.useFakeTimers();
      try {
        const state = createState(model);
        state.view.value = "games";
        await act(() =>
          render(<RulesExplorer model={model} state={state} game={game} rules={rules()} onClose={() => {}} />, root),
        );
        const click = (q: string) => act(() => (root.querySelector(q) as HTMLElement).click());
        await click('[data-explore="rescue"]');
        expect(root.querySelector("[data-rule-steps] h2")!.textContent).toBe("SEA LION RESCUE");
        // the first step points at the scoop, whose ramp and cover above it show see-through
        expect([...root.querySelectorAll(".sim-through")].map((e) => e.id).sort()).toEqual(["ramp-orbit-left"]);
        // the first step's arrow starts empty and its badge waits for it
        const arrow = () => root.querySelector('[data-arrow="1"]:not(.faded)')!;
        expect(arrow().getAttribute("data-shown")).toBe("0");
        expect(root.querySelector('[data-badge="1"]')).toBeNull();
        const rule = exploreOf(rules(), wordsOf(files, model.hw.config.shots), model.pf, "rescue")!;
        const chevrons = (step: number) =>
          chevronsOf(smoothWay(wayOf(rule.steps[step]!.shots[0]!, model.pf)!.points).points).length;
        const count = chevrons(0);
        await act(() => void vi.advanceTimersByTime(count * TRAIL.chevronMs + 100));
        expect(arrow().getAttribute("data-shown")).toBe(String(count));
        expect(root.querySelector('[data-badge="1"]')).not.toBeNull();
        // after the hold the trail starts again
        await act(() => void vi.advanceTimersByTime(TRAIL.holdMs));
        expect(Number(arrow().getAttribute("data-shown"))).toBeLessThan(count);
        // Next keeps the first arrow faint and draws the second, whose badge shows its count and time
        await click("[data-action=step-next]");
        expect(root.querySelector('[data-arrow="1"]')!.classList.contains("faded")).toBe(true);
        expect(root.querySelector('[data-badge="2"]')).toBeNull();
        await act(() => void vi.advanceTimersByTime(chevrons(1) * TRAIL.chevronMs + 100));
        expect(root.querySelector('[data-badge="2"] .rule-note')!.textContent).toBe("×3 · 30s");
        // Play lays down every step's arrow in order
        await click("[data-action=step-play]");
        expect(root.querySelectorAll(".rule-arrow")).toHaveLength(3);
        expect(root.querySelector('[data-step="1"]')!.classList.contains("focus")).toBe(true);
        expect([...root.querySelectorAll(".rule-arrow")].map((a) => a.getAttribute("data-shown"))).toEqual(["0", "0", "0"]);
        await click("[data-action=rule-card]");
        expect(root.querySelector("[data-rule-card]")).not.toBeNull();
        expect(root.querySelector(".rule-arrow")).toBeNull();
      } finally {
        vi.useRealTimers();
      }
    });
  });
});
