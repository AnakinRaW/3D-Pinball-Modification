// The timed event feed of the WebAssembly module, as firmware/sim/host-simulator.cpp binds it: driver
// events go in with the time their driver stamped, and the pass that reaches that time publishes
// them. The module logs every driver event the host takes, fed or made by the module's touch driver,
// so a run reads back exactly what the game saw.

// the driver event types by the names the module takes, in the order of core/event-queue.h
export const DRIVER_EVENT_TYPES = [
  "deviceFailed",
  "deviceRecovered",
  "touchDown",
  "touchMoved",
  "touchHeld",
  "touchUp",
  "soundEnded",
  "ballDrained",
  "toggleSwitched",
  "rotorMoved",
  "rotorStopped",
  "solenoidHit",
  "contactClosed",
  "flipperButton",
  "ballDetected",
  "ballReleased",
] as const;
export type DriverEventType = (typeof DRIVER_EVENT_TYPES)[number];

// a driver event as the host took it: the time in µs of the module's clock, which wraps at 2^32
export interface LoggedEvent {
  time: number;
  type: DriverEventType;
  source: number;
  payload: number;
}

export interface FeedModule {
  // feeds an event with its driver's time in µs of the module's clock; false for an unknown type
  feedEvent(type: DriverEventType, source: number, payload: number, timeUs: number): boolean;
  feedPending(): number; // the fed events still waiting for their time
  // the events the host took since the last call, oldest first, and how many the full log dropped
  dispatched(): { events: LoggedEvent[]; lost: number };
  contactsArmed(): boolean; // a ball on a bumper's contact fires its coil
  firmwareVersion(): string; // such as "0.1.0 release f1ac42a"
  hostSeed(seed: number): void; // the seed the game started next draws from
  hostGame(): string; // the id of the game the host started last, "" before the first
  hostSetup(): string; // that game's setup as JSON, as a replay's header names it, "" before the first
}

export const US_PER_MS = 1000;
const WRAP = 2 ** 32;

// Gets the module's time in µs, which its clock counts in whole milliseconds.
export const nowUs = (m: { nowMs(): number }) => (m.nowMs() * US_PER_MS) % WRAP;

// Gets the span in µs from a to b on the module's clock, across its wrap.
export const spanUs = (a: number, b: number) => (((b - a) % WRAP) + WRAP) % WRAP;

// Gets the module's time in µs a span after a, across its wrap.
export const laterUs = (a: number, span: number) => (((a + span) % WRAP) + WRAP) % WRAP;
