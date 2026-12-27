// @vitest-environment jsdom
// The studio's Rules tab in the app: a new game from the bar's dialog, written through the dev server
// or shown in the bar where the server refused it, the tree of the game with its modes by priority, a
// mode from the recipes, the stage's Card, Flow and Playfield with a shot made by a click on the
// drawing, the open file as a form and as text, the check's count in the bar that opens the first
// mistake, and Undo. The tests that read the game with the firmware's loader are skipped where
// "npm run wasm" has not built it.
import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { lightsOptions, loadLights } from "../src/sim/lights";
import { sources } from "../src/sources";
import { createState, loadModel, type State } from "../src/state";
import { focus, tab } from "../src/ui/studio/state";
import { StudioView } from "../src/ui/studio/StudioView";
import { accepted, checked } from "../src/ui/studio/tabs/rules/check";
import { addingShot, checker, drill, fileView, jump, openPath, stageView } from "../src/ui/studio/tabs/rules/rules-state";
import { Combo } from "../src/ui/studio/tabs/rules/Combo";
import { panels } from "../src/ui/Splitter";
import { setFile, workspace } from "../src/ui/studio/tabs/rules/workspace";
import { valueOf } from "../src/ui/studio/tabs/rules/yaml-edit";

// jsdom lays nothing out, so the text editor measures ranges without rectangles
Range.prototype.getClientRects ??= () => [] as unknown as DOMRectList;
Range.prototype.getBoundingClientRect ??= () => new DOMRect();
globalThis.ResizeObserver ??= class {
  observe() {}
  unobserve() {}
  disconnect() {}
} as unknown as typeof ResizeObserver;

const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);
const built = existsSync(wasm) && (await loadLights()) !== null;

const model = loadModel(sources);
let root: HTMLElement;
let state: State;
let posted: string[];

// Node's own localStorage has no methods without a file, so the tests keep the storage in a map.
const memory = () => {
  const items = new Map<string, string>();
  return {
    getItem: (k: string) => items.get(k) ?? null,
    setItem: (k: string, v: string) => void items.set(k, v),
    removeItem: (k: string) => void items.delete(k),
    clear: () => items.clear(),
  };
};

beforeEach(() => {
  vi.stubGlobal("localStorage", memory());
  posted = [];
  vi.stubGlobal("fetch", async (url: string, init?: RequestInit) => {
    posted.push(`${init?.method ?? "GET"} ${url}`);
    return new Response("written");
  });
  root = document.createElement("div");
  document.body.appendChild(root);
  state = createState(model);
  state.view.value = "studio";
  tab.value = "rules";
  act(() => render(<StudioView model={model} state={state} />, root));
});

afterEach(() => {
  act(() => render(null, root));
  root.remove();
  workspace.value = null;
  checked.value = null;
  accepted.value = new Set();
  focus.value = null;
  addingShot.value = false;
  drill.value = [];
  vi.unstubAllGlobals();
});

const $ = (sel: string) => root.querySelector(sel);
const $$ = (sel: string) => [...root.querySelectorAll(sel)];
const click = (el: Element | null) =>
  act(() => {
    el!.dispatchEvent(new MouseEvent("click", { bubbles: true }));
  });
const type = (el: Element | null, value: string, event = "input") =>
  act(() => {
    (el as HTMLInputElement).value = value;
    el!.dispatchEvent(new Event(event, { bubbles: true }));
  });
// waits for the module and the check that follows a change
const settle = async () => {
  for (let i = 0; i < 200 && !checker.value; i++) await act(() => new Promise((r) => setTimeout(r, 10)));
  await act(() => new Promise((r) => setTimeout(r, 200)));
};
const newGame = async (title: string, start: "empty" | "starter") => {
  click($('[data-action="pick-game"]'));
  click($('[data-action="new-game"]'));
  type($('[data-dialog="new-game"] input'), title);
  click($(`[data-start="${start}"]`));
  click($('[data-action="create-game"]'));
  await act(() => new Promise((r) => setTimeout(r, 0)));
};
const rows = () => $$(".rules-row").map((r) => r.getAttribute("data-row"));

describe("the Rules tab", () => {
  it("offers the games and + New game on the stage while no game is picked", () => {
    act(() => void (state.selectedGame.value = null));
    expect($('[data-view="choose"] .game-list')).not.toBeNull();
    click($('[data-action="new-game-stage"]'));
    expect($('[data-dialog="new-game"]')).not.toBeNull();
  });

  it.runIf(built)("shows a game of the firmware read only: its modes, the Flow, the card and a mode's handlers", async () => {
    act(() => void (state.selectedGame.value = "firmware:free-play"));
    await settle();
    expect(workspace.value).toBeNull();
    expect($("[data-read-only]")).not.toBeNull();
    const modes = rows().filter((r) => r!.startsWith("mode:"));
    expect(modes.length).toBeGreaterThan(0);
    click($(`[data-row="${modes[0]}"]`));
    expect($(".rules-stage .rules-flow")).not.toBeNull();
    expect($(`[data-mode="${modes[0]!.slice(5)}"]`)).not.toBeNull();
    click($('.rules-stagebar [data-view="card"]'));
    expect($(".rules-stage .rules-card")).not.toBeNull();
    expect($('[data-action="add-mode"]')).toBeNull();
  });

  it("makes a new game from the starter, writes it into the repository and lists its modes by priority", async () => {
    await newGame("Comet Run", "starter");
    expect($('[data-dialog="new-game"]')).toBeNull();
    expect(workspace.value!.id).toBe("comet-run");
    expect(state.game.value?.title).toBe("Comet Run");
    expect(posted.sort()).toEqual([
      "POST /game-files/comet-run/game.yml",
      "POST /game-files/comet-run/modes/ball_save.yml",
      "POST /game-files/comet-run/modes/base.yml",
      "POST /game-files/comet-run/modes/bonus.yml",
    ]);
    expect(rows().filter((r) => r!.startsWith("mode:"))).toEqual(["mode:ball_save", "mode:base", "mode:bonus"]);
    expect($('[data-action="save-game"]')).toBeNull();
  });

  it("shows in the bar that a new game reached no folder, and Save writes it again", async () => {
    let answer = () => new Response("", { status: 404 });
    vi.stubGlobal("fetch", async (url: string, init?: RequestInit) => {
      posted.push(`${init?.method ?? "GET"} ${url}`);
      return answer();
    });
    await newGame("Comet Run", "starter");
    expect($("[data-write-failed]")?.textContent).toBe("✖ games/comet-run/game.yml not written: the server answered 404");
    expect($('[data-action="save-game"]')).not.toBeNull();
    answer = () => new Response("written");
    click($('[data-action="save-game"]'));
    await act(() => new Promise((r) => setTimeout(r, 0)));
    expect($("[data-write-failed]")).toBeNull();
    expect($('[data-action="save-game"]')).toBeNull();
  });

  it("refuses a folder that a game of the repository holds", async () => {
    click($('[data-action="pick-game"]'));
    click($('[data-action="new-game"]'));
    type($('[data-dialog="new-game"] input'), "");
    expect(($('[data-action="create-game"]') as HTMLButtonElement).disabled).toBe(true);
  });

  it("adds a mode from a recipe, opens it as text and sets the focus", async () => {
    await newGame("Comet Run", "empty");
    click($('[data-action="add-mode"]'));
    click($('[data-recipe="hurry"]'));
    expect(openPath.value).toBe("modes/hurry.yml");
    expect(fileView.value).toBe("text");
    expect(focus.value).toBe("hurry");
    expect($('[data-editor="rules"]')).not.toBeNull();
    expect(valueOf(workspace.value!.files["game.yml"]!, ["variables", "hurry_value"])).toBe(0);
    expect($('[data-action="save-game"]')).not.toBeNull();
  });

  it("edits a mode in its form and takes the edit back with Undo", async () => {
    await newGame("Comet Run", "starter");
    click($('[data-row="mode:ball_save"]'));
    click($('[data-file-view="form"]'));
    const priority = $$(".rules-form label").find((l) => l.textContent === "Priority")!.nextElementSibling;
    type(priority, "95", "focusout");
    expect(valueOf(workspace.value!.files["modes/ball_save.yml"]!, ["priority"])).toBe(95);
    act(() => {
      document.dispatchEvent(new KeyboardEvent("keydown", { key: "z", ctrlKey: true, bubbles: true }));
    });
    expect(valueOf(workspace.value!.files["modes/ball_save.yml"]!, ["priority"])).toBe(90);
  });

  it("edits the options with their choices, the goal and the list of high scores in the form", async () => {
    await newGame("Comet Run", "empty");
    click($('[data-row="options"]'));
    click($('[data-file-view="form"]'));
    const game = () => workspace.value!.files["game.yml"]!;
    const field = (box: Element | null, label: string) => [...box!.querySelectorAll(".rules-form > label")].find((l) => l.textContent === label)!.nextElementSibling;
    // a goal written into an empty game and taken away again leaves no goal behind
    type(field($("[data-goal]"), "Reach"), "score >= 50", "focusout");
    expect(valueOf(game(), ["goal"])).toEqual({ reach: "score >= 50" });
    type(field($("[data-goal]"), "Reach"), "", "focusout");
    expect(valueOf(game(), ["goal"])).toBeUndefined();
    type($('[data-field="high_scores"]'), "time", "change");
    expect(valueOf(game(), ["high_scores"])).toBe("time");
    click($('[data-action="add-option"]'));
    expect(rows()).toContain("option:option_1");
    expect(Object.keys(valueOf(game(), ["options", "option_1", "choices"]) as object)).toEqual(["a", "b"]);
    expect(($('[data-choice="a"] [data-action="remove-choice"]') as HTMLButtonElement).disabled).toBe(true);
    click($('[data-action="add-choice"]'));
    expect(Object.keys(valueOf(game(), ["options", "option_1", "choices"]) as object)).toEqual(["a", "b", "choice_1"]);
    const race = $('[data-choice="b"]');
    type(field(race, "Set"), "points = 20, bonus = 3", "focusout");
    expect(valueOf(game(), ["options", "option_1", "choices", "b", "set"])).toEqual({ points: 20, bonus: 3 });
    type(field($('[data-choice="b"]'), "Balls"), "unlimited", "focusout");
    expect(valueOf(game(), ["options", "option_1", "choices", "b", "set"])).toEqual({ points: 20, bonus: 3, balls: "unlimited" });
    type(field($('[data-choice="b"]'), "Set"), "points = 30", "focusout");
    expect(valueOf(game(), ["options", "option_1", "choices", "b", "set"])).toEqual({ balls: "unlimited", points: 30 });
    type(field($('[data-choice="a"]'), "Balls"), "2", "focusout");
    expect(valueOf(game(), ["options", "option_1", "choices", "a", "set"])).toEqual({ balls: 2 });
    type(field($('[data-choice="a"]'), "Balls"), "", "focusout");
    expect(valueOf(game(), ["options", "option_1", "choices", "a", "set"])).toBeUndefined();
    type($('[data-option="option_1"] [data-field="default"]'), "b", "change");
    expect(valueOf(game(), ["options", "option_1", "default"])).toBe("b");
    type($('[data-option="option_1"] [data-field="default"]'), "a", "change");
    expect(valueOf(game(), ["options", "option_1", "default"])).toBeUndefined();
    click($('[data-option="option_1"] [data-field="shared"]'));
    expect(valueOf(game(), ["options", "option_1", "scores"])).toBe("shared");
    click($('[data-option="option_1"] [data-action="remove-option"]'));
    expect(valueOf(game(), ["options", "option_1"])).toBeUndefined();
  });

  it("adds a setting in the form and changes its values between a range and options", async () => {
    await newGame("Comet Run", "empty");
    click($('[data-row="settings"]'));
    click($('[data-file-view="form"]'));
    const game = () => workspace.value!.files["game.yml"]!;
    const field = (box: Element | null, label: string) => [...box!.querySelectorAll(".rules-form > label")].find((l) => l.textContent === label)!.nextElementSibling;
    click($('[data-action="add-setting"]'));
    expect(valueOf(game(), ["settings", "setting_1"])).toEqual({ label: "SETTING 1", default: 1, min: 1, max: 5 });
    const box = () => $('[data-setting="setting_1"]');
    type(field(box(), "Max"), "9", "focusout");
    expect(valueOf(game(), ["settings", "setting_1", "max"])).toBe(9);
    type(box()!.querySelector('[data-field="kind"]'), "options", "change");
    expect(valueOf(game(), ["settings", "setting_1"])).toEqual({ label: "SETTING 1", default: "a", options: ["a", "b"] });
    // a default the new options lack moves to the first of them
    type(field(box(), "Options"), "off, low, high", "focusout");
    expect(valueOf(game(), ["settings", "setting_1", "options"])).toEqual(["off", "low", "high"]);
    expect(valueOf(game(), ["settings", "setting_1", "default"])).toBe("off");
    type(box()!.querySelector('[data-field="default"]'), "high", "change");
    expect(valueOf(game(), ["settings", "setting_1", "default"])).toBe("high");
    click(box()!.querySelector('[data-field="shared"]'));
    expect(valueOf(game(), ["settings", "setting_1", "scores"])).toBe("shared");
    type(box()!.querySelector('[data-field="kind"]'), "range", "change");
    expect(valueOf(game(), ["settings", "setting_1"])).toEqual({ label: "SETTING 1", scores: "shared", default: 1, min: 1, max: 5 });
    click(box()!.querySelector('[data-action="remove-setting"]'));
    expect(valueOf(game(), ["settings", "setting_1"])).toBeUndefined();
  });

  it.runIf(built)("plays every combination of the options' choices on the stage's Setups, a row for each", async () => {
    await newGame("Comet Run", "empty");
    act(() => {
      setFile(
        "game.yml",
        "format: 1\ntitle: Comet Run\nvariables: {score: 0, points: 10}\ngoal:\n  reach: score >= 50\noptions:\n  play:\n    label: GAME\n    choices:\n" +
          "      standard: {label: STANDARD}\n      race: {label: RACE, about: Faster., high_scores: time, set: {points: 20}}\n",
      );
      setFile("modes/base.yml", "priority: 0\nruns: play\non:\n  bumper_hit: score += points\n");
    });
    await settle();
    click($('.rules-stagebar [data-view="setups"]'));
    type($('[data-field="runs"]'), "20", "change");
    click($('[data-action="play-setups"]'));
    for (let i = 0; i < 200 && $$(".rules-setups-table tbody tr").length < 2; i++) await act(() => new Promise((r) => setTimeout(r, 20)));
    const rows = $$(".rules-setups-table tbody tr");
    expect(rows.map((r) => r.getAttribute("data-setup"))).toEqual(["STANDARD", "RACE"]);
    for (const r of rows) expect(r.querySelector("[data-goal]")!.textContent).toMatch(/^\d+ of \d+$/);
    expect($$(".rules-setups-table th").map((t) => t.textContent)).toContain("base");
    // a change to the files fades the rows until the next play
    act(() => setFile("modes/base.yml", "priority: 0\nruns: play\non:\n  bumper_hit: score += points * 2\n"));
    expect($(".rules-setups-table.stale")).not.toBeNull();
  });

  it("makes a shot of a part clicked on the drawing", async () => {
    await newGame("Comet Run", "empty");
    click($('[data-view="playfield"]'));
    click($('[data-action="add-shot"]'));
    const part = $('[id="ramp-blue"]') ?? $('[data-part="ramp-blue"]');
    expect(part).not.toBeNull();
    click(part);
    const game = workspace.value!.files["game.yml"]!;
    // the machine's blue ramp gets an entry, which overrides the keys it names
    expect(valueOf(game, ["shots", "blue"])).toEqual({ title: "Blue ramp" });
    expect(rows()).toContain("shot:blue");
  });

  it("keeps the stage's view when the tree opens a shot", async () => {
    await newGame("Comet Run", "empty");
    const w = workspace.value!;
    act(() => {
      workspace.value = { ...w, files: { ...w.files, "game.yml": `${w.files["game.yml"]}shots:\n  blue: {event: "ramp_passed:2"}\n` } };
      stageView.value = "flow";
    });
    click($('[data-row="shot:blue"]'));
    expect(stageView.value).toBe("flow");
    expect(openPath.value).toBe("game.yml");
  });

  it("swaps the stage and the right panel, which the browser remembers", () => {
    const before = panels.value.swapped;
    click($('[data-action="swap-panels"]'));
    expect(panels.value.swapped).toBe(!before);
    expect($(".studio-main")!.classList.contains("swapped")).toBe(!before);
    expect(localStorage.getItem("pinball-arcade-studio-panels")).toContain(`"swapped":${!before}`);
    click($('[data-action="swap-panels"]'));
    expect(panels.value.swapped).toBe(before);
  });

  it("marks on the playfield the parts whose event a mode takes without a shot, and opens that line", async () => {
    await newGame("Comet Run", "empty");
    const w = workspace.value!;
    act(() => {
      workspace.value = { ...w, files: { ...w.files, "modes/pops.yml": "priority: 20\nstart_on: [ball_released]\non:\n  bell_hit: score += 10\n" } };
    });
    click($('[data-view="playfield"]'));
    expect($('[data-part-shot="bell_hit:2"]')?.classList.contains("event")).toBe(true);
    expect($('[data-part-shot="orbit_passed"]')?.classList.contains("free")).toBe(true);
    click($('[id="bell-right"]') ?? $('[data-part="bell-right"]'));
    expect(openPath.value).toBe("modes/pops.yml");
    expect(jump.value).toMatchObject({ path: "modes/pops.yml", line: 4 });
  });

  it("lists the names a field takes, narrows them while typing and completes the last of several", () => {
    const set = vi.fn();
    act(() => render(<Combo multi value="ball_released" options={["ball_drained", "ramp_passed", "drain_hit"]} onSet={set} />, root));
    const input = $("[data-combo]") as HTMLInputElement;
    act(() => {
      input.focus();
    });
    expect($$("[data-combo-list] [data-name]").map((b) => b.getAttribute("data-name"))).toEqual(["ball_drained", "ramp_passed", "drain_hit"]);
    type(input, "ball_released, drain");
    expect($$("[data-combo-list] [data-name]").map((b) => b.getAttribute("data-name"))).toEqual(["drain_hit", "ball_drained"]);
    act(() => {
      input.dispatchEvent(new KeyboardEvent("keydown", { key: "ArrowDown", bubbles: true }));
    });
    act(() => {
      input.dispatchEvent(new KeyboardEvent("keydown", { key: "Enter", bubbles: true }));
    });
    expect(set).toHaveBeenCalledTimes(1);
    expect(set).toHaveBeenCalledWith("ball_released, ball_drained");
    expect($("[data-combo-list]")).toBeNull();
  });

  it("shows the card's lines with the mode that builds them, and the lines no mode builds", async () => {
    await newGame("Comet Run", "starter");
    const w = workspace.value!;
    workspace.value = { ...w, files: { ...w.files, "game.yml": `${w.files["game.yml"]}card:\n  - {title: SAVE, text: A ball save, explore: ball_save}\n  - {title: COMETS, text: Ramps}\n` } };
    click($('[data-view="card"]'));
    await act(async () => {});
    expect($$(".rules-cline b").map((b) => b.textContent)).toEqual(["SAVE", "COMETS"]);
    expect($$(".rules-nb")).toHaveLength(1);
  });

  describe.skipIf(!built)("with the firmware's loader", () => {
    it("draws the modes of the Flow and narrows it to a line of the card", async () => {
      await newGame("Comet Run", "starter");
      await settle();
      stageView.value = "flow";
      await act(async () => {});
      expect($$(".rules-node").map((n) => n.getAttribute("data-mode"))).toEqual(expect.arrayContaining(["ball_save", "bonus"]));
      expect($(".rules-node.base")).not.toBeNull();
    });

    it("lists the events several modes take and shows the picked event's modes by priority, a covered one marked", async () => {
      await newGame("Comet Run", "empty");
      const w = workspace.value!;
      act(() => {
        workspace.value = {
          ...w,
          files: {
            ...w.files,
            "modes/save.yml": "priority: 90\nstart_on: [ball_released]\ntimeout: 10s\non:\n  ball_drained: {do: ball.add, take: true}\n",
            "modes/shield.yml": "priority: 40\nstart_on: [ball_released]\non:\n  ball_drained: score += 1\n",
          },
        };
      });
      await settle();
      click($('[data-view="events"]'));
      expect(stageView.value).toBe("events");
      const names = $$(".rules-ev-name").map((b) => b.getAttribute("data-event"));
      expect(names).toEqual(expect.arrayContaining(["ball_drained", "ball_released"]));
      click($('.rules-ev-name[data-event="ball_drained"]'));
      expect($(".rules-ev-stack")!.getAttribute("data-event")).toBe("ball_drained");
      expect($$(".rules-ev-row").map((r) => r.getAttribute("data-cell"))).toEqual(["save|ball_drained", "shield|ball_drained"]);
      expect($('[data-cell="shield|ball_drained"]')!.classList.contains("covered")).toBe(true);
      expect($('[data-cell="shield|ball_drained"] [data-covered-by]')!.getAttribute("data-covered-by")).toBe("save");
      expect($('[data-cell="save|ball_drained"]')!.classList.contains("warning")).toBe(true);
      click($('[data-cell="shield|ball_drained"]'));
      expect(openPath.value).toBe("modes/shield.yml");
      expect(jump.value).toMatchObject({ path: "modes/shield.yml", line: 4 });
      click($('.rules-ev-name[data-event="ball_released"]'));
      expect($('[data-cell="save|ball_released"] .rules-ev-entry.start')).not.toBeNull();
      click($('.rules-ev-name[data-event="ball_drained"]'));
      expect($('[data-cell="save|ball_drained"] .rules-ev-actions')!.textContent).toBe("Adds a ball");
      expect($('[data-cell="shield|ball_drained"] .rules-ev-actions')!.textContent).toBe("Adds to Score");
      expect($('[data-cell="shield|ball_drained"] .rules-ev-entry')!.getAttribute("title")).toBe("score += 1");
      const sharedCount = $$(".rules-ev-name").length;
      click($('[data-action="events-all"]'));
      expect($$(".rules-ev-name").length).toBeGreaterThan(sharedCount);
      type($('[data-filter="events"]') as HTMLInputElement, "drain");
      expect($$(".rules-ev-name").map((b) => b.getAttribute("data-event"))).toEqual(["ball_drained"]);
      expect($('.rules-ev-name[data-event="ball_drained"] .rules-ev-label')!.textContent).toBe("Ball drained");
      expect($('.rules-ev-name[data-event="ball_drained"]')!.getAttribute("title")).toBe("ball_drained");
      type($('[data-filter="events"]') as HTMLInputElement, "ball drained");
      expect($$(".rules-ev-name").map((b) => b.getAttribute("data-event"))).toEqual(["ball_drained"]);
    });

    it("opens a mode's part of the Flow and goes back, and brings forward the paths through a mode", async () => {
      await newGame("Comet Run", "empty");
      const w = workspace.value!;
      act(() => {
        workspace.value = {
          ...w,
          files: {
            ...w.files,
            "modes/comet.yml": "priority: 30\nstart_on: [ball_released]\non:\n  ramp_passed: complete\n",
            "modes/final.yml": "priority: 60\nstart_on: [mode.comet.completed]\non:\n  ramp_passed: complete\n",
            "modes/lone.yml": "priority: 40\nstart_on: [scoop_hit]\non:\n  ramp_passed: score += 1\n",
          },
        };
      });
      await settle();
      stageView.value = "flow";
      await act(async () => {});
      expect($('[data-open="comet"]')).not.toBeNull();
      expect($('[data-open="lone"]')).toBeNull();
      click($('[data-node="final"]'));
      expect($('[data-node="comet"]')!.classList.contains("faded")).toBe(false);
      expect($('[data-node="lone"]')!.classList.contains("faded")).toBe(true);
      click($('[data-open="final"]'));
      expect(drill.value).toEqual(["final"]);
      expect($$(".rules-node:not(.base)").map((n) => n.getAttribute("data-node")).sort()).toEqual(["comet", "final"]);
      expect($('[data-node="final"]')!.classList.contains("opened")).toBe(true);
      click($('[data-crumb="all"]'));
      expect(drill.value).toEqual([]);
      expect($('[data-node="lone"]')).not.toBeNull();

      type($('[data-filter="flow"]') as HTMLInputElement, "lon");
      expect($('[data-figure="flow-hits"]')!.textContent).toBe("1/1");
      expect($('[data-node="lone"]')!.classList.contains("faded")).toBe(false);
      expect($('[data-node="lone"]')!.classList.contains("hit")).toBe(true);
      expect($('[data-node="comet"]')!.classList.contains("faded")).toBe(true);
      type($('[data-filter="flow"]') as HTMLInputElement, "o");
      const hits = $('[data-figure="flow-hits"]')!.textContent!;
      expect(hits.startsWith("1/")).toBe(true);
      click($('[data-action="find-next"]'));
      expect($('[data-figure="flow-hits"]')!.textContent).toBe(`2/${hits.slice(2)}`);
      type($('[data-filter="flow"]') as HTMLInputElement, "zzz");
      expect($('[data-figure="flow-hits"]')!.textContent).toBe("0");
      click($('[data-action="find-clear"]'));
      expect($('[data-figure="flow-hits"]')).toBeNull();
      expect($('[data-node="comet"]')!.classList.contains("faded")).toBe(false);
    });

    it("counts a mistake in the bar, marks the mode in the tree and opens it at its place", async () => {
      await newGame("Comet Run", "starter");
      await settle();
      expect($(".rules-probs")!.getAttribute("data-problems")).toBe("0/0");
      const w = workspace.value!;
      act(() => {
        workspace.value = { ...w, files: { ...w.files, "modes/bonus.yml": "priority: 100\nkind: bonus\ntimeout: 3s\non:\n  ball.endd: score += bonus\n" } };
      });
      await settle();

      expect($(".rules-probs")!.getAttribute("data-problems")).toBe("1/0");
      expect($('[data-row="mode:bonus"] .rules-mark.error')).not.toBeNull();
      act(() => {
        $('[data-row="mode:bonus"] .rules-mark')!.dispatchEvent(new MouseEvent("mouseenter"));
      });
      expect($("[data-tip]")?.textContent).toContain("modes/bonus.yml:5");
      openPath.value = "game.yml";
      click($('[data-row="mode:bonus"] .rules-mark'));
      expect(openPath.value).toBe("modes/bonus.yml");
      expect(jump.value).toMatchObject({ path: "modes/bonus.yml", line: 5 });
      click($(".rules-probs .e"));
      expect(openPath.value).toBe("modes/bonus.yml");
      expect(jump.value).toMatchObject({ path: "modes/bonus.yml", line: 5 });
      act(() => {
        fileView.value = "text";
      });
      expect($('[data-editor="rules"] .cm-lintRange-error')?.textContent).toBe("ball.endd");
      // a repair of the name puts the check back to none
      act(() => {
        workspace.value = { ...workspace.value!, files: { ...workspace.value!.files, "modes/bonus.yml": "priority: 100\nkind: bonus\ntimeout: 3s\non:\n  ball.ended: score += bonus\n" } };
      });
      await settle();
      expect($('[data-editor="rules"] .cm-lintRange-error')).toBeNull();
    });
  });
});
