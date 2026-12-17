// The replays the Replays view lists and the one it plays: the machine's replays on the card in the
// Teensy, read over the card service, and runs opened from files on the computer. A replay of the card
// is fetched once it is picked and kept for the visit. A picked replay plays back on the simulated
// machine of the Simulate tab, whose event feed hands the firmware the replay's events.
import { signal } from "@preact/signals";
import { parseRecording, type Recording } from "../../sim/recording";
import { listCardReplays, type CardReplay } from "../../sim/replays";
import { connection } from "../machine/connection";
import { stopFollow } from "./live-state";
import { paused, playRun } from "../studio/tabs/simulate/simulate-state";

// a replay the list offers: one on the card, or a file opened from the computer
export interface ReplayItem {
  key: string; // "card:" and the path on the card, or "disk:" and a count
  from: "card" | "disk";
  name: string; // the file's name
  game: string; // the game's id
  number?: number; // the number the machine gave a replay of the card
  bytes: number;
  run?: Recording; // the run once it is read
  error?: string; // why the file did not read as a run
}

// the replays on the card, the newest first, and why the card could not be listed
export const cardItems = signal<ReplayItem[]>([]);
export const cardProblem = signal<string | null>(null);
// the files opened from the computer, the latest opening first
export const diskItems = signal<ReplayItem[]>([]);
// the replay picked, a replay being fetched or started, and why the picked one does not play
export const pickedKey = signal<string | null>(null);
export const loading = signal<string | null>(null);
export const problem = signal<string | null>(null);
// the bytes of the replay being fetched that have arrived, and the bytes it has
export const fetched = signal<{ bytes: number; total: number } | null>(null);

let opened = 0;

const fromCard = (r: CardReplay, run?: Recording): ReplayItem => ({
  key: `card:${r.path}`,
  from: "card",
  name: r.name,
  game: r.game,
  number: r.number,
  bytes: r.bytes,
  run,
});

// Lists the replays on the card in the Teensy, keeping those already fetched. No card service lists none.
export async function readCard(): Promise<void> {
  const c = connection.value;
  if (!c) {
    cardItems.value = [];
    cardProblem.value = null;
    return;
  }
  try {
    const known = new Map(cardItems.value.map((i) => [i.key, i]));
    cardItems.value = (await listCardReplays(c.link)).map((r) => {
      const was = known.get(`card:${r.path}`);
      return fromCard(r, was?.bytes === r.bytes ? was.run : undefined);
    });
    cardProblem.value = null;
  } catch (e) {
    cardProblem.value = (e as Error).message;
  }
}

// Reads files from the computer as runs, puts them at the top of the list in the order given, and plays
// the first that reads.
export async function openFiles(files: File[]): Promise<void> {
  const read: ReplayItem[] = [];
  for (const f of files) {
    const parsed = parseRecording(await f.text());
    const item: ReplayItem = { key: `disk:${++opened}`, from: "disk", name: f.name, game: "", bytes: f.size };
    if ("error" in parsed) item.error = parsed.error;
    else {
      item.run = parsed.run;
      item.game = parsed.run.game;
    }
    read.push(item);
  }
  diskItems.value = [...read, ...diskItems.value];
  const first = read.find((i) => !i.error);
  if (first) await playItem(first.key);
}

// Gets a replay of the list by its key.
export const itemOf = (key: string | null): ReplayItem | undefined => [...cardItems.value, ...diskItems.value].find((i) => i.key === key);

// Fetches a replay of the card with its progress, which then stays in the list with its run.
async function fetchRun(item: ReplayItem): Promise<Recording | string> {
  const c = connection.value;
  if (!c) return "the Teensy is not connected";
  fetched.value = { bytes: 0, total: item.bytes };
  try {
    const data = await c.link.get(item.key.slice("card:".length), { progress: (bytes, total) => (fetched.value = { bytes, total }) });
    const parsed = parseRecording(new TextDecoder().decode(data));
    if ("error" in parsed) return parsed.error;
    cardItems.value = cardItems.value.map((i) => (i.key === item.key ? { ...i, run: parsed.run } : i));
    return parsed.run;
  } finally {
    fetched.value = null;
  }
}

// Plays a replay of the list from its start on a fresh simulated machine.
export async function playItem(key: string): Promise<void> {
  const item = itemOf(key);
  if (!item || loading.value) return;
  stopFollow();
  pickedKey.value = key;
  problem.value = item.error ?? null;
  if (item.error) return;
  loading.value = key;
  try {
    const run = item.run ?? (await fetchRun(item));
    if (typeof run === "string") {
      problem.value = run;
      return;
    }
    problem.value = await playRun(run);
    paused.value = false;
  } catch (e) {
    problem.value = (e as Error).message;
  } finally {
    loading.value = null;
  }
}

// Deletes a replay from the card and lists the card again. The replay a running game writes stays,
// as the card service refuses it. A replay that plays plays on.
export async function deleteItem(key: string): Promise<void> {
  const c = connection.value;
  const item = itemOf(key);
  if (!c || !item || item.from !== "card") return;
  try {
    await c.link.delete(key.slice("card:".length));
    problem.value = null;
  } catch (e) {
    problem.value = (e as Error).message;
  }
  await readCard();
}

// Forgets the picked replay as the view goes.
export function dropPick(): void {
  stopFollow();
  pickedKey.value = null;
  problem.value = null;
}
