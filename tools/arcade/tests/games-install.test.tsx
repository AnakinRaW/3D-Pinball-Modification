// @vitest-environment jsdom
// A game's version, and the install of a repository game on the machine over the fake card
// service: a game the machine lacks is installed, an older one is updated, a current one is left. Play
// opens a game the firmware carries in the play view.
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { CardLink } from "../src/link/card-link";
import { FIRMWARE_GAMES, compareVersions, gamesFromFiles, installOf, readGame, readMachineGames } from "../src/model/games";
import { sources } from "../src/sources";
import { createState, loadModel, type State } from "../src/state";
import { GamesView } from "../src/ui/Games";
import { connection } from "../src/ui/machine/connection";
import { bytes, FakeProgram, text } from "./fake-program";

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
    const games = await readMachineGames(new CardLink(program));
    expect(games.map((g) => [g.key, g.title, g.version])).toEqual([["card:star", "Star Hunt", "1.1.0"]]);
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
    await act(() => render(<GamesView state={state} />, root));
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
    await act(() => render(<GamesView state={state} />, root));
    const button = root.querySelector("[data-action=install]") as HTMLButtonElement;
    expect(button.textContent).toBe("Install on the machine");
    expect(button.disabled).toBe(true);
  });
});

describe("the Play of the Games view", () => {
  const model = loadModel(sources);
  let root: HTMLElement;

  afterEach(() => {
    render(null, root);
    root.remove();
  });

  it("opens a game the firmware carries in the play view and leaves the others to the game loader", () => {
    const firmware = FIRMWARE_GAMES[0];
    if (!firmware) return;
    root = document.createElement("div");
    document.body.appendChild(root);
    const state = createState({ ...model, repoGames: gamesFromFiles("repo", { "games/star/game.yml": "name: Star Hunt\n" }) });
    state.view.value = "games";
    act(() => {
      state.selectedGame.value = "repo:star";
      render(<GamesView state={state} />, root);
    });
    const play = () => root.querySelector("[data-action=play]") as HTMLButtonElement;
    expect(play().disabled).toBe(true);
    act(() => void (state.selectedGame.value = firmware.key));
    expect(play().disabled).toBe(false);
    act(() => play().click());
    expect(state.view.value).toBe("play");
    expect(state.game.value?.key).toBe(firmware.key);
  });
});
