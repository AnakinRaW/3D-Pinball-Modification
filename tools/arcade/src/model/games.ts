// The games the Arcade lists: each is a folder with a game.yml, on the memory card as /games/<id>/,
// in the repository as games/<id>/, among the loader test's games as
// firmware/tests/test_game-loader/<id>/, in a folder of the computer the browser opened, or built into
// the firmware. This file reads the folders' text
// files, and each game.yml far enough to name the game, its version and its top-level sections. The
// firmware's loader reads the rules from the text files in game-check.ts. A picture named
// thumbnail.png, .jpg or .webp beside the game.yml is the game's thumbnail.
import { parse } from "yaml";
import { joinPath, listTree, type CardLink } from "../link/card-link";
import type { LocalDir } from "../link/transfer";

export type GameSource = "card" | "repo" | "test" | "folder" | "firmware";

export interface GameEntry {
  key: string; // source and id, unique across the sources
  id: string; // the folder's name
  source: GameSource;
  path: string; // where the game.yml lies, for the card from its root
  title: string; // the game's name, or its id where the file names none
  version?: string; // the game's version, such as "1.2.0", which rises with every change to it
  sections: string[]; // the file's top-level keys
  text: string;
  files?: Record<string, string>; // the game's text files by their paths inside its folder, such as "modes/base.yml"
  thumbnail?: string; // the URL of the game's thumbnail
  error?: string; // why the file could not be read
  handle?: LocalDir; // the folder of a game of a folder, which its files are read from and written into
  assets?: string[]; // the paths of a game of a folder's other files, such as audio/comet.wav
  locked?: boolean; // whether the browser asks for access to the game's folder again before it reads it
}

// the games built into the firmware, as "npm run wasm" lists them from the firmware's module, and
// none before it has run
const firmwareList = Object.values(
  import.meta.glob<{ id: string; title: string }[]>("../wasm/firmware-games.json", { eager: true, import: "default" }),
)[0];
export const FIRMWARE_GAMES: GameEntry[] = (firmwareList ?? []).map(({ id, title }) => ({
  key: `firmware:${id}`,
  id,
  source: "firmware",
  path: "",
  title,
  sections: [],
  text: "",
  files: {},
}));

// a game's text file, with the game's id and the path inside its folder as the groups, below the
// folder of the source's games, and a thumbnail's path, with the game's id as the first group
const GAME_TEXT = /(?:^|\/)games\/([^/]+)\/(.+\.(?:yml|lights))$/;
const TEST_TEXT = /(?:^|\/)test_game-loader\/([^/]+)\/(.+\.(?:yml|lights))$/;
const TEXT_FILE = /\.(?:yml|lights)$/;
const THUMBNAIL = /(?:^|\/)games\/([^/]+)\/thumbnail\.(?:png|jpe?g|webp)$/i;
const slashes = (path: string) => path.split("\\").join("/");

// Reads one game.yml, with the game's other text files by their paths inside its folder.
export function readGame(source: GameSource, id: string, path: string, text: string, others: Record<string, string> = {}): GameEntry {
  const files = { ...others, "game.yml": text };
  const entry: GameEntry = { key: `${source}:${id}`, id, source, path, title: id, sections: [], text, files };
  try {
    const doc = parse(text);
    if (doc === null || typeof doc !== "object" || Array.isArray(doc)) {
      return { ...entry, error: "game.yml holds no mapping" };
    }
    const d = doc as Record<string, unknown>;
    const name = d.name ?? d.title;
    const version = typeof d.version === "string" || typeof d.version === "number" ? String(d.version) : undefined;
    return {
      ...entry,
      title: typeof name === "string" && name ? name : id,
      sections: Object.keys(d),
      ...(version ? { version } : {}),
    };
  } catch (e) {
    return { ...entry, error: (e as Error).message.split("\n")[0] };
  }
}

// The games of a set of files, by their paths such as "games/demo/game.yml": every folder
// games/<id>/ with a game.yml is a game, sorted by id, and takes the folder's .yml and .lights files.
// The loader test's games lie in test_game-loader/<id>/ instead.
// thumbnails holds the URLs of the thumbnails by their paths, such as "games/demo/thumbnail.png".
export function gamesFromFiles(
  source: GameSource,
  files: Record<string, string>,
  thumbnails: Record<string, string> = {},
): GameEntry[] {
  const pictures = new Map<string, string>();
  for (const [path, url] of Object.entries(thumbnails)) {
    const m = THUMBNAIL.exec(slashes(path));
    if (m) pictures.set(m[1], url);
  }
  const folders = new Map<string, Record<string, string>>();
  for (const [path, text] of Object.entries(files)) {
    const m = (source === "test" ? TEST_TEXT : GAME_TEXT).exec(slashes(path));
    if (!m) continue;
    if (!folders.has(m[1])) folders.set(m[1], {});
    folders.get(m[1])![m[2]] = text;
  }
  const out: GameEntry[] = [];
  for (const [id, texts] of folders) {
    if (texts["game.yml"] === undefined) continue;
    const folder = source === "test" ? "firmware/tests/test_game-loader" : "games";
    const game = readGame(source, id, `${folder}/${id}/game.yml`, texts["game.yml"], texts);
    out.push(pictures.has(id) ? { ...game, thumbnail: pictures.get(id) } : game);
  }
  return out.sort((a, b) => a.id.localeCompare(b.id));
}

// Compares two versions part by part as numbers, so 1.10 follows 1.9. Gets a negative number where
// a is older, 0 where both are equal, a positive one where a is newer. A missing version is older
// than any.
export function compareVersions(a: string | undefined, b: string | undefined): number {
  if (a === b) return 0;
  if (a === undefined) return -1;
  if (b === undefined) return 1;
  const pa = a.split(".").map(Number);
  const pb = b.split(".").map(Number);
  for (let i = 0; i < Math.max(pa.length, pb.length); i++) {
    const d = (pa[i] ?? 0) - (pb[i] ?? 0);
    if (d !== 0) return d;
  }
  return 0;
}

// What the machine needs for a game of the repository: the game itself, a newer version, or nothing.
export type Install = "install" | "update" | "current";

export function installOf(repo: GameEntry, machine: GameEntry | undefined): Install {
  if (!machine) return "install";
  return compareVersions(repo.version, machine.version) > 0 ? "update" : "current";
}

// Reads the games on the machine's card through the firmware's card service.
export async function readMachineGames(link: CardLink): Promise<GameEntry[]> {
  let folders;
  try {
    folders = (await link.list("/games")).filter((e) => e.dir);
  } catch {
    return [];
  }
  const files: Record<string, string> = {};
  for (const f of folders) {
    const folder = joinPath("/games", f.name);
    for (const e of await listTree(link, folder)) {
      if (!TEXT_FILE.test(e.path)) continue;
      files[`games/${f.name}/${e.path}`] = new TextDecoder().decode(await link.get(joinPath(folder, e.path)));
    }
  }
  return gamesFromFiles("card", files);
}

// The part of the browser's File System Access API the card reader uses.
export interface DirectoryHandle {
  kind: "directory";
  name: string;
  values(): AsyncIterable<DirectoryHandle | FileHandle>;
  getDirectoryHandle(name: string): Promise<DirectoryHandle>;
}
export interface FileHandle {
  kind: "file";
  name: string;
  getFile(): Promise<Blob>;
}

// Reads the games of a memory card from the folder picked in the browser: the card's root with its
// games folder, or the games folder itself.
export async function readCardGames(picked: DirectoryHandle): Promise<GameEntry[]> {
  let games = picked;
  if (picked.name !== "games") {
    try {
      games = await picked.getDirectoryHandle("games");
    } catch {
      return [];
    }
  }
  const files: Record<string, string> = {};
  const thumbnails: Record<string, string> = {};
  // Reads a folder of a game and the folders below it.
  const read = async (folder: DirectoryHandle, path: string): Promise<void> => {
    for await (const entry of folder.values()) {
      const below = `${path}/${entry.name}`;
      if (entry.kind === "directory") await read(entry, below);
      else if (TEXT_FILE.test(entry.name)) files[below] = await (await entry.getFile()).text();
      else if (THUMBNAIL.test(below)) thumbnails[below] = URL.createObjectURL(await entry.getFile());
    }
  };
  for await (const folder of games.values()) {
    if (folder.kind === "directory") await read(folder, `games/${folder.name}`);
  }
  return gamesFromFiles("card", files, thumbnails);
}
