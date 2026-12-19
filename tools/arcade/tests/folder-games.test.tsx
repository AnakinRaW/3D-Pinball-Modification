// @vitest-environment jsdom
// The games in folders of the computer outside the repository: a folder read as one game or as a
// folder of games, a new game made in a folder the dialog picks, its working copy and its pictures and
// sounds written into the folder, the list's Open…, the access the browser asks for again after a
// reload, and the install of such a game on the machine over the fake card service.
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { CardLink } from "../src/link/card-link";
import { addFolderGames, folderGames, forgetFolderGame, gamesInFolder, readFolderFile, removeFolderFile, writeFolderFile } from "../src/model/folder-games";
import { cardFolders } from "../src/ui/studio/tabs/simulate/simulate-state";
import { readGame } from "../src/model/games";
import { sources } from "../src/sources";
import { createState, loadModel, type State } from "../src/state";
import { GamesView } from "../src/ui/Games";
import { connection } from "../src/ui/machine/connection";
import { assetBytes, putAsset, removeAsset } from "../src/ui/studio/files/game-assets";
import { tab } from "../src/ui/studio/state";
import { StudioView } from "../src/ui/studio/StudioView";
import { setFile, saveWorkspace, workspace } from "../src/ui/studio/tabs/rules/workspace";
import { localDir, type Tree } from "./fake-folder";
import { bytes, FakeProgram, text } from "./fake-program";

const model = loadModel(sources);
const ym = (s: string) => bytes(s);
const textOf = (tree: Tree, ...path: string[]) => {
  let at: Tree | Uint8Array = tree;
  for (const p of path) at = (at as Tree)[p]!;
  return text(at as Uint8Array);
};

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

let root: HTMLElement;
let state: State;

beforeEach(() => {
  vi.stubGlobal("localStorage", memory());
  root = document.createElement("div");
  document.body.appendChild(root);
  state = createState(model);
});

afterEach(() => {
  act(() => render(null, root));
  root.remove();
  folderGames.value = [];
  workspace.value = null;
  connection.value = null;
  vi.unstubAllGlobals();
});

const $ = (sel: string) => root.querySelector(sel);
const click = (el: Element | null) =>
  act(() => {
    el!.dispatchEvent(new MouseEvent("click", { bubbles: true }));
  });
async function until(ready: () => boolean) {
  for (let i = 0; i < 100 && !ready(); i++) await act(() => new Promise((r) => setTimeout(r, 10)));
}

describe("folders of the same name", () => {
  const comet = () => ({ "game.yml": ym("name: Comet\n") });

  it("stand in the list as two games, and a folder opened again keeps its place", async () => {
    const home = comet();
    const usb = comet();
    await addFolderGames(await gamesInFolder(localDir("comet", home)));
    await addFolderGames(await gamesInFolder(localDir("comet", usb)));
    expect(folderGames.value.map((g) => g.key)).toEqual(["folder:comet", "folder:comet#2"]);
    home["game.yml"] = ym("name: Comet at home\n");
    const [again] = await addFolderGames(await gamesInFolder(localDir("comet", home)));
    expect([again!.key, folderGames.value.length, folderGames.value[0]!.title]).toEqual(["folder:comet", 2, "Comet at home"]);
    forgetFolderGame("folder:comet#2");
    expect(folderGames.value.map((g) => g.key)).toEqual(["folder:comet"]);
  });

  it("lie on the simulated card in folders of their own, beside a game of the repository of the same id", () => {
    const game = (key: string, id: string) => ({ ...readGame("folder", id, `${id}/game.yml`, ""), key });
    const ids = cardFolders(["comet", "classic"], [game("folder:comet", "comet"), game("folder:comet#2", "comet"), game("folder:moon", "moon")]);
    expect([...ids]).toEqual([
      ["folder:comet", "comet-2"],
      ["folder:comet#2", "comet-3"],
      ["folder:moon", "moon"],
    ]);
    const long = "x".repeat(31);
    expect(cardFolders([long], [game("folder:long", long)]).get("folder:long")).toBe(`${"x".repeat(29)}-2`);
  });
});

describe("a game's folder", () => {
  it("is one game where it holds a game.yml, with its texts, its other files and its thumbnail", async () => {
    const tree: Tree = {
      "game.yml": ym("name: Comet\nversion: 1.0.0\n"),
      modes: { "base.yml": ym("priority: 0\n") },
      audio: { "hit.wav": ym("RIFF") },
      "thumbnail.png": ym("png"),
      ".git": { HEAD: ym("ref") },
    };
    const [game] = await gamesInFolder(localDir("comet", tree));
    expect(game!.key).toBe("folder:comet");
    expect(game!.title).toBe("Comet");
    expect(Object.keys(game!.files!).sort()).toEqual(["game.yml", "modes/base.yml"]);
    expect(game!.assets).toEqual(["audio/hit.wav", "thumbnail.png"]);
    expect(game!.thumbnail).toMatch(/^blob:/);
  });

  it("holds a game in each folder below it that has a game.yml", async () => {
    const tree: Tree = {
      comet: { "game.yml": ym("name: Comet\n") },
      moon: { "game.yml": ym("name: Moon\n") },
      notes: { "todo.txt": ym("x") },
    };
    expect((await gamesInFolder(localDir("library", tree))).map((g) => g.key)).toEqual(["folder:comet", "folder:moon"]);
    expect(await gamesInFolder(localDir("notes", { "todo.txt": ym("x") }))).toEqual([]);
  });

  it("takes a file with the folders it needs, gives it back and removes it", async () => {
    const tree: Tree = {};
    const folder = localDir("comet", tree);
    await writeFolderFile(folder, "audio/hit.wav", ym("RIFF"));
    expect(textOf(tree, "audio", "hit.wav")).toBe("RIFF");
    expect(text((await readFolderFile(folder, "audio/hit.wav"))!)).toBe("RIFF");
    await removeFolderFile(folder, "audio/hit.wav");
    await removeFolderFile(folder, "audio/gone.wav");
    expect(await readFolderFile(folder, "audio/hit.wav")).toBeNull();
  });
});

describe("a game of a folder in the studio", () => {
  const studio = () => {
    state.view.value = "studio";
    tab.value = "rules";
    act(() => render(<StudioView model={model} state={state} />, root));
  };
  const newGameIn = async (parent: Tree, title: string) => {
    vi.stubGlobal("showDirectoryPicker", async () => localDir("library", parent));
    studio();
    click($('[data-action="pick-game"]'));
    click($('[data-action="new-game"]'));
    act(() => {
      const input = $('[data-dialog="new-game"] input') as HTMLInputElement;
      input.value = title;
      input.dispatchEvent(new Event("input", { bubbles: true }));
    });
    click($('[data-place="folder"]'));
    await until(() => $("[data-folder-shown]")?.textContent?.startsWith("library/") ?? false);
  };

  it("is made in the folder the dialog picks, and its copy and its files are written there", async () => {
    const parent: Tree = {};
    await newGameIn(parent, "Comet Run");
    expect($("[data-folder-shown]")!.textContent).toBe("library/comet-run");
    click($('[data-action="create-game"]'));
    await until(() => !!(parent["comet-run"] as Tree | undefined)?.["game.yml"]);
    expect(Object.keys((parent["comet-run"] as Tree).modes as Tree).sort()).toEqual(["ball_save.yml", "base.yml", "bonus.yml"]);
    expect(workspace.value!.key).toBe("folder:comet-run");
    expect(state.game.value!.source).toBe("folder");

    act(() => setFile("game.yml", "name: Comet Run\nversion: 1.1.0\n"));
    expect(await saveWorkspace()).toBe("1 file written");
    expect(textOf(parent, "comet-run", "game.yml")).toBe("name: Comet Run\nversion: 1.1.0\n");

    await act(async () => void (await putAsset("audio/hit.wav", ym("RIFF"))));
    expect(textOf(parent, "comet-run", "audio", "hit.wav")).toBe("RIFF");
    expect(workspace.value!.assets).toEqual(["audio/hit.wav"]);
    await act(async () => void (await removeAsset("audio/hit.wav")));
    expect(((parent["comet-run"] as Tree).audio as Tree)["hit.wav"]).toBeUndefined();
    expect(workspace.value!.assets).toEqual([]);
  });

  it("refuses a name the picked folder holds already", async () => {
    await newGameIn({ "comet-run": {} }, "Comet Run");
    await until(() => $("[data-folder-shown]")!.classList.contains("taken"));
    expect(($('[data-action="create-game"]') as HTMLButtonElement).disabled).toBe(true);
  });

  it("reads a file the folder holds from the folder", async () => {
    const tree: Tree = { "game.yml": ym("name: Moon\n"), audio: { "hit.wav": ym("RIFF") } };
    const [game] = await gamesInFolder(localDir("moon", tree));
    await addFolderGames([game!]);
    state.selectedGame.value = game!.key;
    studio();
    await until(() => workspace.value?.key === "folder:moon");
    expect(text((await assetBytes(workspace.value!, "audio/hit.wav"))!)).toBe("RIFF");
  });
});

describe("the games of folders in the list", () => {
  const games = () => act(() => render(<GamesView model={model} state={state} />, root));

  it("opens a folder of games with Open… and names a folder without one", async () => {
    let picked: Tree = { comet: { "game.yml": ym("name: Comet\n") }, moon: { "game.yml": ym("name: Moon\n") } };
    vi.stubGlobal("showDirectoryPicker", async () => localDir("library", picked));
    games();
    click($('[data-action="open-folder"]'));
    await until(() => state.games.value.some((g) => g.key === "folder:moon"));
    expect(state.selectedGame.value).toBe("folder:comet");
    expect($('[data-hero="folder:comet"] .badge')!.textContent).toBe("Folder");
    picked = { "todo.txt": ym("x") };
    click($('[data-action="open-folder"]'));
    await until(() => $("[data-empty-folder]") !== null);
    expect($("[data-empty-folder]")!.textContent).toBe("no game.yml in library");
    click($('[data-action="forget-folder"]'));
    expect(state.games.value.some((g) => g.key === "folder:comet")).toBe(false);
  });

  it("asks for access to a folder again before it reads the game", async () => {
    const access = { state: "prompt" as PermissionState };
    const folder = localDir("comet", { "game.yml": ym("name: Comet\n") }, access);
    await addFolderGames([{ ...readGame("folder", "comet", "comet/game.yml", ""), handle: folder, locked: true }]);
    state.selectedGame.value = "folder:comet";
    games();
    expect(($('[data-action="play"]') as HTMLButtonElement).title).toBe("No access to the folder");
    click($('[data-action="unlock-folder"]'));
    await act(() => new Promise((r) => setTimeout(r, 20)));
    expect(state.game.value!.locked).toBe(true);
    access.state = "granted";
    click($('[data-action="unlock-folder"]'));
    await until(() => state.game.value?.locked !== true);
    expect(state.game.value!.title).toBe("Comet");
  });

  it("installs a game of a folder on the machine with every file of its folder", async () => {
    const tree: Tree = { "game.yml": ym("name: Comet\nversion: 1.0.0\n"), audio: { "hit.wav": ym("RIFF") } };
    await addFolderGames(await gamesInFolder(localDir("comet", tree)));
    const program = new FakeProgram();
    await act(() => {
      connection.value = { link: new CardLink(program), close: async () => {} };
      state.selectedGame.value = "folder:comet";
    });
    games();
    await until(() => $("[data-install=install]") !== null);
    click($("[data-action=install]"));
    await until(() => $("[data-install=current]") !== null);
    expect(text(program.files.get("/games/comet/audio/hit.wav")!)).toBe("RIFF");
    expect(text(program.files.get("/games/comet/game.yml")!)).toContain("version: 1.0.0");
  });
});
