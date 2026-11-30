// The Card view: the Teensy's memory card reached over USB through the firmware's card service,
// as files, as the machine config in an editor that the firmware's YAML tree checks, or as the
// machine's log.
import { signal } from "@preact/signals";
import { useEffect } from "preact/hooks";
import { webSerialAvailable } from "../link/web-serial";
import { connect, connection, disconnect, loadChecker, restartMachine, status } from "./card-connection";
import { CardConfig } from "./CardConfig";
import { CardFiles } from "./CardFiles";
import { CardLog } from "./CardLog";

type Pane = "files" | "config" | "log";
const PANES: { value: Pane; label: string }[] = [
  { value: "files", label: "Files" },
  { value: "config", label: "Config" },
  { value: "log", label: "Log" },
];
const pane = signal<Pane>("files");

export function CardView() {
  useEffect(loadChecker, []);
  const c = connection.value;
  const s = status.value;
  const working = s.kind === "busy";
  return (
    <main class="card-view">
      <section class="list card-panel">
        <h2>Teensy</h2>
        {!webSerialAvailable() ? (
          <p class="muted">Needs Chrome or Edge</p>
        ) : (
          <div class="actions">
            {c ? (
              <>
                <button data-action="disconnect" disabled={working} onClick={() => void disconnect()}>
                  Disconnect
                </button>
                <button data-action="restart" disabled={working} onClick={() => void restartMachine()}>
                  Restart
                </button>
              </>
            ) : (
              <button class="primary" data-action="connect" disabled={working} onClick={() => void connect()}>
                Connect…
              </button>
            )}
          </div>
        )}
        <p class={`card-status ${s.kind}`} data-status={s.kind}>
          {s.kind === "off" ? "Not connected" : s.text}
        </p>
        <nav class="seg card-panes">
          {PANES.map((p) => (
            <button key={p.value} class={pane.value === p.value ? "on" : ""} data-pane-tab={p.value} onClick={() => (pane.value = p.value)}>
              {p.label}
            </button>
          ))}
        </nav>
      </section>
      {pane.value === "files" ? <CardFiles /> : pane.value === "config" ? <CardConfig /> : <CardLog />}
    </main>
  );
}
