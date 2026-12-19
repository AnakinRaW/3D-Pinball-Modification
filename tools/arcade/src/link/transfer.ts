// Copies files between the Teensy's card and a folder of the computer that the browser opened, in
// both directions, folders with everything below them.
import { joinPath, listTree, upload, type CardEntry, type CardLink } from "./card-link";

// a folder or a file of the computer, as Chrome's and Edge's file system handles give it
export interface LocalFile {
  kind: "file";
  name: string;
  getFile(): Promise<Blob>;
  createWritable(): Promise<{ write(data: Uint8Array): Promise<void>; close(): Promise<void> }>;
}
export interface LocalDir {
  kind: "directory";
  name: string;
  values(): AsyncIterable<LocalFile | LocalDir>;
  getDirectoryHandle(name: string, options?: { create?: boolean }): Promise<LocalDir>;
  getFileHandle(name: string, options?: { create?: boolean }): Promise<LocalFile>;
  removeEntry?(name: string): Promise<void>;
  // whether the page may still read and write the folder, which a reload asks again
  queryPermission?(options: { mode: "readwrite" }): Promise<PermissionState>;
  requestPermission?(options: { mode: "readwrite" }): Promise<PermissionState>;
  // whether another handle names the same folder of the disk
  isSameEntry?(other: LocalDir): Promise<boolean>;
}
export type LocalHandle = LocalFile | LocalDir;

// a file a copy writes, with its size, for the progress
export interface Step {
  path: string;
  bytes: number;
}

// Tells how far a copy is: the file it writes and the bytes of every file before it and of this one.
export type Progress = (file: string, done: number, total: number) => void;

// Gets the entries of a local folder, folders first, each by name.
export async function localEntries(dir: LocalDir): Promise<LocalHandle[]> {
  const out: LocalHandle[] = [];
  for await (const h of dir.values()) out.push(h);
  return out.sort((a, b) => Number(b.kind === "directory") - Number(a.kind === "directory") || a.name.localeCompare(b.name));
}

// Gets every file below the handles, each with its path below the folder that holds the handles.
async function localTree(handles: LocalHandle[], below = ""): Promise<{ path: string; file: LocalFile }[]> {
  const out: { path: string; file: LocalFile }[] = [];
  for (const h of handles) {
    const rel = below ? `${below}/${h.name}` : h.name;
    if (h.kind === "file") out.push({ path: rel, file: h });
    else out.push(...(await localTree(await localEntries(h), rel)));
  }
  return out;
}

// Writes the local files and folders into a directory of the card. `refuse` names the reason a
// file must not go onto the card, or gives null. Gets the paths the copy wrote.
export async function copyToCard(
  link: CardLink,
  cardDir: string,
  handles: LocalHandle[],
  progress: Progress,
  refuse: (cardPath: string, data: Uint8Array) => string | null = () => null,
): Promise<string[]> {
  const files = await localTree(handles);
  const sizes = await Promise.all(files.map(async (f) => (await f.file.getFile()).size));
  const total = sizes.reduce((a, b) => a + b, 0);
  let before = 0;
  const written: string[] = [];
  for (const [i, f] of files.entries()) {
    const path = joinPath(cardDir, f.path);
    const data = new Uint8Array(await (await f.file.getFile()).arrayBuffer());
    const reason = refuse(path, data);
    if (reason) throw new Error(`${path}: ${reason}`);
    progress(path, before, total);
    await upload(link, path, data, (n) => progress(path, before + n, total));
    before += sizes[i];
    written.push(path);
  }
  return written;
}

// Writes the card's entries of a directory into a local folder, directories with everything below
// them. Gets the paths the copy wrote, below the local folder.
export async function copyFromCard(
  link: CardLink,
  cardDir: string,
  entries: CardEntry[],
  target: LocalDir,
  progress: Progress,
): Promise<string[]> {
  const steps: Step[] = [];
  for (const e of entries) {
    if (e.dir) {
      for (const f of await listTree(link, joinPath(cardDir, e.name))) steps.push({ path: `${e.name}/${f.path}`, bytes: f.bytes });
    } else {
      steps.push({ path: e.name, bytes: e.bytes });
    }
  }
  const total = steps.reduce((a, s) => a + s.bytes, 0);
  let before = 0;
  for (const s of steps) {
    progress(s.path, before, total);
    const data = await link.get(joinPath(cardDir, s.path));
    const parts = s.path.split("/");
    let dir = target;
    for (const name of parts.slice(0, -1)) dir = await dir.getDirectoryHandle(name, { create: true });
    const out = await (await dir.getFileHandle(parts[parts.length - 1], { create: true })).createWritable();
    await out.write(data);
    await out.close();
    before += s.bytes;
    progress(s.path, before, total);
  }
  return steps.map((s) => s.path);
}
