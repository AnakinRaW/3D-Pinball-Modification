// The Teensy's port that the link pill and the Machine view's pages share, the connection to the
// firmware's card service on it, what the link is in one word, the lines of the program that runs,
// the status line, and the firmware's config check.
import { computed, signal } from "@preact/signals";
import type { ResourceCheck } from "../../link/card-link";
import type { PortLine } from "../../link/port-lines";
import { RelayClient, type HotChannel } from "../../link/relay";
import { openPort, openTeensy, TEENSY_VID, type Connection, type SerialPortLike, type TeensyPort } from "../../link/web-serial";
import { loadConfigCheck, type ConfigCheckModule } from "../../sim/config-check";

export type Status =
  | { kind: "off" }
  | { kind: "busy"; text: string }
  | { kind: "ready"; text: string }
  | { kind: "failed"; text: string };

// the open port, whatever program runs
export const port = signal<TeensyPort | null>(null);
// the card service on the port, once it answered
export const connection = signal<Connection | null>(null);
// the version and build of the pinball firmware the card service greeted with, such as "0.1.0 debug"
export const firmware = signal("");
// the firmware's last check of its resources on the card, null before the first on this card
export const resourceChecks = signal<ResourceCheck[] | null>(null);
// the resources the last check found missing or outdated
export const staleResources = () => (resourceChecks.value ?? []).filter((c) => c.state !== "OK");
export const status = signal<Status>({ kind: "off" });
export const checker = signal<ConfigCheckModule | null>(null);
// counts up with every finished command, so a pane reads the card again after a change
export const cardChanged = signal(0);

// What the link is, as the pill shows it and as a page of the Machine view asks for it:
// - off: no port open
// - connecting: a port opens, or the card service is asked
// - firmware: the pinball firmware answers, so every page works
// - other: a program without the card service, such as a bench program or the test image
// - away: the Teensy went away after a restart, a new flash or a pulled cable, and is expected back
// - lent: a tool such as an upload holds the port and returns it through the relay
export type LinkState = "off" | "connecting" | "firmware" | "other" | "away" | "lent";

export const linkState = computed<LinkState>(() => {
  if (released.value !== null) return "lent";
  if (connection.value) return "firmware";
  if (status.value.kind === "busy") return "connecting";
  if (port.value) return "other";
  if (waiting.value) return "away";
  return "off";
});

// The card service answers at once, so a program that stays silent this long has none.
export const HELLO_TIMEOUT_MS = 3000;
// the lines the Lines pane holds, the oldest going first
export const SHOWN_LINES = 1000;
// the lines wait this long before the pane draws them, so a fast program costs few redraws
const DRAW_MS = 100;

// A line of the Lines pane, numbered so a row keeps its key while older lines go.
export interface ShownLine extends PortLine {
  n: number;
}

// The lines that crossed the port, for the Lines pane. `linesVersion` counts up when lines came.
export const portLines: ShownLine[] = [];
export const linesVersion = signal(0);
let drawTimer: ReturnType<typeof setTimeout> | null = null;
let lineNumber = 0;

// whether the program on the port prints the live lines of ir-view, which unlock the Ball sensors
// page while another program runs; nothing recognizes them yet, so it stays false
export const irLinesSeen = signal(false);

let relay: RelayClient | null = null;

// What watches the program's lines as they come, such as a device's page of the operator test.
const lineWatchers = new Set<(line: PortLine) => void>();

// Hands every line from the Teensy to `watcher` until the returned function is called.
export function watchLines(watcher: (line: PortLine) => void): () => void {
  lineWatchers.add(watcher);
  return () => lineWatchers.delete(watcher);
}

export function addLine(line: PortLine) {
  if (line.dir === "in") lineWatchers.forEach((w) => w(line));
  portLines.push({ ...line, n: ++lineNumber });
  if (portLines.length > SHOWN_LINES + 100) portLines.splice(0, portLines.length - SHOWN_LINES);
  relay?.line(line);
  drawTimer ??= setTimeout(() => {
    drawTimer = null;
    linesVersion.value++;
  }, DRAW_MS);
}

export function clearLines() {
  portLines.length = 0;
  linesVersion.value++;
}

// Hands the port's lines to the dev server's relay, where a dev server runs.
export function startRelay(hot: HotChannel | undefined) {
  if (!hot || relay) return;
  relay = new RelayClient(hot, {
    send: (text) => port.value?.send(text) ?? null,
    release: (by) => (port.value ? releasePort(by) : null),
    takeBack: () => (released.value !== null ? takeBackPort() : null),
    state: () => ({ open: !!port.value, card: !!connection.value, released: released.value !== null }),
  });
}

export function stopRelay() {
  relay?.stop();
  relay = null;
}

let checkerLoading = false;

// Loads the firmware's config check once, where "npm run wasm" has built it.
export function loadChecker() {
  if (checkerLoading) return;
  checkerLoading = true;
  void loadConfigCheck().then((m) => (checker.value = m));
}

// Tells whether the firmware would read no setting of a config.
export const configBroken = (text: string): boolean =>
  checker.value?.checkConfig(text).some((p) => p.broken) ?? false;

export const busy = () => status.value.kind === "busy";

// What a pane of the card shows in place of the card.
export const noCard = (): string => (port.value ? "The program on the Teensy has no card service" : "Not connected");

// Runs one piece of work on the card at a time, with its status line.
export async function run(text: string, work: (c: Connection) => Promise<string>): Promise<void> {
  const c = connection.value;
  if (!c || busy()) return;
  status.value = { kind: "busy", text };
  try {
    status.value = { kind: "ready", text: await work(c) };
  } catch (e) {
    status.value = { kind: "failed", text: (e as Error).message };
  }
  cardChanged.value++;
}

export function progress(text: string) {
  status.value = { kind: "busy", text };
}

// Whether the port opens again when a Teensy comes back: from a connection made with Connect until
// Disconnect. `waiting` tells the panel that the Teensy is gone and expected back.
let rejoin = false;
export const waiting = signal(false);
// the tool the port is handed to, which returns it through the relay
export const released = signal<string | null>(null);
let rejoining = false;
const watched = new WeakSet<object>();
let serialApi: SerialEvents | null = null;
// A Teensy that just came back may refuse the first open, so the open is tried this often, this far
// apart.
export const REOPEN_TRIES = 5;
export const REOPEN_PAUSE_MS = 500;

// The browser's Web Serial, as far as the reconnection listens to it.
export interface SerialEvents {
  addEventListener(type: "connect", listener: (event: Event) => void): void;
  getPorts(): Promise<SerialPortLike[]>;
}

// Takes an opened port and asks for the card service on it. A program without one keeps the port,
// and the Lines pane shows what it sends.
export async function attach(p: TeensyPort, helloTimeoutMs = HELLO_TIMEOUT_MS): Promise<void> {
  port.value = p;
  waiting.value = false;
  released.value = null;
  relay?.stateChanged();
  void p.closed.then(() => {
    if (port.value !== p) return;
    port.value = null;
    connection.value = null;
    waiting.value = rejoin;
    status.value = { kind: "failed", text: rejoin ? "The Teensy went away. It connects again when it returns" : "The Teensy went away" };
    relay?.stateChanged();
  });
  await askCard(p, helloTimeoutMs);
}

// Greets the card service. A firmware that is still starting answers after the greeting gave up,
// and that late answer joins the card then.
async function askCard(p: TeensyPort, helloTimeoutMs: number): Promise<void> {
  p.onHelloReady = null;
  status.value = { kind: "busy", text: "Asking for the card service…" };
  try {
    const version = await p.link.hello(helloTimeoutMs);
    if (port.value !== p) return;
    firmware.value = version;
    resourceChecks.value = null;
    connection.value = { link: p.link, close: p.close };
    status.value = { kind: "ready", text: "Card ready" };
    cardChanged.value++;
  } catch (e) {
    if (port.value !== p) return;
    status.value = { kind: "ready", text: `Connected without the card service: ${(e as Error).message}` };
    p.onHelloReady = () => void askCard(p, helloTimeoutMs);
  }
  relay?.stateChanged();
}

// Opens a Teensy that came back after it went away, as after a restart or a new flash.
export async function rejoinPort(serialPort: SerialPortLike, helloTimeoutMs = HELLO_TIMEOUT_MS): Promise<void> {
  if (!rejoin || port.value || rejoining || released.value !== null) return;
  if (serialPort.getInfo().usbVendorId !== TEENSY_VID) return;
  rejoining = true;
  status.value = { kind: "busy", text: "The Teensy is back, connecting…" };
  try {
    for (let i = 1; ; i++) {
      try {
        await attach(await openPort(serialPort, addLine), helloTimeoutMs);
        return;
      } catch (e) {
        if (i >= REOPEN_TRIES || !rejoin) {
          status.value = { kind: "failed", text: (e as Error).message };
          return;
        }
        await new Promise((r) => setTimeout(r, REOPEN_PAUSE_MS));
      }
    }
  } finally {
    rejoining = false;
  }
}

// Closes the port for a tool, such as an upload, and keeps it closed until the tool returns it.
// A Teensy that comes back meanwhile stays with the tool.
export async function releasePort(by: string): Promise<void> {
  const p = port.value;
  if (!p) return;
  released.value = by;
  waiting.value = false;
  port.value = null;
  connection.value = null;
  status.value = { kind: "ready", text: `The port is with ${by}` };
  relay?.stateChanged();
  await p.close();
}

// Opens the port again once the tool is done with it. A Teensy that is not back yet is opened when
// it returns.
export async function takeBackPort(): Promise<void> {
  if (released.value === null) return;
  released.value = null;
  waiting.value = true;
  status.value = { kind: "ready", text: "Waiting for the Teensy to return" };
  relay?.stateChanged();
  const ports = (await serialApi?.getPorts()) ?? [];
  const teensy = ports.find((sp) => sp.getInfo().usbVendorId === TEENSY_VID);
  if (teensy) void rejoinPort(teensy);
}

// Listens for a Teensy that comes back. The browser announces a port it has allowed before.
export function watchSerial(serial: SerialEvents) {
  if (watched.has(serial)) return;
  watched.add(serial);
  serialApi = serial;
  serial.addEventListener("connect", (event) => void rejoinPort(event.target as unknown as SerialPortLike));
}

export async function connect(): Promise<void> {
  status.value = { kind: "busy", text: "Connecting…" };
  try {
    const p = await openTeensy(addLine);
    if (!p) {
      status.value = waiting.value ? { kind: "ready", text: "Waiting for the Teensy to return" } : { kind: "off" };
      return;
    }
    rejoin = true;
    watchSerial(navigator.serial);
    await attach(p);
  } catch (e) {
    status.value = { kind: "failed", text: (e as Error).message };
  }
}

// Sends a line to the program on the Teensy.
export async function sendLine(text: string): Promise<void> {
  const p = port.value;
  if (!p) return;
  try {
    await p.send(text);
  } catch (e) {
    status.value = { kind: "failed", text: (e as Error).message };
  }
}

// Restarts the machine, so it reads the new files, and ends the connection, which the restart cuts.
export async function restartMachine(): Promise<void> {
  const c = connection.value;
  const p = port.value;
  if (!c || busy()) return;
  try {
    await c.link.restart();
    port.value = null;
    connection.value = null;
    waiting.value = rejoin;
    status.value = { kind: "ready", text: rejoin ? "The machine restarts and connects again when it returns" : "The machine restarts" };
    relay?.stateChanged();
    await (p ?? c).close();
  } catch (e) {
    status.value = { kind: "failed", text: (e as Error).message };
  }
}

export async function disconnect(): Promise<void> {
  const c = connection.value;
  const p = port.value;
  rejoin = false;
  waiting.value = false;
  released.value = null;
  port.value = null;
  connection.value = null;
  status.value = { kind: "off" };
  relay?.stateChanged();
  await (p ?? c)?.close();
}
