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
import { bare, countId, curveOf, flowOf, litId, modeId, narrowTo, opensPart, pathThrough, type Flow } from "../src/ui/studio/tabs/rules/flow";
import { fitView, zoomAt } from "../src/ui/studio/tabs/rules/FlowView";
import { namesFor } from "../src/ui/studio/tabs/rules/Combo";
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
      expect(flow.edges).toContainEqual({ from: modeId("comet"), to: modeId("final"), label: "completed" });
      const boxes = [...flow.nodes, ...flow.steps];
      for (const a of boxes)
        for (const b of boxes)
          if (a !== b) expect(a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y).toBe(true);
      for (const e of flow.edges) expect(curveOf(flow, e)).not.toBeNull();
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
    expect(shotsOf(game)).toEqual([{ name: "scoop", event: "ball_in_scoop", lamp: "scoop", place: undefined }]);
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
