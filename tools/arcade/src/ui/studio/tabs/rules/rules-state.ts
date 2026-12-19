// What the Rules tab shows: the file open on the right with the entry picked in it, the view on the
// stage, the feature of the rule card that narrows the Flow, and whether a click on the drawing makes a
// shot. It also follows the game the bar picks with the working copy and runs the check after every
// change of it.
import { computed, effect, signal } from "@preact/signals";
import type { LocalDir } from "../../../../link/transfer";
import { addFolderGames } from "../../../../model/folder-games";
import { readGame, type GameEntry } from "../../../../model/games";
import { checkGame, loadGameCheck, type GameCheckModule } from "../../../../sim/game-check";
import { sources } from "../../../../sources";
import type { Model, State } from "../../../../state";
import { focus } from "../../state";
import { accepted, checked, loadAccepted, runCheck } from "./check";
import { namesOf, type GameNames } from "./names";
import { createWorkspace, filesIn, openWorkspace, saveWorkspace, workspace } from "./workspace";
import type { EntryPath } from "./yaml-edit";

export type StageView = "flow" | "events" | "playfield" | "card" | "setups";
export type FileView = "form" | "text";

export const openPath = signal("game.yml");
// the entry picked in the open file, such as ["shots", "blue"], which the form shows and the text marks
export const openEntry = signal<EntryPath>([]);
export const stageView = signal<StageView>("card");
// the dialog of a new game is open
export const makingGame = signal(false);
// the modes whose part of the Flow is open, the last one shown, empty for the whole Flow
export const drill = signal<string[]>([]);
export const fileView = signal<FileView>("text");
// the line of the rule card that narrows the Flow, by its place, null for the whole game
export const feature = signal<number | null>(null);
export const addingShot = signal(false);
// a line of the open file the text moves its cursor to, a new object each time
export const jump = signal<{ path: string; line: number; column: number } | null>(null);

// Opens a file of the game on the right, at an entry of it.
export function openFile(path: string, entry: EntryPath = []): void {
  openPath.value = path;
  openEntry.value = entry;
}

// Opens a file at a line, as a problem or a step of the trace names it, in the text.
export function openAt(path: string, line: number, column = 1): void {
  openFile(path);
  fileView.value = "text";
  jump.value = { path, line, column };
}

// The paths of a game's files that are no text, such as its sounds, as the repository or the game's
// folder holds them.
export function assetsOf(game: GameEntry): string[] {
  if (game.assets) return game.assets;
  const all = game.source === "repo" ? sources.repoGameFiles : game.source === "test" ? sources.testGameFiles : {};
  const folder = game.source === "test" ? `test_game-loader/${game.id}/` : `games/${game.id}/`;
  const out: string[] = [];
  for (const p of Object.keys(all)) {
    const path = p.split("\\").join("/");
    const at = path.indexOf(folder);
    if (at < 0) continue;
    const inside = path.slice(at + folder.length);
    if (!/\.(?:yml|lights)$/.test(inside)) out.push(inside);
  }
  return out.sort();
}

// the module of the firmware's loader, null until it loaded or where "npm run wasm" did not build it
export const checker = signal<GameCheckModule | null>(null);
let loading: Promise<void> | null = null;

// the names of the open game, which the text completes and the form lists
export const names = computed<GameNames>(() => {
  const w = workspace.value;
  return namesOf(
    checked.value?.rules ?? null,
    {
      slides: w ? filesIn(w, "slides") : [],
      audio: w ? filesIn(w, "audio") : [],
      lights: w ? filesIn(w, "lights") : [],
    },
    machineLamps.value,
  );
});
// the machine config's lamps and groups, by their names
export const machineLamps = signal<string[]>([]);

// Follows the game the bar picks with its working copy, and checks the copy after each change, a
// moment after the last keystroke. Returns a function that stops both.
export function followGame(model: Model, state: State, delayMs = 150): () => void {
  machineLamps.value = [...model.hw.lamps.map((l) => l.name), ...model.hw.groups.keys()];
  loading ??= loadGameCheck(sources.configYml).then((m) => {
    checker.value = m;
  });
  const stopOpen = effect(() => {
    const game = state.game.value;
    // the effect follows the game alone, so a working copy made in place of the picked game stays
    // A game of the firmware has no files, and Rules shows the rules it carries.
    if (!game || game.source === "firmware" || game.locked) {
      if (workspace.peek()) workspace.value = null;
      const m = checker.value;
      checked.value = game?.source === "firmware" && m ? checkGame(m, game) : null;
      return;
    }
    if (workspace.peek()?.key === game.key) return;
    openWorkspace(game, assetsOf(game));
    accepted.value = loadAccepted(game.id);
    drill.value = [];
    focus.value = null;
    openFile("game.yml");
    feature.value = null;
  });
  let timer: ReturnType<typeof setTimeout> | null = null;
  const stopCheck = effect(() => {
    const w = workspace.value;
    const m = checker.value;
    if (!w || !m) return;
    if (timer) clearTimeout(timer);
    timer = setTimeout(() => {
      timer = null;
      if (workspace.value === w) checked.value = runCheck(m, w);
    }, delayMs);
  });
  return () => {
    stopOpen();
    stopCheck();
    if (timer) clearTimeout(timer);
  };
}

// Makes a new game of the repository, or in the folder given: its files go into games/<id>/ or the
// folder at once, and the bar picks it.
export async function makeGame(state: State, id: string, files: Record<string, string>, fetcher: typeof fetch = fetch, folder?: LocalDir): Promise<string> {
  if (folder) {
    const [entry] = await addFolderGames([{ ...readGame("folder", id, `${folder.name}/game.yml`, files["game.yml"] ?? "", files), handle: folder, assets: [] }]);
    state.selectedGame.value = entry!.key;
    createWorkspace(id, files, folder, entry!.key);
  } else {
    const entry = readGame("repo", id, `games/${id}/game.yml`, files["game.yml"] ?? "", files);
    state.madeGames.value = [...state.madeGames.value.filter((g) => g.key !== entry.key), entry];
    state.selectedGame.value = entry.key;
    createWorkspace(id, files);
  }
  accepted.value = loadAccepted(id);
  openFile("game.yml");
  stageView.value = "card";
  return saveWorkspace(fetcher);
}
