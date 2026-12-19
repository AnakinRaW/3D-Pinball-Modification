// The game the Rules tab edits: a working copy of its text files, what the repository holds of them,
// and the history of its changes. The copy lives in the browser's storage until Save writes it into
// games/<id>/ through the dev server, or into the folder of a game the browser opened, so a reload
// keeps every change. A game of the loader test, of the card or of the firmware is edited in the
// browser alone, and a copy makes it a game of the repository or of a folder.
import { signal } from "@preact/signals";
import { removeFolderFile, writeFolderFile } from "../../../../model/folder-games";
import type { GameEntry } from "../../../../model/games";
import type { LocalDir } from "../../../../link/transfer";

export interface Workspace {
  key: string; // the game's key in the app's list
  id: string; // its folder's name
  repo: boolean; // whether Save writes it into games/<id>/
  folder?: LocalDir; // the folder Save writes it into, for a game of a folder
  files: Record<string, string>; // the text files by their paths inside the folder
  saved: Record<string, string>; // what the folder holds of them
  assets: string[]; // the paths of its other files, such as audio/comet.wav
}

// a change of one file, which Undo takes back
export interface Change {
  path: string;
  before: string | undefined;
  after: string | undefined;
  at: number; // the time of the change in ms, which joins the keystrokes of a second into one change
  how: "typed" | "edited";
}

export const workspace = signal<Workspace | null>(null);
export const undoStack = signal<Change[]>([]);
export const redoStack = signal<Change[]>([]);
// the answer of the last write into games/<id>/ that failed, or null after one that succeeded
export const writeFailed = signal<string | null>(null);

// typing within this time of the last keystroke in the same file is one change
const TYPING_MS = 1000;
const STORE = "studio-game:";

// The storage the copy lives in: the browser's local storage, or none where the page has none.
const storage = (): Storage | null => {
  try {
    return typeof localStorage?.getItem === "function" ? localStorage : null;
  } catch {
    return null;
  }
};

const same = (a: Record<string, string>, b: Record<string, string>) => {
  const ka = Object.keys(a);
  return ka.length === Object.keys(b).length && ka.every((k) => a[k] === b[k]);
};

// Writes the working copy into the browser's storage, or removes it once it equals the folder.
function keep(w: Workspace): void {
  const s = storage();
  if (!s) return;
  if (same(w.files, w.saved)) s.removeItem(STORE + w.key);
  else s.setItem(STORE + w.key, JSON.stringify(w.files));
}

// Opens a game: its files as the browser's storage kept them, or as its source holds them.
export function openWorkspace(game: GameEntry, assets: string[] = []): Workspace {
  const saved = { ...(game.files ?? { "game.yml": game.text }) };
  let files = saved;
  const kept = storage()?.getItem(STORE + game.key);
  if (kept) {
    try {
      files = JSON.parse(kept) as Record<string, string>;
    } catch {
      files = saved;
    }
  }
  const w: Workspace = { key: game.key, id: game.id, repo: game.source === "repo", files: { ...files }, saved, assets, ...(game.handle ? { folder: game.handle } : {}) };
  workspace.value = w;
  writeFailed.value = null;
  undoStack.value = [];
  redoStack.value = [];
  return w;
}

// Starts a new game of the repository, or of the folder given under the game's key, from its files,
// none of them saved yet.
export function createWorkspace(id: string, files: Record<string, string>, folder?: LocalDir, key = `folder:${id}`): Workspace {
  const w: Workspace = folder
    ? { key, id, repo: false, folder, files: { ...files }, saved: {}, assets: [] }
    : { key: `repo:${id}`, id, repo: true, files: { ...files }, saved: {}, assets: [] };
  workspace.value = w;
  writeFailed.value = null;
  undoStack.value = [];
  redoStack.value = [];
  keep(w);
  return w;
}

function apply(path: string, text: string | undefined): void {
  const w = workspace.value;
  if (!w) return;
  const files = { ...w.files };
  if (text === undefined) delete files[path];
  else files[path] = text;
  const next = { ...w, files };
  workspace.value = next;
  keep(next);
}

// Changes a file, or adds it, or removes it with undefined. Typing joins the keystrokes of a second
// into one change of the history.
export function setFile(path: string, text: string | undefined, how: Change["how"] = "edited", now = Date.now()): void {
  const w = workspace.value;
  if (!w || w.files[path] === text) return;
  const before = w.files[path];
  const last = undoStack.value[undoStack.value.length - 1];
  if (how === "typed" && last && last.how === "typed" && last.path === path && now - last.at < TYPING_MS) {
    undoStack.value = [...undoStack.value.slice(0, -1), { ...last, after: text, at: now }];
  } else {
    undoStack.value = [...undoStack.value, { path, before, after: text, at: now, how }];
  }
  redoStack.value = [];
  apply(path, text);
}

export function undo(): string | null {
  const c = undoStack.value[undoStack.value.length - 1];
  if (!c) return null;
  undoStack.value = undoStack.value.slice(0, -1);
  redoStack.value = [...redoStack.value, c];
  apply(c.path, c.before);
  return c.path;
}

export function redo(): string | null {
  const c = redoStack.value[redoStack.value.length - 1];
  if (!c) return null;
  redoStack.value = redoStack.value.slice(0, -1);
  undoStack.value = [...undoStack.value, c];
  apply(c.path, c.after);
  return c.path;
}

// Gets the paths whose text differs from the folder's, removed files included.
export function changedPaths(w: Workspace): string[] {
  const paths = new Set([...Object.keys(w.files), ...Object.keys(w.saved)]);
  return [...paths].filter((p) => w.files[p] !== w.saved[p]).sort();
}

// the dev server's path of a game's file, as server/game-files.ts takes it
export const GAME_FILES_PATH = "/game-files/";
const urlOf = (id: string, path: string) => `${GAME_FILES_PATH}${id}/${path.split("/").map(encodeURIComponent).join("/")}`;

// Gets where a game's file lies, as the bar names a file that was not written.
const shownPath = (w: Workspace, path: string) => (w.folder ? `${w.folder.name}/${path}` : `games/${w.id}/${path}`);

// Writes a file of the game into its folder, or removes it with undefined. Gets what the server
// said, or throws.
async function write(w: Workspace, path: string, body: string | Uint8Array | undefined, fetcher: typeof fetch): Promise<{ ok: boolean; line: string }> {
  if (w.folder) {
    if (body === undefined) await removeFolderFile(w.folder, path);
    else await writeFolderFile(w.folder, path, body);
    return { ok: true, line: `${shownPath(w, path)} ${body === undefined ? "removed" : "written"}` };
  }
  const answer = await fetcher(urlOf(w.id, path), body === undefined ? { method: "DELETE" } : { method: "POST", body: typeof body === "string" ? body : new Blob([body as BlobPart]) });
  const line = (await answer.text()).trim();
  return { ok: answer.ok, line: answer.ok || line ? line : `${shownPath(w, path)} not written: the server answered ${answer.status}` };
}

// Writes every changed file of the game into games/<id>/, or into its folder, and removes the ones
// it no longer has. Returns what the server said, the last answer first where one failed.
export async function saveWorkspace(fetcher: typeof fetch = fetch): Promise<string> {
  const w = workspace.value;
  if (!w || (!w.repo && !w.folder)) return "not written: only a game of the repository or of a folder saves";
  const said: string[] = [];
  const saved = { ...w.saved };
  const fail = (line: string) => (writeFailed.value = line);
  for (const path of changedPaths(w)) {
    try {
      const text = w.files[path];
      const { ok, line } = await write(w, path, text, fetcher);
      if (!ok) return fail(line);
      said.push(line);
      if (text === undefined) delete saved[path];
      else saved[path] = text;
    } catch (error) {
      return fail(`${shownPath(w, path)} not written: ${error instanceof Error ? error.message : String(error)}`);
    }
  }
  writeFailed.value = null;
  const now = workspace.value;
  if (now && now.key === w.key) {
    const next = { ...now, saved };
    workspace.value = next;
    keep(next);
  }
  return said.length ? `${said.length} ${said.length === 1 ? "file" : "files"} written` : "nothing to write";
}

// Writes a file that is no text, such as a sound, into games/<id>/ or the game's folder at once,
// or removes it with undefined, and lists it.
export async function addAsset(path: string, body: Uint8Array | undefined, fetcher: typeof fetch = fetch): Promise<string> {
  const w = workspace.value;
  if (!w) return "not written: no game is open";
  if (w.repo || w.folder) {
    try {
      const { ok, line } = await write(w, path, body, fetcher);
      if (!ok) return (writeFailed.value = line);
    } catch (error) {
      return (writeFailed.value = `${shownPath(w, path)} not written: ${error instanceof Error ? error.message : String(error)}`);
    }
    writeFailed.value = null;
  }
  if (body === undefined) return `${path} removed`;
  const now = workspace.value;
  if (now && !now.assets.includes(path)) workspace.value = { ...now, assets: [...now.assets, path].sort() };
  return `${path} added`;
}

// Gets the mode files of a game by the modes' names.
export function modePaths(files: Record<string, string>): Map<string, string> {
  const out = new Map<string, string>();
  for (const path of Object.keys(files).sort()) {
    const m = /^modes\/([^/]+)\.yml$/.exec(path);
    if (m) out.set(m[1]!, path);
  }
  return out;
}

// Gets the files a game holds in a folder, such as the sounds of audio/, by their names.
export function filesIn(w: Workspace, folder: string): string[] {
  const prefix = `${folder}/`;
  return [...new Set([...Object.keys(w.files), ...w.assets])]
    .filter((p) => p.startsWith(prefix) && !p.slice(prefix.length).includes("/"))
    .map((p) => p.slice(prefix.length))
    .sort();
}
