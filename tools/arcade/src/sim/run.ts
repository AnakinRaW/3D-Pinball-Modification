// A run of one game in the WebAssembly module: recorded while it is played, and played back through
// the event feed. A run starts where the host leaves the game choice for the game; its times count
// from there. Playback starts a fresh module with the run's config, waits for the game choice,
// starts the run's game and feeds every recorded event at its time after that start, so the firmware
// takes the same events at the same times as in the run. A seek forward runs passes without drawing;
// a seek back starts a fresh module and runs to the target. A run of virtual play carries the ball
// track, which ballAt reads at the playback's position. A run without one, such as a replay of the
// machine, shows the bats as its flipper buttons move them, which flippersAt reads.
import { FLIPPER_STROKE } from "./flippers";
import type { HostModule } from "./host";
import { laterUs, nowUs, spanUs, type FeedModule, type LoggedEvent } from "./feed";
import type { LightsModule } from "./lights";
import { isDriverEvent, RUN_FORMAT, RUN_VERSION, settingsText, type BallPlace, type BallSample, type Recording, type RunEvent, type RunSetup, type VirtualFeature, type VirtualRecord } from "./recording";

export type RunModule = LightsModule & HostModule & FeedModule;

// the paces a run plays at, as a share of real time
export const SPEEDS = [0.25, 0.5, 1, 2, 4] as const;
// the longest stretch of simulated time a fast run takes in one go, so the module's log of the host's
// events, which keeps 4096 between two reads, loses none
export const CHUNK_MS = 500;
// how long a fresh module may take to start a game, the boot film included
export const GAME_WITHIN_MS = 120_000;
// the time between two samples of the ball track, µs: 60 samples a second
export const TRACK_PERIOD_US = 16_667;
// the ball track's places round to a hundredth of a millimeter and a thousandth of a radian
const TRACK_MM = 100;
const TRACK_RAD = 1000;

// Records the host's events of one game from its start. The events of the pass that started the game
// stay out, since a playback feeds its events after that pass.
export class Recorder {
  private events: RunEvent[] = [];
  private virtual: VirtualRecord[] = [];
  private track: BallSample[] = [];
  private lastUs = 0;

  // startUs: the module's time in µs at which the game started
  constructor(
    private readonly head: { firmware: string; config: string; game: string; setup?: RunSetup; seed: number },
    readonly startUs: number,
  ) {}

  // Takes the events the module's log handed over, each at its time since the game's start.
  take(events: LoggedEvent[]): void {
    for (const e of events) {
      // an event stamped before the start, which the host took after it, plays at the start
      const span = spanUs(this.startUs, e.time);
      const at = span >= 2 ** 31 ? 0 : span;
      this.events.push({ at, type: e.type, source: e.source, payload: e.payload });
      this.lastUs = Math.max(this.lastUs, at);
    }
  }

  // Notes what the virtual mode added at the module's time nowUs.
  note(feature: VirtualFeature, value: number, atUs: number): void {
    this.virtual.push({ at: spanUs(this.startUs, atUs), feature, value });
  }

  // Samples the ball at the module's time atUs, null where no ball is on the table. A place follows
  // TRACK_PERIOD_US after the sample before it; the ball leaving the table is sampled at once.
  sample(place: BallPlace | null, atUs: number): void {
    const at = spanUs(this.startUs, atUs);
    if (at >= 2 ** 31) return;
    const last = this.track.at(-1);
    if (place === null) {
      if (last && last.x !== undefined) this.track.push({ at });
      return;
    }
    if (last && last.x !== undefined && at - last.at < TRACK_PERIOD_US) return;
    const mm = (v: number) => Math.round(v * TRACK_MM) / TRACK_MM;
    const rad = (v: number) => Math.round(v * TRACK_RAD) / TRACK_RAD;
    this.track.push({ at, x: mm(place.x), y: mm(place.y), z: mm(place.z), left: rad(place.left), right: rad(place.right) });
  }

  get count(): number {
    return this.events.length;
  }

  // Gets the run up to the module's time endUs.
  finish(endUs: number): Recording {
    const lengthUs = Math.max(this.lastUs, spanUs(this.startUs, endUs));
    const run: Recording = { format: RUN_FORMAT, version: RUN_VERSION, ...this.head, lengthUs, events: [...this.events], virtual: [...this.virtual] };
    if (this.track.length) run.ball = [...this.track];
    return run;
  }
}

// Runs a module for ms of simulated time in stretches of at most CHUNK_MS, handing each stretch's
// events of the host's log to read.
export function runFast(m: RunModule, ms: number, read?: (events: LoggedEvent[]) => void): void {
  for (let left = ms; left > 0; ) {
    const n = Math.min(left, CHUNK_MS);
    m.step(n);
    left -= n;
    const log = m.dispatched();
    read?.(log.events);
  }
}

// the stages of the host's screens in which a game runs; a run starts in the pass that enters one
export const GAME_STAGES = new Set(["launching", "playing"]);

// Runs a fresh instance pass by pass until its host starts a game, starting the game given where
// the game choice shows, with its draws from the seed given and the setup given in its settings file.
// Gets the module's time in µs of the pass that started it, or null where no game started within
// GAME_WITHIN_MS.
export function runToGame(m: RunModule, game: string, seed: number, setup?: RunSetup): number | null {
  m.hostSeed(seed);
  if (setup) m.cardFile(`/games/${game}/settings.yml`, new TextEncoder().encode(settingsText(setup)));
  for (let t = 0; t < GAME_WITHIN_MS; ++t) {
    if (m.hostStage() === "choice") m.screenPlay(game);
    m.step(1);
    if (GAME_STAGES.has(m.hostStage())) return nowUs(m);
  }
  return null;
}

// Feeds a run's events into a module whose host started the run's game in the pass at the module's
// time startUs, each at its time after that start. Gets false where the host started another game.
export function startPlayback(m: RunModule, run: Recording, startUs: number): boolean {
  if (m.hostGame() !== run.game) return false;
  // the feed publishes by time, so an event stamped before the one the host took ahead of it goes in at
  // that one's time and keeps the host's order
  let at = 0;
  for (const e of run.events.filter(isDriverEvent)) {
    at = Math.max(at, e.at);
    m.feedEvent(e.type, e.source, e.payload, laterUs(startUs, at));
  }
  // the log of the passes so far is the boot's, which the run does not hold
  m.dispatched();
  return true;
}

// Gets the virtual mode's sum of a feature's values up to a time in µs since the game started.
export function virtualSum(run: Pick<Recording, "virtual">, feature: VirtualFeature, atUs: number): number {
  let sum = 0;
  for (const v of run.virtual) if (v.feature === feature && v.at <= atUs) sum += v.value;
  return sum;
}

// Gets where a run's ball track has the ball at a time in µs since the game started: the place of the
// last sample at or before that time. Gets null for a run without a track, before its first sample and
// where the ball has left the table. A place between two samples is never made up.
export function ballAt(run: Pick<Recording, "ball">, atUs: number): BallPlace | null {
  const track = run.ball;
  if (!track?.length || track[0]!.at > atUs) return null;
  let lo = 0;
  let hi = track.length - 1;
  while (lo < hi) {
    const mid = (lo + hi + 1) >> 1;
    if (track[mid]!.at <= atUs) lo = mid;
    else hi = mid - 1;
  }
  const s = track[lo]!;
  return s.x === undefined ? null : { x: s.x, y: s.y!, z: s.z!, left: s.left!, right: s.right! };
}

// the flipper buttons' events of a run, each with its side and whether it pressed, kept per list of
// entries, so a run read at every frame looks them up once
const presses = new WeakMap<Recording["events"], { at: number; side: "left" | "right"; down: boolean }[]>();

// Gets how far each bat stands turned at a time in µs since the game started, from the run's flipper
// buttons, in the ball track's terms: rad, the left bat negative. A bat rises while its button is held
// and falls once it is let go, at the pace of the ball's physics.
export function flippersAt(run: Pick<Recording, "events">, atUs: number): { left: number; right: number } {
  let list = presses.get(run.events);
  if (!list) {
    list = [];
    for (const e of run.events) {
      if (isDriverEvent(e) && e.type === "flipperButton" && e.source <= 1) list.push({ at: e.at, side: e.source === 0 ? "left" : "right", down: e.payload !== 0 });
    }
    presses.set(run.events, list);
  }
  const up = { left: 0, right: 0 };
  const held = { left: false, right: false };
  let t = 0;
  const advance = (to: number) => {
    const s = Math.max(0, to - t) / 1e6;
    for (const side of ["left", "right"] as const) {
      up[side] = held[side] ? Math.min(1, up[side] + s / FLIPPER_STROKE.up) : Math.max(0, up[side] - s / FLIPPER_STROKE.down);
    }
    t = Math.max(t, to);
  };
  for (const p of list) {
    if (p.at > atUs) break;
    advance(p.at);
    held[p.side] = p.down;
  }
  advance(atUs);
  return { left: up.left === 0 ? 0 : -up.left * FLIPPER_STROKE.angle, right: up.right * FLIPPER_STROKE.angle };
}
