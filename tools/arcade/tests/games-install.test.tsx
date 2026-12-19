// @vitest-environment jsdom
// A game's version, and the install of a repository game on the machine over the fake card
// service: a game the machine lacks is installed, an older one is updated, a current one is left. Play
// opens a game the firmware carries in the play view. The launch card lists the mistakes the
// firmware's loader finds and opens the rules explorer on what it reads. It shows the options of a game
// and the lists of high scores a game of the card keeps.
import { render } from "preact";
import { act } from "preact/test-utils";
import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { CardLink } from "../src/link/card-link";
import { FIRMWARE_GAMES, compareVersions, gamesFromFiles, installOf, readGame, readMachineGames } from "../src/model/games";
import { sources } from "../src/sources";
import { createState, loadModel, type State } from "../src/state";
import { lightsOptions } from "../src/sim/lights";
import { GamesView } from "../src/ui/Games";
import { connection } from "../src/ui/machine/connection";
import { bytes, FakeProgram, text } from "./fake-program";

// the module's bytes from disk, since the test environment cannot fetch them
const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);

describe("a game's version", () => {
  it("is read from game.yml and compared part by part as numbers", () => {
    expect(readGame("repo", "star", "games/star/game.yml", "format: 1\nversion: 1.2.0\n").version).toBe("1.2.0");
    expect(readGame("repo", "star", "games/star/game.yml", "format: 1\n").version).toBeUndefined();
    expect(compareVersions("1.10.0", "1.9.3")).toBeGreaterThan(0);
    expect(compareVersions("1.2", "1.2.0")).toBe(0);
    expect(compareVersions(undefined, "0.1")).toBeLessThan(0);
  });

  it("decides between install, update and nothing", () => {
    const [repo] = gamesFromFiles("repo", { "games/star/game.yml": "version: 1.2.0\n" });
    const [older] = gamesFromFiles("card", { "games/star/game.yml": "version: 1.1.0\n" });
    const [same] = gamesFromFiles("card", { "games/star/game.yml": "version: 1.2.0\n" });
    expect(installOf(repo!, undefined)).toBe("install");
    expect(installOf(repo!, older)).toBe("update");
    expect(installOf(repo!, same)).toBe("current");
  });

  it("of the machine's games comes over the card service", async () => {
    const program = new FakeProgram();
    program.files.set("/games/star/game.yml", bytes("name: Star Hunt\nversion: 1.1.0\n"));
    program.files.set("/games/star/modes/base.yml", bytes("priority: 0\n"));
    program.files.set("/games/star/thumbnail.png", bytes("png"));
    const games = await readMachineGames(new CardLink(program));
    expect(games.map((g) => [g.key, g.title, g.version])).toEqual([["card:star", "Star Hunt", "1.1.0"]]);
    expect(Object.keys(games[0]!.files!).sort()).toEqual(["game.yml", "modes/base.yml"]);
    expect(await readMachineGames(new CardLink(new FakeProgram()))).toEqual([]);
  });
});

describe("the install on the machine", () => {
  const model = loadModel(sources);
  let root: HTMLElement;
  let state: State;
  const files: Record<string, string> = {
    "../../../games/star/game.yml": "/star/game.yml",
    "../../../games/star/modes/base.yml": "/star/modes/base.yml",
  };
  const bodies: Record<string, string> = {
    "/star/game.yml": "name: Star Hunt\nversion: 1.2.0\n",
    "/star/modes/base.yml": "priority: 0\n",
  };

  beforeEach(() => {
    root = document.createElement("div");
    document.body.appendChild(root);
    Object.assign(sources.repoGameFiles, files);
    vi.stubGlobal("fetch", async (url: string) => new Response(bodies[url]));
    state = createState({ ...model, repoGames: gamesFromFiles("repo", { "games/star/game.yml": bodies["/star/game.yml"]! }) });
  });

  afterEach(() => {
    render(null, root);
    root.remove();
    vi.unstubAllGlobals();
    for (const k of Object.keys(files)) delete sources.repoGameFiles[k];
    connection.value = null;
  });

  async function until(ready: () => boolean) {
    for (let i = 0; i < 100 && !ready(); i++) await act(() => new Promise((r) => setTimeout(r, 20)));
  }

  it("updates an older game, then shows it as current", async () => {
    const program = new FakeProgram();
    program.files.set("/games/star/game.yml", bytes("name: Star Hunt\nversion: 1.1.0\n"));
    await act(() => {
      connection.value = { link: new CardLink(program), close: async () => {} };
      state.selectedGame.value = "repo:star";
    });
    await act(() => render(<GamesView model={model} state={state} />, root));
    await until(() => root.querySelector("[data-install=update]") !== null);
    expect(root.querySelector("[data-action=install]")!.textContent).toBe("Update on the machine to 1.2.0");
    await act(() => {
      root.querySelector("[data-action=install]")!.dispatchEvent(new MouseEvent("click", { bubbles: true }));
    });
    await until(() => root.querySelector("[data-install=current]") !== null);
    expect(text(program.files.get("/games/star/modes/base.yml")!)).toBe("priority: 0\n");
    expect(root.querySelector(".machine-install")!.textContent).toContain("version 1.2.0");
  });

  it("offers the install without a connection only as a button that waits for one", async () => {
    await act(() => {
      state.selectedGame.value = "repo:star";
    });
    await act(() => render(<GamesView model={model} state={state} />, root));
    const button = root.querySelector("[data-action=install]") as HTMLButtonElement;
    expect(button.textContent).toBe("Install on the machine");
    expect(button.disabled).toBe(true);
  });
});

describe("the Play of the Games view", () => {
  const model = loadModel(sources);
  const firmware = FIRMWARE_GAMES[0];
  let root: HTMLElement;

  beforeEach(() => {
    root = document.createElement("div");
    document.body.appendChild(root);
  });

  afterEach(() => {
    render(null, root);
    root.remove();
  });

  // The firmware lists its games only once "npm run wasm" has built its module.
  it.skipIf(!firmware)("opens a game the firmware carries or the repository holds in the play view, and no game of the card alone", () => {
    if (!firmware) return;
    const state = createState({ ...model, repoGames: gamesFromFiles("repo", { "games/star/game.yml": "name: Star Hunt\n" }) });
    state.cardGames.value = gamesFromFiles("card", { "games/moon/game.yml": "name: Moon\n" });
    state.view.value = "games";
    act(() => {
      state.selectedGame.value = "card:moon";
      render(<GamesView model={model} state={state} />, root);
    });
    const play = () => root.querySelector("[data-action=play]") as HTMLButtonElement;
    expect(play().disabled).toBe(true);
    expect(play().title).toBe("Not in the repository");
    act(() => void (state.selectedGame.value = "repo:star"));
    expect(play().disabled).toBe(false);
    act(() => void (state.selectedGame.value = firmware.key));
    expect(play().disabled).toBe(false);
    act(() => play().click());
    expect(state.view.value).toBe("play");
    expect(state.game.value?.key).toBe(firmware.key);
  });
});

describe.skipIf(!existsSync(wasm))("the check of the Games view", () => {
  const model = loadModel(sources);
  let root: HTMLElement;

  beforeEach(() => {
    root = document.createElement("div");
    document.body.appendChild(root);
  });

  afterEach(() => {
    render(null, root);
    root.remove();
  });

  async function until(ready: () => boolean) {
    for (let i = 0; i < 100 && !ready(); i++) await act(() => new Promise((r) => setTimeout(r, 20)));
  }

  it("lists the mistakes the firmware finds, counts them on the cover and opens a sound game's rule card", async () => {
    const state = createState({
      ...model,
      repoGames: gamesFromFiles("repo", {
        "games/broken/game.yml": "format: 1\ntitle: Broken\nplayers: 9\n",
        "games/sound/game.yml": "format: 1\ntitle: Sound\nvariables: {score: 0}\n",
        "games/sound/modes/base.yml": "priority: 0\non:\n  screen_tapped: score += 10\n",
      }),
    });
    await act(() => {
      state.selectedGame.value = "repo:broken";
    });
    await act(() => render(<GamesView model={model} state={state} />, root));
    await until(() => root.querySelector(".game-problems") !== null);
    expect(root.querySelector(".game-problems")!.textContent).toBe('game.yml:3:1: "9": a whole number from 1 to 4 expected');
    expect((root.querySelector("[data-action=rules]") as HTMLButtonElement).disabled).toBe(true);
    await act(() => void (state.selectedGame.value = "repo:sound"));
    expect(root.querySelector('[data-game="repo:broken"] .game-error')!.textContent).toBe("1 mistakes");
    const rules = root.querySelector("[data-action=rules]") as HTMLButtonElement;
    expect(rules.disabled).toBe(false);
    await act(() => rules.click());
    // a game without a card lists its modes by name
    expect(root.querySelector('[data-explorer="repo:sound"] [data-line="1"] h3')!.textContent).toBe("BASE");
    await act(() => (root.querySelector("[data-action=close-rules]") as HTMLButtonElement).click());
    expect(root.querySelector("[data-explorer]")).toBeNull();
    expect(root.querySelector('[data-hero="repo:sound"]')).not.toBeNull();
  });

  it("shows the options of a game with the choice that stands first, and the lists of high scores of a game of the card", async () => {
    const state = createState(model);
    state.cardGames.value = gamesFromFiles("card", {
      "games/race/game.yml":
        "format: 1\ntitle: Race\nvariables: {score: 0}\ngoal:\n  reach: score >= 50\noptions:\n  play:\n    label: GAME\n    default: race\n    choices:\n" +
        '      standard: {label: STANDARD}\n      race: {label: RACE, about: "Reach 50 points.", high_scores: time}\n',
      "games/race/modes/base.yml": "priority: 0\non:\n  bumper_hit: score += 10\n",
      "games/race/highscores.yml": "lists:\n  play.race:\n    order: time\n    entries:\n      - {name: MAXI, time: 48200}\n      - {name: LEA, time: 65300}\n",
    });
    await act(() => {
      state.selectedGame.value = "card:race";
    });
    await act(() => render(<GamesView model={model} state={state} />, root));
    await until(() => root.querySelector('[data-option="play"]') !== null);
    const choices = [...root.querySelectorAll('[data-option="play"] .chip')];
    expect(choices.map((c) => c.textContent)).toEqual(["STANDARD", "RACE"]);
    expect(choices.map((c) => c.classList.contains("on"))).toEqual([false, true]);
    expect(choices[1]!.getAttribute("title")).toBe("Reach 50 points.");
    const list = root.querySelector('[data-setup="play.race"]')!;
    expect([...list.querySelectorAll("li")].map((li) => li.textContent)).toEqual(["MAXI0:48.2", "LEA1:05.3"]);
  });
});
