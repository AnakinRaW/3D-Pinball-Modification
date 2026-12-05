// The games the Arcade lists: each is a folder with a game.yml, on the memory card as /games/<id>/,
// in the repository as games/<id>/, or built into the firmware. This file reads the folders' game.yml
// files far enough to name each game, its version and its top-level sections; the rules themselves
// come later. A picture named thumbnail.png, .jpg or .webp beside the game.yml is the game's thumbnail.
import { parse } from "yaml";
import { joinPath, type CardLink } from "../link/card-link";

export type GameSource = "card" | "repo" | "firmware";

export interface GameEntry {
  key: string; // source and id, unique across the sources
  id: string; // the folder's name
  source: GameSource;
  path: string; // where the game.yml lies, for the card from its root
  title: string; // the game's name, or its id where the file names none
  version?: string; // the game's version, such as "1.2.0", which rises with every change to it
  sections: string[]; // the file's top-level keys
  text: string;
  thumbnail?: string; // the URL of the game's thumbnail
  error?: string; // why the file could not be read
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
}));

// a game file's path and a thumbnail's, each with the game's id as the first group
const GAME_FILE = /(?:^|\/)games\/([^/]+)\/game\.yml$/;
const THUMBNAIL = /(?:^|\/)games\/([^/]+)\/thumbnail\.(?:png|jpe?g|webp)$/i;
const slashes = (path: string) => path.split("\\").join("/");

// Reads one game.yml.
export function readGame(source: GameSource, id: string, path: string, text: string): GameEntry {
  const entry: GameEntry = { key: `${source}:${id}`, id, source, path, title: id, sections: [], text };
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

// The games of a set of files, by their paths such as "games/demo/game.yml": every file at
// games/<id>/game.yml is a game, sorted by id. thumbnails holds the URLs of the thumbnails by their
// paths, such as "games/demo/thumbnail.png".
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
  const out: GameEntry[] = [];
  for (const [path, text] of Object.entries(files)) {
    const m = GAME_FILE.exec(slashes(path));
    if (!m) continue;
    const game = readGame(source, m[1], `games/${m[1]}/game.yml`, text);
    out.push(pictures.has(m[1]) ? { ...game, thumbnail: pictures.get(m[1]) } : game);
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
    const bytes = await link.get(joinPath(joinPath("/games", f.name), "game.yml"));
    if (bytes.length > 0) files[`games/${f.name}/game.yml`] = new TextDecoder().decode(bytes);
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
  for await (const folder of games.values()) {
    if (folder.kind !== "directory") continue;
    for await (const file of folder.values()) {
      if (file.kind !== "file") continue;
      const path = `games/${folder.name}/${file.name}`;
      if (file.name === "game.yml") files[path] = await (await file.getFile()).text();
      else if (THUMBNAIL.test(path)) thumbnails[path] = URL.createObjectURL(await file.getFile());
    }
  }
  return gamesFromFiles("card", files, thumbnails);
}
