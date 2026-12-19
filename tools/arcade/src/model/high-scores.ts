// The lists of high scores a game keeps on the machine's card, as the host writes them into
// /games/<id>/highscores.yml: one list for each setup under lists, by the setup's key, or one list
// at the file's top. A list of times holds the shortest time to the goal first.
import { parse } from "yaml";

export interface HighScoreEntry {
  name: string;
  value: number; // the score, or the time in milliseconds in a list of times
}

export interface HighScoreList {
  setup: string; // the setup's key, such as "play.challenge rounds=3", empty for the list at the top
  order: "score" | "time";
  entries: HighScoreEntry[];
}

// Gets one list from its map, or null where the map holds no entries.
function listOf(setup: string, value: unknown): HighScoreList | null {
  if (!value || typeof value !== "object") return null;
  const { order, entries } = value as { order?: unknown; entries?: unknown };
  if (!Array.isArray(entries)) return null;
  const time = order === "time";
  const read: HighScoreEntry[] = [];
  for (const e of entries) {
    if (!e || typeof e !== "object") continue;
    const { name, score, time: ms } = e as Record<string, unknown>;
    const value = Number(time ? ms : score);
    if (Number.isFinite(value)) read.push({ name: String(name ?? ""), value });
  }
  return { setup, order: time ? "time" : "score", entries: read };
}

// Reads the lists of a highscores.yml, none where the text is no such file.
export function readHighScores(text: string | undefined): HighScoreList[] {
  if (!text) return [];
  let doc: unknown;
  try {
    doc = parse(text);
  } catch {
    return [];
  }
  if (!doc || typeof doc !== "object") return [];
  const lists = (doc as { lists?: unknown }).lists;
  if (lists && typeof lists === "object") {
    return Object.entries(lists as Record<string, unknown>)
      .map(([setup, list]) => listOf(setup, list))
      .filter((l): l is HighScoreList => l !== null);
  }
  const top = listOf("", doc);
  return top ? [top] : [];
}

// Writes a time in milliseconds as the machine's screens do, such as 0:42.7.
export function formatTime(ms: number): string {
  const tenths = Math.floor(ms / 100);
  const minutes = Math.floor(tenths / 600);
  const seconds = Math.floor((tenths % 600) / 10);
  return `${minutes}:${String(seconds).padStart(2, "0")}.${tenths % 10}`;
}

// Writes an entry's value as its list orders it.
export const entryValue = (list: HighScoreList, e: HighScoreEntry): string =>
  list.order === "time" ? formatTime(e.value) : e.value.toLocaleString("en-US");
