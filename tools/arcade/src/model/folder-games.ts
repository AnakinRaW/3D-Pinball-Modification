// The games that lie in a folder of the computer, outside the repository, which the browser opened
// through Chrome's and Edge's file system handles. A folder with a game.yml is one game, and a folder
// without one holds a game in each folder below it that has one. The page reads and writes the
// game's files through the handle, and the browser's IndexedDB keeps the handles, so the games stand
// in the list again after a reload and ask for access again where the browser forgot it.
import { signal } from "@preact/signals";
import { localEntries, type LocalDir } from "../link/transfer";
import { readGame, type GameEntry } from "./games";

// the games of the opened folders, by their keys "folder:<folder name>"
export const folderGames = signal<GameEntry[]>([]);

const TEXT_FILE = /\.(?:yml|lights)$/;
const THUMBNAIL = /^thumbnail\.(?:png|jpe?g|webp)$/i;
// files and folders the system or a tool keeps beside a game, such as .git or desktop.ini
const hidden = (name: string) => name.startsWith(".") || name === "desktop.ini";

// Gets the folder below a game's folder that a path inside it names, made where `create` says so.
async function folderOf(game: LocalDir, path: string, create: boolean): Promise<{ dir: LocalDir; name: string }> {
  const parts = path.split("/");
  let dir = game;
  for (const name of parts.slice(0, -1)) dir = await dir.getDirectoryHandle(name, { create });
  return { dir, name: parts[parts.length - 1]! };
}

// Reads a game's folder: its text files by their paths inside it, the paths of every other file,
// and the thumbnail's URL.
async function readTree(game: LocalDir): Promise<{ texts: Record<string, string>; assets: string[]; thumbnail?: string }> {
  const texts: Record<string, string> = {};
  const assets: string[] = [];
  let thumbnail: string | undefined;
  const read = async (dir: LocalDir, below: string): Promise<void> => {
    for (const h of await localEntries(dir)) {
      if (hidden(h.name)) continue;
      const path = below ? `${below}/${h.name}` : h.name;
      if (h.kind === "directory") await read(h, path);
      else if (TEXT_FILE.test(h.name)) texts[path] = await (await h.getFile()).text();
      else {
        assets.push(path);
        if (!below && THUMBNAIL.test(h.name)) thumbnail = URL.createObjectURL(await h.getFile());
      }
    }
  };
  await read(game, "");
  return { texts, assets: assets.sort(), ...(thumbnail ? { thumbnail } : {}) };
}

// Reads the game a folder holds, or null where it holds no game.yml.
export async function readFolderGame(folder: LocalDir): Promise<GameEntry | null> {
  const { texts, assets, thumbnail } = await readTree(folder);
  const text = texts["game.yml"];
  if (text === undefined) return null;
  const game = readGame("folder", folder.name, `${folder.name}/game.yml`, text, texts);
  return { ...game, handle: folder, assets, ...(thumbnail ? { thumbnail } : {}) };
}

// Reads the games of a folder the browser picked: the folder itself where it holds a game.yml, or
// every folder below it that holds one.
export async function gamesInFolder(folder: LocalDir): Promise<GameEntry[]> {
  const game = await readFolderGame(folder);
  if (game) return [game];
  const out: GameEntry[] = [];
  for (const h of await localEntries(folder)) {
    if (h.kind !== "directory" || hidden(h.name)) continue;
    const below = await readFolderGame(h);
    if (below) out.push(below);
  }
  return out;
}

// Gets whether a folder holds an entry of the name.
export async function holds(folder: LocalDir, name: string): Promise<boolean> {
  for await (const h of folder.values()) if (h.name === name) return true;
  return false;
}

// Writes a file into a game's folder, with the folders it needs.
export async function writeFolderFile(game: LocalDir, path: string, body: string | Uint8Array): Promise<void> {
  const { dir, name } = await folderOf(game, path, true);
  const out = await (await dir.getFileHandle(name, { create: true })).createWritable();
  await out.write(typeof body === "string" ? new TextEncoder().encode(body) : body);
  await out.close();
}

// Removes a file from a game's folder. A file the folder does not hold is removed already.
export async function removeFolderFile(game: LocalDir, path: string): Promise<void> {
  try {
    const { dir, name } = await folderOf(game, path, false);
    if (await holds(dir, name)) await dir.removeEntry?.(name);
  } catch (error) {
    if ((error as Error).name !== "NotFoundError") throw error;
  }
}

// Gets the bytes of a file of a game's folder, or null where it holds none.
export async function readFolderFile(game: LocalDir, path: string): Promise<Uint8Array | null> {
  try {
    const { dir, name } = await folderOf(game, path, false);
    return new Uint8Array(await (await (await dir.getFileHandle(name)).getFile()).arrayBuffer());
  } catch {
    return null;
  }
}

// Gets every file of a game's folder by its path inside it.
export async function folderFiles(game: LocalDir): Promise<{ path: string; bytes: Uint8Array }[]> {
  const out: { path: string; bytes: Uint8Array }[] = [];
  const read = async (dir: LocalDir, below: string): Promise<void> => {
    for (const h of await localEntries(dir)) {
      if (hidden(h.name)) continue;
      const path = below ? `${below}/${h.name}` : h.name;
      if (h.kind === "directory") await read(h, path);
      else out.push({ path, bytes: new Uint8Array(await (await h.getFile()).arrayBuffer()) });
    }
  };
  await read(game, "");
  return out;
}

// Puts games into the list, each in place of the one of its key, and keeps their folders.
export function addFolderGames(games: GameEntry[]): void {
  const keys = new Set(games.map((g) => g.key));
  folderGames.value = [...folderGames.value.filter((g) => !keys.has(g.key)), ...games].sort((a, b) => a.id.localeCompare(b.id));
  for (const g of games) if (g.handle) void remember(g.handle);
}

// Takes a game out of the list, and its folder out of the browser's keeping. Its files stay.
export function forgetFolderGame(key: string): void {
  const game = folderGames.value.find((g) => g.key === key);
  folderGames.value = folderGames.value.filter((g) => g.key !== key);
  if (game) void forget(game.id);
}

// Reads a game whose folder the browser asks access for again, once access is given. The call has
// to follow a click, since the browser asks only then. Gets the game, or null.
export async function unlockFolderGame(game: GameEntry): Promise<GameEntry | null> {
  const folder = game.handle;
  if (!folder) return null;
  const allowed = folder.requestPermission ? await folder.requestPermission({ mode: "readwrite" }) : "granted";
  if (allowed !== "granted") return null;
  const read = await readFolderGame(folder);
  if (read) addFolderGames([read]);
  return read;
}

// Lists the games of the folders the browser kept: read where access stands, and locked otherwise.
export async function loadFolderGames(): Promise<void> {
  const games: GameEntry[] = [];
  for (const folder of await remembered()) {
    const state = folder.queryPermission ? await folder.queryPermission({ mode: "readwrite" }) : "granted";
    const read = state === "granted" ? await readFolderGame(folder).catch(() => null) : null;
    games.push(read ?? { ...readGame("folder", folder.name, `${folder.name}/game.yml`, ""), title: folder.name, sections: [], handle: folder, locked: true });
  }
  if (games.length) addFolderGames(games);
}

// The browser's keeping of the folders' handles, in IndexedDB, which a page without it goes without.
const DB = "pinball-arcade";
const STORE = "game-folders";

function open(): Promise<IDBDatabase> | null {
  if (typeof indexedDB === "undefined") return null;
  return new Promise((resolve, reject) => {
    const request = indexedDB.open(DB, 1);
    request.onupgradeneeded = () => request.result.createObjectStore(STORE);
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
  });
}

async function run<T>(mode: IDBTransactionMode, act: (store: IDBObjectStore) => IDBRequest<T>): Promise<T | null> {
  const db = await open()?.catch(() => null);
  if (!db) return null;
  return new Promise((resolve) => {
    const request = act(db.transaction(STORE, mode).objectStore(STORE));
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => resolve(null);
  });
}

const remember = (folder: LocalDir) => run("readwrite", (s) => s.put(folder, folder.name));
const forget = (name: string) => run("readwrite", (s) => s.delete(name));
const remembered = async () => (await run("readonly", (s) => s.getAll() as IDBRequest<LocalDir[]>)) ?? [];
