// What the game's files show: the file picked, and the files dropped that are still being turned into
// the game's files or that could not be.
import { signal } from "@preact/signals";
import { convertMedia, kindOf, type MediaFile } from "../../../media/media";
import { putAsset } from "./game-assets";

export interface Dropped {
  id: number;
  name: string;
  done: number; // between 0 and 1
  error: string | null;
}

export const pickedFile = signal<string | null>(null);
export const dropped = signal<Dropped[]>([]);

const OPEN_KEY = "pinball-arcade-studio-files";

function storedOpen(): boolean {
  try {
    return localStorage.getItem(OPEN_KEY) === "open";
  } catch {
    return false;
  }
}

// whether the files below the left panel are unfolded, which this browser remembers
export const filesOpen = signal(storedOpen());

export function showFiles(open: boolean): void {
  filesOpen.value = open;
  try {
    localStorage.setItem(OPEN_KEY, open ? "open" : "closed");
  } catch {
    // a browser without storage keeps the choice until the page reloads
  }
}

const FOLDERS_KEY = "pinball-arcade-studio-folders";
const HEIGHT_KEY = "pinball-arcade-studio-files-height";
// the drawer's height a first unfolding takes, and the least it keeps, px
export const FILES_HEIGHT_PX = 260;
export const FILES_MIN_PX = 90;

function stored<T>(key: string, fallback: T): T {
  try {
    const v = localStorage.getItem(key);
    return v === null ? fallback : (JSON.parse(v) as T);
  } catch {
    return fallback;
  }
}

function keep(key: string, value: unknown): void {
  try {
    localStorage.setItem(key, JSON.stringify(value));
  } catch {
    // a browser without storage keeps the choice until the page reloads
  }
}

// the folders folded, by their path, which this browser remembers
export const foldedFolders = signal<string[]>(stored(FOLDERS_KEY, []));

export function foldFolder(folder: string): void {
  const list = foldedFolders.value;
  foldedFolders.value = list.includes(folder) ? list.filter((f) => f !== folder) : [...list, folder];
  keep(FOLDERS_KEY, foldedFolders.value);
}

// the unfolded drawer's height, px, which a drag on its top edge sets
export const filesHeight = signal<number>(stored(HEIGHT_KEY, FILES_HEIGHT_PX));

export function setFilesHeight(px: number, room: number): void {
  filesHeight.value = Math.round(Math.max(FILES_MIN_PX, Math.min(Math.max(FILES_MIN_PX, room), px)));
  keep(HEIGHT_KEY, filesHeight.value);
}

let next = 0;
const update = (id: number, change: Partial<Dropped>) => (dropped.value = dropped.value.map((d) => (d.id === id ? { ...d, ...change } : d)));

// The folders of a game in the tree's order, and the files at its top.
export const FOLDERS = ["modes", "slides", "templates", "lights", "pictures", "audio", "video"];

// Gets the tree of a game's files: those at its top, then each folder with its files.
export function treeOf(paths: string[]): { top: string[]; folders: [string, string[]][] } {
  const top = paths.filter((p) => !p.includes("/")).sort((a, b) => (a === "game.yml" ? -1 : b === "game.yml" ? 1 : a.localeCompare(b)));
  const named = new Map<string, string[]>();
  for (const p of paths.filter((p) => p.includes("/"))) {
    const folder = p.slice(0, p.indexOf("/"));
    named.set(folder, [...(named.get(folder) ?? []), p]);
  }
  const order = [...FOLDERS, ...[...named.keys()].filter((f) => !FOLDERS.includes(f)).sort()];
  return { top, folders: order.map((f) => [f, (named.get(f) ?? []).sort()] as [string, string[]]) };
}

// Turns dropped files into the game's files one after the other and picks the first file each made.
// A file that is no picture, sound or video, or that the browser cannot decode, stays in the list with
// its error.
export async function dropFiles(files: File[], convert: (f: File, progress: (d: number) => void) => Promise<MediaFile[]> = convertMedia, put: typeof putAsset = putAsset): Promise<void> {
  const entries = files.map((f) => ({ file: f, entry: { id: next++, name: f.name, done: 0, error: kindOf(f) ? null : "no picture, sound or video" } }));
  dropped.value = [...dropped.value, ...entries.map((e) => e.entry)];
  showFiles(true);
  for (const { file, entry } of entries) {
    if (entry.error) continue;
    try {
      const made = await convert(file, (done) => update(entry.id, { done }));
      for (const m of made) {
        const said = await put(m.path, m.bytes, fetch, m.size);
        if (said.startsWith("not") || / is longer than /.test(said)) throw new Error(said);
      }
      dropped.value = dropped.value.filter((d) => d.id !== entry.id);
      if (made[0]) pickedFile.value = made[0].path;
    } catch (error) {
      update(entry.id, { error: error instanceof Error ? error.message : String(error) });
    }
  }
}

export const dismiss = (id: number) => (dropped.value = dropped.value.filter((d) => d.id !== id));
