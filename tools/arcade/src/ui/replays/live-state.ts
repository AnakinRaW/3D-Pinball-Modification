// Follow in the Replays view: the simulated machine plays the game the machine runs, from the moment
// Follow is pressed. The firmware names the replay it writes and how many of its bytes hold the game so
// far. Those bytes come from the card and play to their end at once, so the simulated machine stands
// where the machine stands. From there each entry the firmware sends feeds the module live, a little
// behind the machine. A game that starts while Follow runs is joined the same way. A Teensy that
// restarts, or that a tool's upload had, forgets the watch, so Follow asks again once the card
// service answers on the new connection.
import { effect, signal } from "@preact/signals";
import { laterUs } from "../../sim/feed";
import { LiveClock, liveCommands, readLiveLine } from "../../sim/live";
import { isDriverEvent, parseRecording, type RunEntry } from "../../sim/recording";
import type { Connection } from "../../link/web-serial";
import { connection, sendLine, watchLines } from "../machine/connection";
import { machine, paused, playRun, position, replay } from "../studio/tabs/simulate/simulate-state";

// how often the card is asked again for a file that does not yet hold the named bytes, and the wait
export const FETCH_TRIES = 20;
export const FETCH_WAIT_MS = 250;

// where Follow stands:
// - off: not pressed
// - joining: the replay's bytes so far are fetched and played
// - live: the simulated machine follows the machine
// - ended: the game stopped, and the next one is joined once it starts
// - idle: the machine writes no replay, as while no game runs, without a card or with replays off
// - failed: why the game could not be followed
export type LiveState = "off" | "joining" | "live" | "ended" | "idle" | "failed";
export const live = signal<{ state: LiveState; text: string }>({ state: "off", text: "" });

let stopWatching: (() => void) | null = null;
// counts the joins, so a join that a later one overtook drops its result
let joins = 0;
// the entries that came while the join fetched and played the file
let waiting: RunEntry[] = [];
// the clock of the game followed, and the latest time a driver event was fed at
let clock = new LiveClock();
let fedAt = 0;
// the connection the watch was asked on
let watchedOn: Connection | null = null;

const set = (state: LiveState, text = "") => (live.value = { state, text });

// Starts following the machine on the Teensy.
export function startFollow(): void {
  if (stopWatching || !connection.value) return;
  stopWatching = watchLines((line) => take(line.text));
  watchedOn = connection.value;
  set("joining", "Asking the machine");
  void sendLine(liveCommands.watch);
}

// Stops following. The simulated machine stays where it stands.
export function stopFollow(): void {
  if (!stopWatching) return;
  stopWatching();
  stopWatching = null;
  ++joins;
  waiting = [];
  void sendLine(liveCommands.stop);
  const r = replay.value;
  if (r?.live) replay.value = { run: r.run, startUs: r.startUs };
  paused.value = true;
  set("off");
}

export const following = () => stopWatching !== null;

// Asks the machine again while Follow runs once the connection is new, and waits while there is
// none. The join that ran on the old connection drops its result.
effect(() => {
  const c = connection.value;
  if (!stopWatching || c === watchedOn) return;
  watchedOn = c;
  ++joins;
  waiting = [];
  if (!c) return void set("joining", "Waiting for the Teensy to return");
  set("joining", "Asking the machine");
  void sendLine(liveCommands.watch);
});

// Takes a line from the Teensy.
function take(text: string): void {
  const l = readLiveLine(text);
  if (!l) return;
  const now = performance.now();
  switch (l.kind) {
    case "file":
      void join(l.path, l.bytes);
      break;
    case "entry":
      clock.known(l.entry.at, now);
      if (live.value.state === "joining") waiting.push(l.entry);
      else if (live.value.state === "live") feed([l.entry]);
      break;
    case "time":
      clock.known(l.us, now);
      break;
    case "end":
      clock.end(l.lengthUs);
      if (live.value.state === "live") end(l.lengthUs);
      break;
    case "idle":
      ++joins;
      set("idle", "No game is being recorded");
      break;
    case "fail":
      set("failed", l.reason);
      break;
  }
}

// Plays the game followed to its stop.
function end(lengthUs: number): void {
  const r = replay.value;
  if (r?.live) replay.value = { ...r, run: { ...r.run, lengthUs, cut: undefined } };
  set("ended", "The game is over");
}

// Fetches a file of the card until it holds the bytes given. Gets its text up to them, or why not.
async function fetchStart(path: string, bytes: number): Promise<string | { error: string }> {
  for (let i = 0; i < FETCH_TRIES; ++i) {
    const c = connection.value;
    if (!c) return { error: "the Teensy is not connected" };
    const data = await c.link.get(path);
    if (data.length >= bytes) return new TextDecoder().decode(data.subarray(0, bytes));
    await new Promise((r) => setTimeout(r, FETCH_WAIT_MS));
  }
  return { error: `the card does not hold ${path} as far as the machine named` };
}

// Joins the game whose replay holds the bytes given so far: plays them to their end on a fresh
// machine, then the entries that came meanwhile.
async function join(path: string, bytes: number): Promise<void> {
  const mine = ++joins;
  waiting = [];
  clock = new LiveClock();
  set("joining", "Fetching the game so far");
  try {
    const text = await fetchStart(path, bytes);
    if (mine !== joins) return;
    if (typeof text !== "string") return void set("failed", text.error);
    const parsed = parseRecording(text);
    if ("error" in parsed) return void set("failed", parsed.error);
    const run = parsed.run;
    set("joining", "Catching up");
    const problem = await playRun(run, run.lengthUs);
    if (mine !== joins) return;
    if (problem !== null) return void set("failed", problem);
    const r = replay.value!;
    replay.value = { ...r, live: clock };
    fedAt = run.events.filter(isDriverEvent).reduce((t, e) => Math.max(t, e.at), 0);
    paused.value = false;
    set("live", "Live");
    const meanwhile = waiting;
    waiting = [];
    feed(meanwhile);
    // a game that stopped while the join ran plays to its end
    if (clock.ended) end(clock.targetUs(performance.now()));
  } catch (e) {
    if (mine === joins) set("failed", (e as Error).message);
  }
}

// Hands entries of the game followed to the module, each driver event at its time. An entry the
// module's time has passed already would play late, so the machine is asked to start over.
function feed(entries: RunEntry[]): void {
  const r = replay.value;
  const m = machine.value;
  if (!r?.live || !m || entries.length === 0) return;
  const events = [...r.run.events];
  let lengthUs = r.run.lengthUs;
  for (const e of entries) {
    if (isDriverEvent(e)) {
      if (e.at < position.value) {
        set("joining", "Catching up again");
        void sendLine(liveCommands.watch);
        return;
      }
      // the feed publishes by time, so an event stamped before the one the host took ahead of it
      // goes in at that one's time and keeps the host's order
      fedAt = Math.max(fedAt, e.at);
      m.feedEvent(e.type, e.source, e.payload, laterUs(r.startUs, fedAt));
    }
    events.push(e);
    lengthUs = Math.max(lengthUs, e.at);
  }
  replay.value = { ...r, run: { ...r.run, events, lengthUs } };
}
