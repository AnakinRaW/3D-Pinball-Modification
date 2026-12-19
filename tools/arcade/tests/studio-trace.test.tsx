// @vitest-environment jsdom
// The trace of the simulated machine's rules on a trace made up here, since the interpreter's watch
// reaches the module only with the binding of the rules' trace: the clock and the figures, the lines
// of a handler and the figures beside them, the Flow at a step, the outcome a run again has to
// repeat, the steps taken from the module, the runs saved for a game and run again, the start from a
// situation, and the panels that list them and open a step in the Rules tab.
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { RUN_FORMAT, RUN_VERSION, type Recording } from "../src/sim/recording";
import { clockOf, figureOf, firedIn, handlerLines, momentAt, outcomeOf, sameOutcome, situationText, type TraceStep } from "../src/sim/rule-trace";
import { tab } from "../src/ui/studio/state";
import { fired, moment } from "../src/ui/studio/tabs/rules/trace-state";
import { openPath, stageView } from "../src/ui/studio/tabs/rules/rules-state";
import { createWorkspace, workspace } from "../src/ui/studio/tabs/rules/workspace";
import { machine } from "../src/ui/studio/tabs/simulate/simulate-state";
import { TraceLeft, TraceList, TraceScrubber } from "../src/ui/studio/tabs/trace/Trace";
import { signal } from "@preact/signals";
import type { Model, State } from "../src/state";
import { watched } from "../src/ui/studio/tabs/trace/trace-state";
import {
  clearTrace,
  collect,
  loadRuns,
  pickedStep,
  rerunAll,
  results,
  runs,
  saveRun,
  showStep,
  startedFrom,
  startHere,
  stepAt,
  steps,
} from "../src/ui/studio/tabs/trace/trace-state";

const COMET = [
  "priority: 30",
  "title: Comet",
  "on:",
  "  mode.comet.started: light ramps amber blink",
  "  group.ramps.collected:",
  "    - score += jackpot",
  "    - sound comet.wav",
  "  group.ramps.cleared: [raise comet_done, complete]",
  "",
].join("\n");

const state = (over: Partial<TraceStep["state"]> = {}): TraceStep["state"] => ({
  player: 0,
  ball: 2,
  scores: [412900, 186300],
  modes: [
    { name: "comet", priority: 30, leftMs: 18200 },
    { name: "base", priority: 0, leftMs: null },
  ],
  values: { jackpot: 38400, comets: 2 },
  counts: { "base.comets": 2 },
  ...over,
});

const STEPS: TraceStep[] = [
  { us: 904_000, event: "ball_in_scoop", handlers: [], started: ["comet"], ended: [], state: state({ scores: [364500, 186300] }) },
  {
    us: 72_480_000,
    event: "ramp_passed:2",
    handlers: [
      { mode: "comet", priority: 30, event: "group.ramps.collected", file: "modes/comet.yml", line: 5, score: 38400 },
      { mode: "base", priority: 0, event: "group.ramps.hit", file: "modes/base.yml", line: 4, score: 10000 },
    ],
    started: [],
    ended: ["skill"],
    state: state(),
  },
];

const memory = () => {
  const items = new Map<string, string>();
  return {
    getItem: (k: string) => items.get(k) ?? null,
    setItem: (k: string, v: string) => void items.set(k, v),
    removeItem: (k: string) => void items.delete(k),
    clear: () => items.clear(),
  };
};

const run = (seed: number): Recording => ({ format: RUN_FORMAT, version: RUN_VERSION, firmware: "0.1.0", config: "", game: "comet-run", seed, events: [], lengthUs: 1_000_000, virtual: [] });

// a module of the trace that hands over the steps given, once
const traced = (given: TraceStep[], situation = true) => {
  let left = [...given];
  return {
    ruleTrace: () => {
      const out = left;
      left = [];
      return out;
    },
    ruleSituation: () => situation,
  };
};

beforeEach(() => {
  vi.stubGlobal("localStorage", memory());
  clearTrace();
  runs.value = [];
});
afterEach(() => {
  vi.unstubAllGlobals();
  machine.value = null;
  workspace.value = null;
});

describe("the trace's figures", () => {
  it("writes the clock in minutes, seconds and milliseconds, and figures with their thousands apart", () => {
    expect(clockOf(72_480_000)).toBe("01:12.480");
    expect(clockOf(0)).toBe("00:00.000");
    expect(figureOf(412900)).toBe("412 900");
    expect(situationText({ ball: 2, values: { comets: 2, scoop: "lit" } })).toBe("ball 2 · comets 2 · scoop lit");
  });

  it("lights a handler's key and the lines below it, with the points beside the line that scores", () => {
    expect(handlerLines(COMET, 5)).toEqual([5, 6, 7]);
    expect(handlerLines(COMET, 4)).toEqual([4]);
    expect(handlerLines(COMET, 99)).toEqual([]);
    const f = firedIn(STEPS[1]!, "modes/comet.yml", COMET);
    expect(f.lit).toEqual([5, 6, 7]);
    expect(f.values.get(6)).toBe("+38 400 → 412 900");
  });

  it("shows the Flow at a step: the modes running, those that ended, and each count with its target", () => {
    const m = momentAt(STEPS, 1, new Map([["count:base.comets", 3]]));
    expect([...m.running]).toEqual(["comet", "base"]);
    expect([...m.ended]).toEqual(["skill"]);
    expect(m.counts.get("count:base.comets")).toBe("2/3");
  });

  it("ends a run with the scores and the modes started, which a run again has to repeat", () => {
    const o = outcomeOf(STEPS);
    expect(o).toEqual({ scores: [412900, 186300], started: ["comet"] });
    expect(sameOutcome(o, { scores: [412900, 186300], started: ["comet"] })).toBe(true);
    expect(sameOutcome(o, { scores: [412900, 186301], started: ["comet"] })).toBe(false);
    expect(sameOutcome(o, { scores: [412900, 186300], started: [] })).toBe(false);
  });
});

describe("the trace of the machine", () => {
  it("takes the module's steps, finds a step by its time, and starts afresh with a fresh machine", () => {
    expect(collect({})).toBe(0);
    expect(collect(traced(STEPS))).toBe(2);
    expect(steps.value).toHaveLength(2);
    expect(stepAt(1_000_000)).toBe(0);
    expect(stepAt(80_000_000)).toBe(1);
    expect(stepAt(0)).toBeNull();
    clearTrace();
    expect(steps.value).toEqual([]);
  });

  it("shows a step in the Rules tab's text and Flow", () => {
    collect(traced(STEPS));
    showStep(1, { "modes/comet.yml": COMET }, "modes/comet.yml", new Map());
    expect(pickedStep.value).toBe(1);
    expect(fired.value?.lit).toEqual([5, 6, 7]);
    expect(moment.value?.running.has("comet")).toBe(true);
    showStep(null, {}, "game.yml", new Map());
    expect(fired.value).toBeNull();
  });

  it("starts from a situation where the module can, and notes it as the trace's first row", () => {
    expect(startHere({}, { ball: 2, values: {} })).toBe(false);
    expect(startHere(traced([], false), { ball: 2, values: {} })).toBe(false);
    expect(startHere(traced(STEPS), { ball: 2, values: { comets: 2 } })).toBe(true);
    expect(steps.value).toEqual([]);
    expect(startedFrom.value).toEqual({ ball: 2, values: { comets: 2 } });
  });

  it("saves runs for a game, reads them again, and marks each run again as ending as saved or not", async () => {
    collect(traced(STEPS));
    saveRun("comet-run", "comet jackpot", run(1));
    saveRun("comet-run", "meteor", run(2));
    runs.value = [];
    loadRuns("comet-run");
    expect(runs.value.map((r) => r.name)).toEqual(["comet jackpot", "meteor"]);
    expect(runs.value[0]!.outcome.scores).toEqual([412900, 186300]);
    const changed = STEPS.map((s, i) => (i === 1 ? { ...s, state: state({ scores: [1, 2] }) } : s));
    await rerunAll(async (r) => (r.seed === 1 ? traced(STEPS) : traced(changed)));
    expect(results.value.get("comet jackpot")).toBe(true);
    expect(results.value.get("meteor")).toBe(false);
  });
});

describe("the trace's panels", () => {
  let root: HTMLElement;
  beforeEach(() => {
    root = document.createElement("div");
    document.body.append(root);
  });
  afterEach(() => {
    render(null, root);
    root.remove();
  });

  it("lists the steps newest first and opens a step's handler in the Rules tab with the scrubber on it", () => {
    createWorkspace("comet-run", { "game.yml": "title: Comet Run\n", "modes/comet.yml": COMET });
    act(() => {
      machine.value = traced(STEPS) as never;
      collect(machine.value);
      startedFrom.value = { ball: 2, values: { comets: 2 } };
      render(<TraceList />, root);
    });
    const items = [...root.querySelectorAll<HTMLButtonElement>("[data-step]")];
    expect(items.map((b) => b.dataset.step)).toEqual(["1", "0"]);
    expect(items[0]!.classList.contains("on")).toBe(true);
    expect(items[0]!.textContent).toContain("ramp_passed:2");
    expect(items[0]!.textContent).toContain("+38 400");
    expect(root.querySelector(".trace-step.from")?.textContent).toContain("ball 2 · comets 2");
    act(() => items[0]!.click());
    expect(tab.value).toBe("rules");
    expect(stageView.value).toBe("flow");
    expect(openPath.value).toBe("modes/comet.yml");
    expect(fired.value?.lit).toEqual([5, 6, 7]);

    act(() => render(<TraceScrubber />, root));
    expect(root.querySelector("[data-testid=scrubber]")?.textContent).toContain("01:12.480");
    act(() => root.querySelector<HTMLButtonElement>("[data-action=step-back]")!.click());
    expect(pickedStep.value).toBe(0);
    expect(fired.value?.lit).toEqual([]);
  });

  it("picks a step of a game without files in the list, since Rules has nothing of it to show", () => {
    workspace.value = null;
    tab.value = "simulate";
    act(() => {
      machine.value = traced(STEPS) as never;
      collect(machine.value);
      render(<TraceList />, root);
    });
    act(() => root.querySelector<HTMLButtonElement>('[data-step="0"]')!.click());
    expect([tab.value, pickedStep.value]).toEqual(["simulate", 0]);
    expect(root.querySelector('[data-step="0"]')!.classList.contains("on")).toBe(true);
  });

  it("shows the players, the modes with their time left, the values watched, the start and the saved runs", () => {
    const game = { id: "comet-run", key: "repo:comet-run", title: "Comet Run" };
    const panel = { model: {} as Model, state: { game: signal(game) } as unknown as State };
    act(() => {
      machine.value = traced(STEPS) as never;
      render(<TraceLeft {...panel} />, root);
      collect(machine.value);
    });
    const rows = (list: string) => [...root.querySelectorAll(`[data-list=${list}] li`)].map((li) => li.textContent);
    expect(rows("players")).toEqual(["▸ Player 1412\u202f900", "Player 2186\u202f300"]);
    expect(rows("modes")).toEqual(["30comet18.2 s", "0base"]);
    const add = root.querySelector<HTMLSelectElement>("[data-action=watch]")!;
    act(() => {
      add.value = "jackpot";
      add.dispatchEvent(new Event("change", { bubbles: true }));
    });
    expect(watched.value).toEqual(["jackpot"]);
    expect(rows("watch")[0]).toContain("38\u202f400");
    expect(root.querySelector<HTMLInputElement>("[data-field=jackpot]")).not.toBeNull();
    act(() => root.querySelector<HTMLButtonElement>("[data-action=start-here]")!.click());
    expect(startedFrom.value).toEqual({ ball: 1, values: { jackpot: 38400 } });
    act(() => {
      runs.value = [{ name: "comet jackpot", run: run(1), outcome: outcomeOf(STEPS) }];
      results.value = new Map([["comet jackpot", false]]);
    });
    expect(rows("runs")[0]).toContain("≠");
    expect(root.querySelector("[data-action=rerun]")).not.toBeNull();
    watched.value = [];
  });
});
