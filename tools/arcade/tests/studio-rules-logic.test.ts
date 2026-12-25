// @vitest-environment jsdom
// The logic of the studio's Rules tab: the files a new game and a new mode start from, read by the
// firmware's loader in WebAssembly, the working copy with its history and its save, the YAML edits by
// an entry's path, the names the text editor completes, the Flow drawn from the loader's rules, the
// check's acceptances and repairs, the shots of the drawing and the dev server's writer of a game's
// files. The tests of the module are skipped where "npm run wasm" has not built it.
import { existsSync, mkdtempSync, readdirSync, readFileSync, statSync, writeFileSync } from "node:fs";
import type { IncomingMessage, ServerResponse } from "node:http";
import { tmpdir } from "node:os";
import { join, relative, resolve } from "node:path";
import { Readable } from "node:stream";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { gameFileOf, LONGEST_GAME_FILE, writeGameFile } from "../server/game-files";
import { loadGameCheck, type GameProblem, type GameRules } from "../src/sim/game-check";
import { lightsOptions } from "../src/sim/lights";
import { sources } from "../src/sources";
import { loadModel } from "../src/state";
import { cardLines } from "../src/ui/studio/tabs/rules/CardView";
import { accept, accepted, acceptKey, applyFix, checked, counts, fixOf, loadAccepted, markOf, quotedOf, runCheck, severityOf, type Finding } from "../src/ui/studio/tabs/rules/check";
import { bare, countId, curveOf, flowOf, litId, modeId, narrowTo, opensPart, pathThrough, searchFlow, type Flow } from "../src/ui/studio/tabs/rules/flow";
import { centerOn, fitView, zoomAt } from "../src/ui/studio/tabs/rules/FlowView";
import { namesFor } from "../src/ui/studio/tabs/rules/Combo";
import { cellKey, eventOf, eventsMatching, eventSummary, keyEvents, matrixOf, SELF, stackOf } from "../src/ui/studio/tabs/rules/matrix";
import { actionWords, eventTitle, titlesOf, wordsOf } from "../src/ui/studio/tabs/rules/event-names";
import { iconOf } from "../src/ui/studio/tabs/rules/GameForm";
import { eventsOf, namesOf, optionsAt } from "../src/ui/studio/tabs/rules/names";
import { folderOf, freeModeName, newGameFiles, RECIPES, recipeFiles, recipeText } from "../src/ui/studio/tabs/rules/recipes";
import { modePill, sectionOfLine } from "../src/ui/studio/tabs/rules/Rules";
import { machineShots, partOfEvent, pointOf, shotOfPart, useOfEvent } from "../src/ui/studio/tabs/rules/shot-parts";
import { modeMarks, shotsOf } from "../src/ui/studio/tabs/rules/ShotsView";
import {
  changedPaths,
  createWorkspace,
  filesIn,
  modePaths,
  openWorkspace,
  redo,
  redoStack,
  saveWorkspace,
  setFile,
  undo,
  undoStack,
  workspace,
} from "../src/ui/studio/tabs/rules/workspace";
import { addAction, handlersOf, keysOf, pathAt, placeOf, setAction, setIn, valueOf } from "../src/ui/studio/tabs/rules/yaml-edit";

const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);
const config = readFileSync(resolve("../../firmware/src/resources/config.yml"), "utf8");
const module = existsSync(wasm) ? await loadGameCheck(config) : null;
const built = module !== null && typeof module.checkGame === "function";
const model = loadModel(sources);

// Reads every text file of a game's folder by its path inside the folder.
function readFolder(folder: string): Record<string, string> {
  const out: Record<string, string> = {};
  const walk = (dir: string) => {
    for (const name of readdirSync(dir)) {
      const file = join(dir, name);
      if (statSync(file).isDirectory()) walk(file);
      else if (/\.(yml|lights)$/.test(name)) out[relative(folder, file).replace(/\\/g, "/")] = readFileSync(file, "utf8").replace(/\r\n/g, "\n");
    }
  };
  walk(folder);
  return out;
}
const nebula = readFolder(resolve("../../firmware/tests/test_game-loader/nebula-run"));
const errorsOf = (problems: GameProblem[]) => problems.filter((p) => severityOf(p) === "error");

// Node's own localStorage has no methods without a file, so the tests keep the storage in a map.
class MemoryStorage {
  private items = new Map<string, string>();
  get length() {
    return this.items.size;
  }
  clear() {
    this.items.clear();
  }
  getItem(key: string) {
    return this.items.get(key) ?? null;
  }
  setItem(key: string, value: string) {
    this.items.set(key, String(value));
  }
  removeItem(key: string) {
    this.items.delete(key);
  }
  key(i: number) {
    return [...this.items.keys()][i] ?? null;
  }
}
beforeEach(() => vi.stubGlobal("localStorage", new MemoryStorage()));
afterEach(() => {
  vi.unstubAllGlobals();
  workspace.value = null;
  accepted.value = new Set();
  checked.value = null;
});

describe("a new game and a new mode", () => {
  it("names the folder after the title", () => {
    expect(folderOf("Comet Run!")).toBe("comet-run");
    expect(folderOf("  Über  Tag 2 ")).toBe("uber-tag-2");
  });

  it("starts empty with a base mode, as the starter with a ball save and a bonus, or as a copy under a new title", () => {
    expect(Object.keys(newGameFiles("Comet Run", { kind: "empty" })).sort()).toEqual(["game.yml", "modes/base.yml"]);
    expect(Object.keys(newGameFiles("Comet Run", { kind: "starter" })).sort()).toEqual(["game.yml", "modes/ball_save.yml", "modes/base.yml", "modes/bonus.yml"]);
    const copy = newGameFiles("Yes", { kind: "copy", files: { "game.yml": "format: 1\ntitle: Old\n", "modes/a.yml": "priority: 1\n" } });
    expect(copy["game.yml"]).toBe('format: 1\ntitle: "Yes"\n');
    expect(copy["modes/a.yml"]).toBe("priority: 1\n");
  });

  it("adds the variables a recipe needs to game.yml, once", () => {
    const hurry = RECIPES.find((r) => r.key === "hurry")!;
    const game = newGameFiles("Comet Run", { kind: "empty" });
    const once = recipeFiles(hurry, "ramp_hurry", game);
    expect(valueOf(once["game.yml"]!, ["variables", "ramp_hurry_value"])).toBe(0);
    expect(Object.keys(recipeFiles(hurry, "ramp_hurry", { ...game, ...once }))).toEqual(["modes/ramp_hurry.yml"]);
  });

  it("takes the next free name for a mode", () => {
    expect(freeModeName("mission", {})).toBe("mission");
    expect(freeModeName("mission", { "modes/mission.yml": "", "modes/mission_2.yml": "" })).toBe("mission_3");
  });

  describe.skipIf(!built)("read by the firmware's loader", () => {
    it("reads the empty game and the starter without a mistake", () => {
      for (const kind of ["empty", "starter"] as const) {
        const r = module!.checkGame("comet-run", newGameFiles("Comet Run", { kind }));
        expect(errorsOf(r.problems)).toEqual([]);
        expect(r.title).toBe("Comet Run");
      }
    });

    it("reads every recipe as a mode of the starter", () => {
      for (const recipe of [null, ...RECIPES]) {
        const name = recipe ? `my_${recipe.key}` : "my_empty";
        const starter = newGameFiles("Comet Run", { kind: "starter" });
        const files = { ...starter, ...recipeFiles(recipe, name, starter) };
        const r = module!.checkGame("comet-run", files);
        expect([recipe?.key ?? "empty", errorsOf(r.problems)]).toEqual([recipe?.key ?? "empty", []]);
        expect(r.rules!.modes.map((m) => m.name)).toContain(name);
      }
    });
  });
});

describe("the working copy", () => {
  const game = { key: "repo:comet", id: "comet", source: "repo", text: "title: A\n", files: { "game.yml": "title: A\n" } } as never;

  it("joins the keystrokes of a second into one change, and undoes and redoes it", () => {
    openWorkspace(game);
    setFile("game.yml", "title: AB\n", "typed", 1000);
    setFile("game.yml", "title: ABC\n", "typed", 1500);
    setFile("game.yml", "title: ABCD\n", "typed", 3000);
    expect(undoStack.value).toHaveLength(2);
    expect(undo()).toBe("game.yml");
    expect(workspace.value!.files["game.yml"]).toBe("title: ABC\n");
    undo();
    expect(workspace.value!.files["game.yml"]).toBe("title: A\n");
    expect(undo()).toBeNull();
    redo();
    expect(workspace.value!.files["game.yml"]).toBe("title: ABC\n");
    setFile("modes/a.yml", "priority: 1\n");
    expect(redoStack.value).toEqual([]);
    expect(changedPaths(workspace.value!)).toEqual(["game.yml", "modes/a.yml"]);
  });

  it("keeps the copy in the browser's storage until it equals the folder again", () => {
    openWorkspace(game);
    setFile("game.yml", "title: B\n");
    openWorkspace(game);
    expect(workspace.value!.files["game.yml"]).toBe("title: B\n");
    setFile("game.yml", "title: A\n");
    expect(localStorage.getItem("studio-game:repo:comet")).toBeNull();
  });

  it("saves each changed file through the dev server and removes a deleted one", async () => {
    createWorkspace("comet", { "game.yml": "title: A\n", "modes/a.yml": "priority: 1\n" });
    const calls: string[] = [];
    const fetcher = (async (url: string, init: RequestInit) => {
      calls.push(`${init.method} ${url}`);
      return new Response("ok");
    }) as typeof fetch;
    expect(await saveWorkspace(fetcher)).toBe("2 files written");
    setFile("modes/a.yml", undefined);
    expect(await saveWorkspace(fetcher)).toBe("1 file written");
    expect(calls).toEqual(["POST /game-files/comet/game.yml", "POST /game-files/comet/modes/a.yml", "DELETE /game-files/comet/modes/a.yml"]);
    expect(changedPaths(workspace.value!)).toEqual([]);
    expect(await saveWorkspace(fetcher)).toBe("nothing to write");
  });

  it("lists a game's modes and the files of a folder", () => {
    const w = createWorkspace("comet", { "game.yml": "", "modes/b.yml": "", "modes/a.yml": "", "slides/x.yml": "" });
    expect([...modePaths(w.files).keys()]).toEqual(["a", "b"]);
    expect(filesIn({ ...w, assets: ["audio/hit.wav"] }, "audio")).toEqual(["hit.wav"]);
    expect(filesIn(w, "slides")).toEqual(["x.yml"]);
  });
});

describe("the YAML edits", () => {
  const mode = "priority: 30 # high\nstart_on: [ball_in_scoop]\non:\n  ramp_passed: score += 1\n  bumper_hit:\n    - score += 2\n    - sound pop\n";

  it("reads an entry's value and place, and the path at an offset", () => {
    expect(valueOf(mode, ["priority"])).toBe(30);
    expect(valueOf(mode, ["on", "bumper_hit"])).toEqual(["score += 2", "sound pop"]);
    expect(placeOf(mode, ["on", "bumper_hit"])).toMatchObject({ line: 5, column: 3 });
    expect(pathAt(mode, mode.indexOf("sound pop") + 2)).toEqual(["on", "bumper_hit", 1]);
    expect(keysOf(mode, ["on"])).toEqual(["ramp_passed", "bumper_hit"]);
    expect(valueOf("a: [", ["a"])).toBeUndefined();
  });

  it("changes a scalar in place, keeping the comment, and adds and removes entries", () => {
    expect(setIn(mode, ["priority"], 40)).toBe(mode.replace("30", "40"));
    expect(setIn(mode, ["title"], "Hurry up")).toContain("title: Hurry up");
    expect(setIn(mode, ["on", "ramp_passed"], undefined)).not.toContain("ramp_passed");
  });

  it("reads the handlers and adds, changes and removes their actions", () => {
    expect(handlersOf(mode).map((h) => [h.event, h.actions, h.line])).toEqual([
      ["ramp_passed", ["score += 1"], 4],
      ["bumper_hit", ["score += 2", "sound pop"], 5],
    ]);
    const later = handlersOf("on:\n  ball_drained:\n    after 1500ms: ball.add\n")[0]!;
    expect([later.actions, later.after]).toEqual([["ball.add"], "1500ms"]);
    const added = addAction(mode, "ramp_passed", "light scoop amber");
    expect(valueOf(added, ["on", "ramp_passed"])).toEqual(["score += 1", "light scoop amber"]);
    expect(valueOf(addAction(mode, "orbit_passed", "score += 5"), ["on", "orbit_passed"])).toBe("score += 5");
    expect(valueOf(setAction(mode, "bumper_hit", 0, undefined), ["on", "bumper_hit"])).toBe("sound pop");
    expect(valueOf(setAction(mode, "bumper_hit", 1, "sound bell"), ["on", "bumper_hit"])).toEqual(["score += 2", "sound bell"]);
    expect(setAction(mode, "ramp_passed", 0, undefined)).not.toContain("ramp_passed");
  });
});

describe("the names the text editor completes", () => {
  const rules = {
    modes: [
      { name: "base", group: null, objects: [], handlers: [{ event: "bumper_hit", take: false, afterMs: 0, actions: ["raise comet_lit"] }] },
      { name: "comet", group: "missions", objects: [{ kind: "counter", name: "hits" }], handlers: [] },
    ],
    objects: [{ kind: "shot", name: "scoop" }, { kind: "group", name: "lanes" }],
    variables: [{ name: "score" }],
    settings: [],
    intro: { actions: [] },
    postGame: { actions: [] },
  } as unknown as GameRules;
  const n = namesOf(rules, { slides: ["comet"], audio: ["pop.wav"], lights: [] }, ["scoop", "arrow_center"]);
  const at = (path: string, text: string) => optionsAt(n, path, text, text.length)?.options.map((o) => o.label) ?? null;

  it("gathers the modes, groups, shots, objects, raised events and lamps", () => {
    expect(n.modes).toEqual(["base", "comet"]);
    expect(n.groups).toEqual(["missions"]);
    expect(n.shots).toEqual(["scoop"]);
    expect(n.raised).toEqual(["comet_lit"]);
    expect(n.lamps).toEqual(expect.arrayContaining(["arrow_center", "perimeter", "lanes"]));
    const events = eventsOf(n);
    expect(events).toEqual(expect.arrayContaining(["ramp_passed:3", "play.started", "mode.comet.completed", "mode.missions.started", "counter.hits.done", "shot.scoop.collected", "comet_lit"]));
    // the machine config's hit targets add the test target, target_hit:3
    expect(events).toEqual(expect.arrayContaining(["bell_hit:2", "target_hit:3"]));
    expect(events).not.toContain("target_hit:4");
  });

  it("offers goal.reached only to a game whose top or one of whose choices names a goal", () => {
    expect(eventsOf(n)).not.toContain("goal.reached");
    const race = { ...rules, options: [{ name: "play", choices: [{ name: "race", goal: { reach: "score >= 50" } }] }] } as unknown as GameRules;
    expect(eventsOf(namesOf(race, { slides: [], audio: [], lights: [] }, []))).toContain("goal.reached");
    expect(eventsOf(namesOf({ ...rules, goal: { reach: "score >= 50" } } as unknown as GameRules, { slides: [], audio: [], lights: [] }, []))).toContain("goal.reached");
  });

  it("offers events under on: and in start_on, commands on an action line and their arguments after it", () => {
    expect(at("modes/a.yml", "on:\n  ramp_")).toContain("ramp_passed:2");
    expect(at("modes/a.yml", "start_on: [ball_")).toContain("ball_in_scoop");
    expect(at("modes/a.yml", "start_on:\n  - mode.")).toContain("mode.comet.ended");
    expect(at("modes/a.yml", "on:\n  bumper_hit: ")).toEqual(expect.arrayContaining(["start", "sound", "score"]));
    expect(at("modes/a.yml", "on:\n  bumper_hit:\n    - start ")).toEqual(["base", "comet", "missions"]);
    expect(at("modes/a.yml", "on:\n  bumper_hit: sound ")).toEqual(["pop.wav"]);
    expect(at("modes/a.yml", "on:\n  bumper_hit: light scoop ")).toContain("amber");
    expect(at("modes/a.yml", "slide: ")).toEqual(["comet"]);
    expect(at("game.yml", "card:\n  - title: A\n    explore: ")).toEqual(["base", "comet"]);
    expect(at("modes/a.yml", "priority: ")).toBeNull();
  });
});

describe("the Flow", () => {
  // a chain a > b > c with a branch b > d, and e apart
  const box = { x: 0, y: 0, w: 10, h: 10 };
  const chain: Flow = {
    nodes: ["a", "b", "c", "d", "e"].map((m) => ({ id: modeId(m), mode: m, priority: 10, start: null, column: "play" as const, ...box })),
    steps: [],
    edges: [
      { from: modeId("a"), to: modeId("b"), label: null },
      { from: modeId("b"), to: modeId("c"), label: null },
      { from: modeId("b"), to: modeId("d"), label: null },
    ],
    base: null,
    width: 400,
    height: 200,
    columns: [],
  };

  it("brings forward the paths through an element or an edge, and nothing beside them", () => {
    const viaB = pathThrough(chain, { node: modeId("b") });
    expect([...viaB.ids].sort()).toEqual([modeId("a"), modeId("b"), modeId("c"), modeId("d")]);
    const viaEdge = pathThrough(chain, { edge: `${modeId("b")}>${modeId("c")}` });
    expect([...viaEdge.ids].sort()).toEqual([modeId("b"), modeId("c")]);
    expect(pathThrough(chain, { node: modeId("a") }).ids.has(modeId("c"))).toBe(false);
    expect(viaEdge.edges.has(`${modeId("b")}>${modeId("d")}`)).toBe(false);
    expect(opensPart(chain, "b")).toBe(true);
    expect(opensPart(chain, "e")).toBe(false);
  });

  it("fits the Flow into the stage and zooms around the point under the pointer", () => {
    const fit = fitView(chain, 832, 600);
    expect(fit.s).toBe(1.25);
    expect(fit.x).toBe((832 - 400 * 1.25) / 2);
    expect(fitView(chain, 232, 600).s).toBe(0.8);
    expect(fitView(chain, 232, 600, true).s).toBeCloseTo(0.5);
    const z = zoomAt({ s: 1, x: 10, y: 20 }, 2, 110, 120);
    expect(z).toEqual({ s: 2, x: -90, y: -80 });
    expect(zoomAt({ s: 1, x: 0, y: 0 }, 100, 0, 0).s).toBe(3);
  });

  it("finds the modes and steps whose name, title or owner holds a text, left to right, and centers one", () => {
    expect(searchFlow(chain, "  ")).toBeNull();
    expect(searchFlow(chain, "")).toBeNull();
    const one = searchFlow(chain, "B")!;
    expect(one.hits.map((h) => h.id)).toContain(modeId("b"));
    expect(one.hits.map((h) => h.x)).toEqual([...one.hits.map((h) => h.x)].sort((a, b) => a - b));
    expect(searchFlow(chain, "nothing such")!.hits).toEqual([]);
    const titled = searchFlow(chain, "Bridge", (m) => (m === "c" ? "Bridge" : m))!;
    expect(titled.hits.map((h) => h.id)).toEqual([modeId("c")]);
    const box = { id: "x", x: 100, y: 50, w: 40, h: 20 };
    const v = centerOn({ s: 0.5, x: 0, y: 0 }, box, 800, 600);
    expect(v.s).toBe(0.8);
    expect(v.x + (box.x + box.w / 2) * v.s).toBe(400);
    expect(v.y + (box.y + box.h / 2) * v.s).toBe(300);
    expect(centerOn({ s: 2, x: 0, y: 0 }, box, 800, 600).s).toBe(2);
  });

  it("strips the source and the condition of an event", () => {
    expect(bare("ramp_passed:2")).toBe("ramp_passed");
    expect(bare("shot.scoop.collected {score > 5}")).toBe("shot.scoop.collected");
  });

  describe.skipIf(!built)("drawn from the loader's rules", () => {
    it("lays the starter's modes into the columns of the ball, and leaves the base out of the nodes", () => {
      const r = module!.checkGame("comet-run", newGameFiles("Comet Run", { kind: "starter" }));
      const flow = flowOf(r.rules!);
      expect(flow.base).toBe("base");
      expect(flow.nodes.map((n) => [n.mode, n.column])).toEqual(expect.arrayContaining([["ball_save", "start"], ["bonus", "end"]]));
      expect(flow.nodes.some((n) => n.mode === "base")).toBe(false);
    });

    it("draws a counter as a step that leads into the mode its end starts, with no node over another", () => {
      const files: Record<string, string> = {
        ...newGameFiles("Comet Run", { kind: "empty" }),
        "modes/comet.yml": recipeText(RECIPES.find((r) => r.key === "mission")!, "comet"),
        "modes/final.yml": "priority: 60\nstart_on: [mode.comet.completed]\non:\n  mode.final.started: light scoop amber\n",
      };
      files["game.yml"] += "shots:\n  scoop: {event: ball_in_scoop}\n";
      const r = module!.checkGame("comet-run", files);
      expect(errorsOf(r.problems)).toEqual([]);
      const flow = flowOf(r.rules!);
      expect(flow.steps.map((s) => s.id)).toEqual(expect.arrayContaining([countId("comet", "comet_hits"), litId("scoop")]));
      expect(flow.edges).toContainEqual(expect.objectContaining({ from: modeId("comet"), to: modeId("final"), label: "completed" }));
      const boxes = [...flow.nodes, ...flow.steps];
      for (const a of boxes)
        for (const b of boxes)
          if (a !== b) expect(a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y).toBe(true);
      for (const e of flow.edges) expect(curveOf(flow, e)).not.toBeNull();
    });

    it("lays a game out in layers, a ball's start left of the play and its end right of it, most edges routed from their element", () => {
      const r = module!.checkGame("nebula-run", nebula);
      const flow = flowOf(r.rules!);
      const boxes = [...flow.nodes, ...flow.steps];
      const play = boxes.filter((b) => !("column" in b) || b.column === "play");
      const left = Math.min(...play.map((b) => b.x));
      const right = Math.max(...play.map((b) => b.x + b.w));
      for (const n of flow.nodes.filter((n) => n.column === "start")) expect(n.x + n.w).toBeLessThanOrEqual(left);
      for (const n of flow.nodes.filter((n) => n.column === "end")) expect(n.x).toBeGreaterThanOrEqual(right);
      const byId = new Map(boxes.map((b) => [b.id, b]));
      const routed = flow.edges.filter((e) => e.points);
      expect(routed.length).toBeGreaterThan(flow.edges.length / 2);
      for (const e of flow.edges) expect(curveOf(flow, e)).not.toBeNull();
      for (const e of routed) {
        const [fx, fy] = e.points![0]!;
        const a = byId.get(e.from)!;
        expect(fx >= a.x - 1 && fx <= a.x + a.w + 1 && fy >= a.y - 1 && fy <= a.y + a.h + 1).toBe(true);
      }
      expect(new Set(boxes.map((b) => Math.round(b.x + b.w / 2))).size).toBeLessThanOrEqual(11);
    });

    it("draws a game of the loader test and narrows it to a line of its card", () => {
      const r = module!.checkGame("nebula-run", nebula);
      expect(errorsOf(r.problems)).toEqual([]);
      const flow = flowOf(r.rules!);
      expect(flow.nodes.length).toBeGreaterThan(10);
      const line = cardLines(nebula["game.yml"]!).find((l) => l.explore)!;
      const shown = narrowTo(flow, line.explore, line.shots);
      expect(shown.has(modeId(line.explore!))).toBe(true);
      expect(shown.size).toBeLessThan(flow.nodes.length + flow.steps.length);
      const narrowed = flowOf(r.rules!, shown);
      expect(narrowed.nodes.map((n) => n.id)).toContain(modeId(line.explore!));
      expect(narrowed.nodes.length + narrowed.steps.length).toBeLessThanOrEqual(shown.size);
      expect(narrowed.edges.every((e) => shown.has(e.from) && shown.has(e.to))).toBe(true);
    });
  });
});

describe("the check", () => {
  const none = { entry: null, also: null, seed: null };
  const warning: Finding = { file: "modes/a.yml", line: 3, column: 3, text: "mode a never ends", severity: "warning", entry: "mode a", also: null, seed: null };
  const mistake: Finding = { file: "modes/a.yml", line: 4, column: 16, text: '"scop": word unknown to the command at column 7', severity: "mistake", ...none };

  it("keeps an accepted warning by its text and its entry, and counts what stays shown", () => {
    checked.value = { title: "A", problems: [warning, mistake], rules: null } as never;
    expect(counts.value).toEqual({ errors: 1, warnings: 1 });
    accept("comet", { ...warning, line: 9 });
    expect(counts.value).toEqual({ errors: 1, warnings: 0 });
    expect(loadAccepted("comet").has(acceptKey(warning))).toBe(true);
    accept("comet", warning, false);
    const played: Finding = { ...warning, text: "mode a never ends in 3 of 200 runs", seed: 7 };
    accept("comet", played);
    expect(accepted.value.has(acceptKey({ ...played, text: "mode a never ends in 5 of 200 runs" }))).toBe(true);
    accept("comet", played, false);
    expect(loadAccepted("comet").size).toBe(0);
  });

  it("marks a file with its worst problem", () => {
    expect(markOf([warning, mistake], "modes/a.yml")).toBe("error");
    expect(markOf([warning], "modes/a.yml")).toBe("warning");
    expect(markOf([warning], "game.yml")).toBeNull();
  });

  it("repairs a misspelt name with the closest one the game has", () => {
    const fix = fixOf(mistake, ["scoop", "ramp", "spinner"]);
    expect(fix).toEqual({ wrong: "scop", right: "scoop" });
    expect(applyFix("a\nb\nc\n  bumper_hit: light scop amber\n", mistake, fix!)).toBe("a\nb\nc\n  bumper_hit: light scoop amber\n");
    expect(fixOf(mistake, ["orbit"])).toBeNull();
    const event: Finding = { file: "modes/bonus.yml", line: 4, column: 3, text: 'mode "bonus": event "ball.endd" unknown', severity: "mistake", ...none };
    expect(quotedOf(event, "  ball.endd: score += bonus")).toBe("ball.endd");
    const name: Finding = { file: "modes/a.yml", line: 4, column: 16, text: '"score += fighter_valu": name unknown at column 10', severity: "mistake", ...none };
    expect(fixOf(name, ["fighter_value", "score"], "  ramp_passed: score += fighter_valu")).toEqual({ wrong: "fighter_valu", right: "fighter_value" });
    expect(fixOf(event, ["bonus", "ball.ended"], "  ball.endd: score += bonus")).toEqual({ wrong: "ball.endd", right: "ball.ended" });
  });

  it("hands the folder's other files to the loader as empty files", () => {
    const w = createWorkspace("comet", { "game.yml": "title: A\n" });
    let seen: Record<string, string> = {};
    const fake = { checkGame: (_id: string, files: Record<string, string>) => ((seen = files), { title: "A", problems: [], rules: null }) };
    runCheck(fake as never, { ...w, assets: ["audio/pop.wav"] });
    expect(seen).toEqual({ "audio/pop.wav": "", "game.yml": "title: A\n" });
  });
});

describe("the editor's views of a file", () => {
  it("reads the card's lines, the shots and what a mode lights and starts on", () => {
    const game = "card:\n  - title: COMETS\n    text: Hit the ramps\n    explore: comet\n    shots: [scoop]\n  - {title: BONUS, text: x}\nshots:\n  scoop: {event: ball_in_scoop, lamp: scoop}\n";
    expect(cardLines(game)).toEqual([
      { title: "COMETS", text: "Hit the ramps", explore: "comet", shots: ["scoop"] },
      { title: "BONUS", text: "x", explore: null, shots: [] },
    ]);
    // the machine's scoop with the lamp game.yml overrides, the machine's orbit a mode names, and a shot
    // game.yml adds
    const files = {
      "game.yml": game.replace("lamp: scoop}", "lamp: arrow_center}\n  bonus: {event: \"screen_tapped:1\"}"),
      "modes/base.yml": "on:\n  shot.orbit.hit: score += 1\n",
    };
    expect(shotsOf(files)).toEqual([
      { name: "scoop", title: "Scoop", event: "ball_in_scoop", lamp: "arrow_center", place: "ball-scoop", machine: true, entry: true },
      { name: "orbit", title: "Orbit", event: "orbit_passed", lamp: undefined, place: "ir-orbit-top", machine: true, entry: false },
      { name: "bonus", title: undefined, event: "screen_tapped:1", lamp: undefined, place: undefined, machine: false, entry: true },
    ]);
    const marks = modeMarks("start_on: [shot.scoop.collected]\nlamps:\n  target_right: {color: red, effect: blink}\non:\n  mode.a.started: light ramps amber blink\n");
    expect([...marks.lit]).toEqual([["ramps", "amber blink"]]);
    expect([...marks.lamps]).toEqual([["target_right", "red blink"]]);
    expect(marks.starts).toEqual(["scoop"]);
  });

  it("finds the section of a line, the pill of a mode and the icon of an action", () => {
    const game = "title: A\nshots:\n  scoop: {}\nvariables:\n  score: 0\n";
    expect([1, 3, 5].map((l) => sectionOfLine(game, l))).toEqual(["title", "shots", "variables"]);
    expect(modePill("priority: 30\n")).toBe("30");
    expect(modePill("priority: 100\nkind: bonus\n")).toBe("B");
    expect(["score += 5", "sound pop", "light scoop amber", "start comet", "ball.add"].map((a) => iconOf(a).cls)).toEqual(["score", "sound", "light", "mode", "other"]);
  });
});

describe("the shots of the drawing", () => {
  it("makes a shot of each part the ball aims at, with the machine's event and lamp", () => {
    expect(shotOfPart("ramp-blue")).toMatchObject({ name: "blue", event: "ramp_passed:2", lamp: "arrow_center" });
    expect(shotOfPart("ir-scoop")?.name).toBe("scoop");
    expect(shotOfPart("flipper-left")).toBeNull();
    expect(partOfEvent("top_lane_passed:3")?.name).toBe("lane_3");
  });

  it("places every shot's mark on a part of the drawing, and names only lamps of the machine config", () => {
    const lamps = new Set(model.hw.lamps.map((l) => l.name));
    const events = ["ramp_passed:1", "ramp_passed:2", "ramp_passed:3", "sea_lion_shot", "ball_in_scoop", "orbit_passed", "top_lane_passed:1", "inlane_passed:4", "target_hit:2", "bumper_hit:1", "bell_hit:2"];
    for (const event of events) {
      const s = partOfEvent(event)!;
      expect([event, pointOf(model.pf, s)]).not.toEqual([event, null]);
      if (s.lamp) expect([event, lamps.has(s.lamp)]).toEqual([event, true]);
    }
  });
});

describe("the dev server's writer of a game's files", () => {
  const post = (folder: string, url: string, body: string, method = "POST") =>
    new Promise<{ status: number; text: string; handled: boolean }>((done) => {
      const request = Object.assign(Readable.from([Buffer.from(body)]), { url, method }) as unknown as IncomingMessage;
      let status = 200;
      const response = {
        set statusCode(s: number) {
          status = s;
        },
        setHeader: () => undefined,
        end: (text: string) => done({ status, text, handled: true }),
      } as unknown as ServerResponse;
      if (!writeGameFile(folder, request, response)) done({ status: 0, text: "", handled: false });
    });

  it("names only the files a game may hold", () => {
    expect(gameFileOf("/game-files/comet-run/modes/a.yml")).toEqual({ id: "comet-run", path: "modes/a.yml" });
    expect(gameFileOf("/game-files/comet-run/audio/pop.wav")).toEqual({ id: "comet-run", path: "audio/pop.wav" });
    expect(gameFileOf("/game-files/comet-run/../secret.yml")).toBeNull();
    expect(gameFileOf("/game-files/..%2Fx/game.yml")).toBeNull();
    expect(gameFileOf("/game-files/comet-run/modes/a.txt")).toBeNull();
    expect(gameFileOf("/game-files/comet-run/thumbnail.img")).toEqual({ id: "comet-run", path: "thumbnail.img" });
  });

  it("takes a video longer than any other file", async () => {
    const folder = mkdtempSync(join(tmpdir(), "games-"));
    const long = "x".repeat(LONGEST_GAME_FILE + 1);
    expect((await post(folder, "/game-files/comet/video/clip.rgb", long)).status).toBe(200);
    expect((await post(folder, "/game-files/comet/audio/clip.wav", long)).status).toBe(413);
  });

  it("writes a new file with its folder, keeps the line ends of one that stands there, and removes one", async () => {
    const folder = mkdtempSync(join(tmpdir(), "games-"));
    expect((await post(folder, "/game-files/comet/modes/a.yml", "priority: 1\n")).text).toBe("games/comet/modes/a.yml written");
    expect(readFileSync(join(folder, "comet/modes/a.yml"), "utf8")).toBe("priority: 1\n");
    writeFileSync(join(folder, "comet/game.yml"), "title: A\r\n");
    await post(folder, "/game-files/comet/game.yml", "title: B\nplayers: 2\n");
    expect(readFileSync(join(folder, "comet/game.yml"), "utf8")).toBe("title: B\r\nplayers: 2\r\n");
    expect((await post(folder, "/game-files/comet/modes/a.yml", "", "DELETE")).status).toBe(200);
    expect(existsSync(join(folder, "comet/modes/a.yml"))).toBe(false);
    expect((await post(folder, "/game-files/comet/notes.txt", "x")).status).toBe(404);
    expect((await post(folder, "/game-files/comet/game.yml", "", "GET")).handled).toBe(false);
  });
});

describe("the fields that take a name", () => {
  it("lists every name before the typing, then those holding the text, those starting with it first", () => {
    const names = ["ball_drained", "ramp_passed", "drain_hit", "ball.ended"];
    expect(namesFor(names, null)).toEqual(names);
    expect(namesFor(names, "drain")).toEqual(["drain_hit", "ball_drained"]);
    expect(namesFor(names, "RAMP")).toEqual(["ramp_passed"]);
  });
});

describe("what each event does in each mode", () => {
  it("names an event in words from the game's titles, the machine's parts and the ID's words", () => {
    const files = {
      "game.yml": "shots:\n  red: {event: \"ramp_passed:3\", title: Red ramp}\n  hole: {event: ball_in_scoop}\n",
      "modes/town.yml": "priority: 55\ntitle: Town Dungeon\n",
    };
    const rules = { objects: [{ kind: "shot", name: "hole", event: "ball_in_scoop" }], modes: [] } as unknown as GameRules;
    const t = titlesOf(rules, files);
    expect(eventTitle("shot.red.collected", t)).toBe("Red ramp collected");
    expect(eventTitle("shot.hole.hit", t)).toBe("Scoop hit");
    expect(eventTitle("shot.nowhere.hit", t)).toBe("Nowhere hit");
    expect(eventTitle("mode.town.completed", t)).toBe("Town Dungeon completed");
    expect(eventTitle(`mode.${SELF}.started`, t)).toBe("Mode started");
    expect(eventTitle("group.top_lanes.collected", t)).toBe("Top lanes collected");
    expect(eventTitle("timer.strike.done", t)).toBe("Strike timer done");
    expect(eventTitle("ramp_passed:3", t)).toBe("Red ramp passed");
    expect(eventTitle("bumper_hit:2", t)).toBe("Bumper 2 hit");
    expect(eventTitle("ball_drained", t)).toBe("Ball drained");
    expect(eventTitle("flipper_pressed:1", t)).toBe("Flipper pressed 1");
    expect(eventTitle("ball.ended", t)).toBe("Ball ended");
    expect(wordsOf("top_lanes")).toBe("Top lanes");
    expect(actionWords("score += 3000000 + 500000 * dragon_level[hero]", t)).toBe("Adds to Score");
    expect(actionWords("dragon_level[hero] = min(10, dragon_level[hero] + 1)", t)).toBe("Sets Dragon level");
    expect(actionWords("shields -= 1", t)).toBe("Takes from Shields");
    expect(actionWords("start town", t)).toBe("Starts Town Dungeon");
    expect(actionWords("start quests (find(quest_done, 0))", t)).toBe("Starts Quests");
    expect(actionWords("light red green", t)).toBe("Lights Red ramp");
    expect(actionWords("complete", t)).toBe("Completes");
    expect(actionWords("award loot", t)).toBe("Awards Loot");
    expect(actionWords("raise ramp_passed:3", t)).toBe("Raises Red ramp passed");
    expect(actionWords("timer.add level (8s)", t)).toBe("Adds time to Level");
    expect(actionWords("extra_ball", t)).toBe("Extra ball");
    expect(actionWords("wobble x", t)).toBe("Wobble");
    expect(eventTitle("shot.red.hit", titlesOf(null, null))).toBe("Red hit");
  });

  it("splits a handler's key into its events, keeping a | inside a condition", () => {
    expect(keyEvents("(ramp_passed | orbit_passed{a | b})")).toEqual(["ramp_passed", "orbit_passed{a | b}"]);
    expect(eventOf("shot.scoop.collected{balls.in_play == 1}", "chest")).toEqual({ event: "shot.scoop.collected", condition: "balls.in_play == 1" });
    expect(eventOf("mode.chest.started", "chest").event).toBe(`mode.${SELF}.started`);
    expect(eventOf("mode.comet.completed", "chest").event).toBe("mode.comet.completed");
  });

  it.runIf(built)("puts a game's modes by priority against its events, with starts, takes, covered cells and warnings", () => {
    const cavern = readFolder(resolve("../../firmware/tests/test_game-loader/cavern-guild"));
    const r = module!.checkGame("cavern-guild", cavern);
    const m = matrixOf(r.rules!, r.problems, cavern);
    const priorities = m.modes.map((x) => x.priority);
    expect(priorities).toEqual([...priorities].sort((a, b) => b - a));
    const takers = m.events.map((e) => m.modes.filter((x) => m.cells.has(cellKey(x.name, e))).length);
    expect(takers).toEqual([...takers].sort((a, b) => b - a));
    const save = m.cells.get(cellKey("ball_save", "ball_drained"))!;
    expect(save.entries[0]).toMatchObject({ kind: "handler", take: true, at: { file: "modes/ball_save.yml", line: 9 } });
    expect(save.findings.map((f) => f.line)).toContain(9);
    expect(m.cells.get(cellKey("crawl_save", "ball_drained"))!.coveredBy).toEqual(["ball_save"]);
    expect(m.cells.get(cellKey("ritual", "ball_drained"))!.coveredBy).toEqual(expect.arrayContaining(["ball_save", "crawl_save", "shield"]));
    const start = m.cells.get(cellKey("ball_save", "ball_released"))!.entries[0]!;
    expect(start).toMatchObject({ kind: "start", condition: "saved == 0", at: { file: "modes/ball_save.yml", line: 4 } });
    expect(eventsMatching(m, "DRAIN")).toEqual(expect.arrayContaining(["ball_drained"]));
    expect(eventsMatching(m, "drain").every((e) => e.includes("drain"))).toBe(true);
    const sharedOnly = eventsMatching(m, "", true);
    expect(sharedOnly).toContain("ball_drained");
    expect(sharedOnly.length).toBeLessThan(m.events.length / 2);
    expect(sharedOnly.some((e) => e.startsWith(`mode.${SELF}.`))).toBe(false);
    expect(eventsMatching(m, "", false)).toEqual(m.events);
    const t = titlesOf(r.rules!, cavern);
    expect(eventsMatching(m, "red ramp", false, (e) => eventTitle(e, t))).toEqual(expect.arrayContaining(["shot.red.collected"]));
    const stack = stackOf(m, "ball_drained");
    expect(stack.map((c) => c.mode).slice(0, 2)).toEqual(["ball_save", "crawl_save"]);
    expect(stack.every((c) => c.event === "ball_drained")).toBe(true);
    const sum = eventSummary(m, "ball_drained");
    expect(sum.modes).toBe(stack.length);
    expect(sum.covered).toBeGreaterThanOrEqual(3);
    expect(sum.findings.length).toBeGreaterThan(0);
  });
});

describe("the machine's parts on the playfield", () => {
  const pf = loadModel(sources).pf;

  it("places the orbit on its sensor, and every bumper and bell on its part", () => {
    expect(pointOf(pf, { event: "orbit_passed" })).toEqual((pf.items.get("ir-orbit-top") as { point: number[] }).point);
    for (const event of ["bumper_hit:1", "bumper_hit:2", "bumper_hit:3", "bell_hit:1", "bell_hit:2"]) {
      const part = machineShots().find((s) => s.event === event)!;
      expect(pointOf(pf, { place: part.place })).not.toBeNull();
    }
  });

  it("finds the first line of a mode that takes an event, by its source or by every source", () => {
    const files = { "game.yml": "bumper_hit: 1\n", "modes/a.yml": "# bumper_hit:2\non:\n  bumper_hit:2: score += 10\n", "modes/b.yml": "on:\n  bumper_hit: score += 1\n" };
    expect(useOfEvent(files, "bumper_hit:2")).toEqual({ path: "modes/a.yml", line: 3 });
    expect(useOfEvent(files, "bumper_hit:3")).toEqual({ path: "modes/b.yml", line: 2 });
    expect(useOfEvent(files, "bell_hit:1")).toBeNull();
  });
});
