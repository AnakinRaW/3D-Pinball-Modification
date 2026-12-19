// The files of the open game that are no text, such as its pictures, sounds and videos. The bytes of
// a file added in the Studio stay in the page, and a game of the repository or of a folder writes it
// into its folder at once. A game of a folder reads every other file from the folder, which a page
// keeps once read, and every other game fetches it from where the app bundles the game's folder.
import { signal } from "@preact/signals";
import { readFolderFile } from "../../../model/folder-games";
import { sources } from "../../../sources";
import { addAsset, workspace, type Workspace } from "../tabs/rules/workspace";

// the bytes of the files added in this page, by the game's key and the path inside its folder
const added = new Map<string, Uint8Array>();
const urls = new Map<string, string>();
// the sizes of the videos made in this page, which their files do not hold
const sizes = new Map<string, { width: number; height: number }>();
// rises with every file added or removed, so a view of a file shows its new bytes
export const assetsChanged = signal(0);

const keyOf = (w: Workspace, path: string) => `${w.key}/${path}`;

// Gets the size a video of the game was made at in this page, or null.
export const madeSize = (w: Workspace, path: string) => sizes.get(keyOf(w, path)) ?? null;

// the files of games of a folder that are being read, by the game's key and the path
const reading = new Set<string>();

// Reads a file of a game of a folder into the page, and tells the views once it stands there.
function readFromFolder(w: Workspace, path: string): Promise<Uint8Array | null> {
  const key = keyOf(w, path);
  reading.add(key);
  return readFolderFile(w.folder!, path).then((bytes) => {
    reading.delete(key);
    if (bytes) {
      added.set(key, bytes);
      assetsChanged.value++;
    }
    return bytes;
  });
}

// Gets the URL a file of the game loads from, or null where neither the page nor the app holds it.
// A file of a game of a folder gets its URL once the page has read it.
export function assetUrl(w: Workspace, path: string): string | null {
  const key = keyOf(w, path);
  void assetsChanged.value;
  const bytes = added.get(key);
  if (bytes) {
    if (!urls.has(key)) urls.set(key, URL.createObjectURL(new Blob([bytes as BlobPart])));
    return urls.get(key)!;
  }
  if (w.folder) {
    if (!reading.has(key)) void readFromFolder(w, path);
    return null;
  }
  const end = `/${w.id}/${path}`;
  const all = w.key.startsWith("test:") ? sources.testGameFiles : w.repo ? sources.repoGameFiles : {};
  const found = Object.keys(all).find((k) => k.split("\\").join("/").endsWith(end));
  return found ? all[found]! : null;
}

// Gets the bytes of a file of the game, or null where they cannot be read.
export async function assetBytes(w: Workspace, path: string, fetcher: typeof fetch = fetch): Promise<Uint8Array | null> {
  const bytes = added.get(keyOf(w, path));
  if (bytes) return bytes;
  if (w.folder) return readFromFolder(w, path);
  const url = assetUrl(w, path);
  if (!url) return null;
  try {
    const answer = await fetcher(url);
    return answer.ok ? new Uint8Array(await answer.arrayBuffer()) : null;
  } catch {
    return null;
  }
}

// Adds a file to the game, or replaces it, and writes it into the folder of a game of the repository
// or of a folder. Returns what the server said.
export async function putAsset(path: string, bytes: Uint8Array, fetcher: typeof fetch = fetch, size?: { width: number; height: number }): Promise<string> {
  const w = workspace.value;
  if (!w) return "not written: no game is open";
  const key = keyOf(w, path);
  added.set(key, bytes);
  if (size) sizes.set(key, size);
  else sizes.delete(key);
  const url = urls.get(key);
  if (url) URL.revokeObjectURL(url);
  urls.delete(key);
  const said = await addAsset(path, bytes, fetcher);
  assetsChanged.value++;
  return said;
}

// Removes a file from the game, and from the folder of a game of the repository or of a folder.
export async function removeAsset(path: string, fetcher: typeof fetch = fetch): Promise<string> {
  const w = workspace.value;
  if (!w) return "not removed: no game is open";
  const said = await addAsset(path, undefined, fetcher);
  if (said !== `${path} removed`) return said;
  const key = keyOf(w, path);
  added.delete(key);
  sizes.delete(key);
  const url = urls.get(key);
  if (url) URL.revokeObjectURL(url);
  urls.delete(key);
  const now = workspace.value;
  if (now && now.key === w.key) workspace.value = { ...now, assets: now.assets.filter((p) => p !== path) };
  assetsChanged.value++;
  return `${path} removed`;
}
