// The lines of the firmware's replay watch, host/replay-watch.h, through which the Arcade follows the
// game the machine runs. "REPLAY WATCH" names the replay being written and how many of its bytes hold
// the game so far. The Arcade fetches those bytes from the card, plays them to their end and from there
// takes each further entry as a line, with the game's time between them. The clock of the simulated
// machine stays a little behind the machine's, so every entry arrives before the module's time
// reaches it.
import { DRIVER_EVENT_TYPES } from "./feed";
import { RUN_RECORDS, type RunEntry } from "./recording";

// the commands that start and end the lines, as the firmware takes them
export const liveCommands = { watch: "REPLAY WATCH", stop: "REPLAY STOP" };

// how far the module's time stays behind the machine's, µs: about the time an entry takes from the
// recorder over USB into the module, an estimate
export const LIVE_DELAY_US = 50_000;
// how long the module's time runs on past the machine's last known time, µs: a little more than the
// firmware's period of the game's time, ReplayWatch::TIME_PERIOD_MS, so a quiet link stops the clock
export const LIVE_STALL_US = 300_000;

// a line of the replay watch
export type LiveLine =
  | { kind: "file"; path: string; bytes: number } // the replay being written and its bytes up to now
  | { kind: "entry"; entry: RunEntry } // an entry the recorder appended
  | { kind: "time"; us: number } // the game's time in µs since its start
  | { kind: "end"; lengthUs: number } // the game stopped
  | { kind: "idle" } // no replay is written
  | { kind: "fail"; reason: string };

const PREFIX = "REPLAY ";

// Gets whether a value reads as an entry of a run: a time and a driver event or a game record.
function isEntry(v: unknown): v is RunEntry {
  if (!v || typeof v !== "object") return false;
  const e = v as Record<string, unknown>;
  if (typeof e.at !== "number" || !Number.isInteger(e.at) || e.at < 0) return false;
  if ("record" in e) return (RUN_RECORDS as readonly unknown[]).includes(e.record);
  return (DRIVER_EVENT_TYPES as readonly unknown[]).includes(e.type) && typeof e.source === "number" && typeof e.payload === "number";
}

const count = (s: string | undefined): number | null => (s !== undefined && /^\d+$/.test(s) ? Number(s) : null);

// Reads a line of the replay watch, null for any other line and for one that does not read.
export function readLiveLine(text: string): LiveLine | null {
  if (!text.startsWith(PREFIX)) return null;
  const rest = text.slice(PREFIX.length);
  const space = rest.indexOf(" ");
  const word = space < 0 ? rest : rest.slice(0, space);
  const value = space < 0 ? "" : rest.slice(space + 1);
  switch (word) {
    case "FILE": {
      const last = value.lastIndexOf(" ");
      const bytes = count(value.slice(last + 1));
      return last > 0 && bytes !== null ? { kind: "file", path: value.slice(0, last), bytes } : null;
    }
    case "ENTRY": {
      try {
        const entry: unknown = JSON.parse(value);
        return isEntry(entry) ? { kind: "entry", entry } : null;
      } catch {
        return null;
      }
    }
    case "TIME": {
      const us = count(value);
      return us === null ? null : { kind: "time", us };
    }
    case "END": {
      const lengthUs = count(value);
      return lengthUs === null ? null : { kind: "end", lengthUs };
    }
    case "IDLE":
      return { kind: "idle" };
    case "FAIL":
      return { kind: "fail", reason: value };
  }
  return null;
}

// The time the module plays to while it follows the machine: the machine's last known time, run on
// with the computer's clock for at most LIVE_STALL_US, less LIVE_DELAY_US. It never goes back, and
// once the game stopped it is the game's length.
export class LiveClock {
  private knownUs = -1;
  private knownMs = 0;
  private shownUs = 0;
  private endUs: number | null = null;

  // Takes a time of the game the machine has reached, at the computer's time nowMs.
  known(us: number, nowMs: number): void {
    if (us < this.knownUs) return;
    this.knownUs = us;
    this.knownMs = nowMs;
  }

  // Takes the game's stop.
  end(lengthUs: number): void {
    this.endUs = lengthUs;
  }

  get ended(): boolean {
    return this.endUs !== null;
  }

  // Gets the time in µs since the game's start the module plays to at the computer's time nowMs.
  targetUs(nowMs: number): number {
    if (this.endUs !== null) return this.endUs;
    if (this.knownUs < 0) return 0;
    const ran = Math.min(Math.max(0, nowMs - this.knownMs) * 1000, LIVE_STALL_US);
    this.shownUs = Math.max(this.shownUs, Math.round(this.knownUs + ran - LIVE_DELAY_US));
    return this.shownUs;
  }
}
