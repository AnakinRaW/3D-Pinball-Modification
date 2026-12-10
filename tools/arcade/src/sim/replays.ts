// The machine's replays on its card and what a replay's records say about its game. The machine writes
// a replay of every game into /replays, named after the game and a number that runs across all games,
// such as free-play-000042.run.json, and the card service lists and fetches them. A replay's records
// hold the game's phase, the ball each player plays, the scores, the lost balls, the modes and the
// time limit, each at its time since the game started, so the state of the game at any time reads
// from the records before it.
import type { CardEntry, CardLink } from "../link/card-link";
import { RUN_EXTENSION, type Recording, type GameRecord, GAME_PHASES } from "./recording";

// the folder of the replays at the card's root, replay-recorder.h: FOLDER
export const REPLAY_FOLDER = "/replays";
// a replay's file name: the game's id, a dash and the number of six digits, replay-recorder.h: NUMBER_DIGITS
const REPLAY_NAME = new RegExp(`^(.+)-(\\d{6})${RUN_EXTENSION.replaceAll(".", "\\.")}$`);

// a replay on the card, by its file
export interface CardReplay {
  name: string; // the file's name in the folder
  path: string;
  game: string; // the game's id
  number: number; // the number that gives the order of play
  bytes: number;
}

// Gets the game's id and the number a replay's file name holds, or null for a file that is no replay.
export function replayName(name: string): { game: string; number: number } | null {
  const m = REPLAY_NAME.exec(name);
  return m ? { game: m[1]!, number: Number(m[2]) } : null;
}

// Gets the replays of the card from a listing of its folder, the newest first.
export function cardReplays(entries: CardEntry[]): CardReplay[] {
  const out: CardReplay[] = [];
  for (const e of entries) {
    const n = e.dir ? null : replayName(e.name);
    if (n) out.push({ name: e.name, path: `${REPLAY_FOLDER}/${e.name}`, bytes: e.bytes, ...n });
  }
  return out.sort((a, b) => b.number - a.number);
}

// Lists the replays on the card, the newest first. A card without the folder holds none.
export async function listCardReplays(link: Pick<CardLink, "list">): Promise<CardReplay[]> {
  const root = await link.list("/");
  if (!root.some((e) => e.dir && `/${e.name}` === REPLAY_FOLDER)) return [];
  return cardReplays(await link.list(REPLAY_FOLDER));
}

// The game as a replay's records leave it at a time.
export interface GameAt {
  phase: (typeof GAME_PHASES)[number] | null; // null before the first phase record
  player: number | null; // the player whose ball runs, counted from 0
  ball: number | null; // that player's ball as the record numbers it
  scores: number[]; // each player's score, by player
  lost: number; // how many balls the game lost
  modes: string[]; // the modes started and not yet completed or failed, in the order they started
  completed: string[]; // the modes completed, in that order
  limit: boolean; // whether the replay reached the size at which the machine stops writing it
}

// Gets the game as the records of a replay leave it at a time in µs since the game started, the
// records at that time included.
export function gameAt(run: Pick<Recording, "events">, atUs: number): GameAt {
  const g: GameAt = { phase: null, player: null, ball: null, scores: [], lost: 0, modes: [], completed: [], limit: false };
  for (const e of run.events) {
    if (!("record" in e) || e.at > atUs) continue;
    const r = e as GameRecord;
    switch (r.record) {
      case "phase":
        g.phase = r.phase;
        break;
      case "ball":
        g.player = r.player;
        g.ball = r.ball;
        break;
      case "score":
        while (g.scores.length <= r.player) g.scores.push(0);
        g.scores[r.player] = r.score;
        break;
      case "lost":
        g.lost = r.count;
        break;
      case "limit":
        g.limit = true;
        break;
      case "mode":
        g.modes = g.modes.filter((m) => m !== r.mode);
        if (r.outcome === "started") g.modes.push(r.mode);
        else if (r.outcome === "completed") g.completed.push(r.mode);
        break;
    }
  }
  return g;
}

// Gets the game as its replay ends.
export const gameAtEnd = (run: Pick<Recording, "events" | "lengthUs">): GameAt => gameAt(run, Number.MAX_SAFE_INTEGER);
