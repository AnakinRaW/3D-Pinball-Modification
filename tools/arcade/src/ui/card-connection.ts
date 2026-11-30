// The connection to the firmware's card service that the Card view's panes share, its status line,
// and the firmware's config check.
import { signal } from "@preact/signals";
import { connectTeensy, type Connection } from "../link/web-serial";
import { loadConfigCheck, type ConfigCheckModule } from "../sim/config-check";

export type Status =
  | { kind: "off" }
  | { kind: "busy"; text: string }
  | { kind: "ready"; text: string }
  | { kind: "failed"; text: string };

export const connection = signal<Connection | null>(null);
export const status = signal<Status>({ kind: "off" });
export const checker = signal<ConfigCheckModule | null>(null);
// counts up with every finished command, so a pane reads the card again after a change
export const cardChanged = signal(0);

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

export async function connect(): Promise<void> {
  status.value = { kind: "busy", text: "Connecting…" };
  try {
    const c = await connectTeensy();
    if (!c) {
      status.value = { kind: "off" };
      return;
    }
    connection.value = c;
    status.value = { kind: "ready", text: "Card ready" };
    cardChanged.value++;
  } catch (e) {
    status.value = { kind: "failed", text: (e as Error).message };
  }
}

// Restarts the machine, so it reads the new files, and ends the connection, which the restart cuts.
export async function restartMachine(): Promise<void> {
  const c = connection.value;
  if (!c || busy()) return;
  try {
    await c.link.restart();
    connection.value = null;
    status.value = { kind: "ready", text: "The machine restarts" };
    await c.close();
  } catch (e) {
    status.value = { kind: "failed", text: (e as Error).message };
  }
}

export async function disconnect(): Promise<void> {
  const c = connection.value;
  connection.value = null;
  status.value = { kind: "off" };
  await c?.close();
}
