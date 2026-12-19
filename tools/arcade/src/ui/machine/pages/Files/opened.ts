// The file of the card that the Files page has open: what it opens as, its bytes as they arrive
// over the link and the rate at which they come. A video brings the sound that plays with it.
import { signal } from "@preact/signals";
import { joinPath, type CardEntry, type CardLink } from "../../../../link/card-link";
import { fileKind, readsAsText, SNIFF_BYTES, videoSound, type FileKind } from "./kinds";
import { ArrivalRate } from "../../../viewer/player";

// how often the page draws the arrival of a file, at most
export const DRAW_MS = 100;

export interface OpenFile {
  path: string;
  name: string;
  kind: FileKind;
  bytes: number; // the size the listing gave
  buffer: Uint8Array | null; // the file, filled as it arrives; null before its size came
  arrived: number; // the bytes of it received
  rate: number; // the bytes a second the link brings
  done: boolean;
  error: string | null;
  sound: Uint8Array | null; // the whole sound of a video, null for none
}

// the open file, null for none; while the file arrives it changes at most every DRAW_MS
export const opened = signal<OpenFile | null>(null);

let token = 0;
let drawTimer: ReturnType<typeof setTimeout> | null = null;

function drawSoon(draw: () => void) {
  drawTimer ??= setTimeout(() => {
    drawTimer = null;
    draw();
  }, DRAW_MS);
}

// Closes the open file. A get under way runs to its end, since the card service sends every chunk
// it began, and its bytes are dropped.
export function closeFile() {
  token++;
  opened.value = null;
}

// Gets the sound of a video where the card holds it, else null.
async function soundOf(link: CardLink, path: string): Promise<Uint8Array | null> {
  const sound = videoSound(path);
  if (!sound) return null;
  const dir = sound.slice(0, sound.lastIndexOf("/"));
  const name = sound.slice(dir.length + 1);
  try {
    if (!(await link.list(dir)).some((e) => !e.dir && e.name === name)) return null;
  } catch {
    return null;
  }
  return link.get(sound);
}

// Opens a file of a directory of the card. An unknown file larger than SNIFF_BYTES stays unread.
export async function openFile(link: CardLink, dir: string, entry: CardEntry): Promise<void> {
  const mine = ++token;
  const path = joinPath(dir, entry.name);
  const file: OpenFile = {
    path,
    name: entry.name,
    kind: fileKind(entry.name),
    bytes: entry.bytes,
    buffer: null,
    arrived: 0,
    rate: 0,
    done: false,
    error: null,
    sound: null,
  };
  opened.value = file;
  if (file.kind === "other" && entry.bytes > SNIFF_BYTES) {
    file.done = true;
    return;
  }
  const current = () => mine === token;
  const update = (change: Partial<OpenFile>) => {
    if (!current()) return;
    Object.assign(file, change);
    opened.value = { ...file };
  };
  try {
    if (file.kind === "video") {
      const sound = await soundOf(link, path);
      if (!current()) return;
      update({ sound });
    }
    const rate = new ArrivalRate();
    const data = await link.get(path, {
      begin: (buffer) => update({ buffer }),
      progress: (at) => {
        if (!current()) return;
        rate.note(at);
        file.arrived = at;
        file.rate = rate.bytesPerS(at);
        drawSoon(() => update({}));
      },
    });
    const kind = file.kind === "other" ? (readsAsText(data) ? "text" : "other") : file.kind;
    update({ buffer: data, arrived: data.length, done: true, kind });
  } catch (e) {
    update({ error: (e as Error).message, done: true });
  }
}
