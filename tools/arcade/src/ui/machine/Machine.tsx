// The Card view: the Teensy's memory card reached over USB through the firmware's card service,
// as files, as the machine config in an editor that the firmware's YAML tree checks, or as the
// machine's log, and the lines of whatever program runs on the Teensy.
import { signal } from "@preact/signals";
import { useEffect } from "preact/hooks";
import { webSerialAvailable } from "../link/web-serial";
import { connect, connection, disconnect, loadChecker, port, released, restartMachine, status, waiting } from "./card-connection";
import { CardConfig } from "./CardConfig";
import { CardFiles } from "./CardFiles";
import { CardLines } from "./CardLines";
import { CardLog } from "./CardLog";

type Pane = "files" | "config" | "log" | "lines";
const PANES: { value: Pane; label: string }[] = [
  { value: "files", label: "Files" },
  { value: "config", label: "Config" },
  { value: "log", label: "Log" },
  { value: "lines", label: "Lines" },
];
export const pane = signal<Pane>("files");
// whether the view itself opened the lines, for a program that showed no card service at first
let linesForProgram = false;

export function CardView() {
  useEffect(loadChecker, []);
  const c = connection.value;
  const p = port.value;
  const s = status.value;
  const working = s.kind === "busy";
  // a program without the card service shows its lines, and a card service that answers later
  // brings the files back
  useEffect(() => {
    if (p && !c && !working && pane.value !== "lines") {
      pane.value = "lines";
      linesForProgram = true;
    } else if (c && linesForProgram) {
      if (pane.value === "lines") pane.value = "files";
      linesForProgram = false;
    }
  }, [p, c, working]);
  return (
    <main class="card-view">
      <section class="list card-panel">
        <h2>Teensy</h2>
        {!webSerialAvailable() ? (
          <p class="muted">Needs Chrome or Edge</p>
        ) : (
          <div class="actions">
            {p || c || waiting.value || released.value !== null ? (
              <>
                <button data-action="disconnect" disabled={working} onClick={() => void disconnect()}>
                  Disconnect
                </button>
                <button data-action="restart" disabled={working || !c} onClick={() => void restartMachine()}>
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
      {pane.value === "files" ? (
        <CardFiles />
      ) : pane.value === "config" ? (
        <CardConfig />
      ) : pane.value === "log" ? (
        <CardLog />
      ) : (
        <CardLines />
      )}
    </main>
  );
}
