// The Machine view's Devices page: a tile for every tile of the machine's warning lights with its
// light and the device's live values as gauges, read only. A click on a tile opens the device's page. The values come from the firmware's status lines, which run
// beside a game and beside the operator test.
import { TILES } from "../../../link/status-lines";
import { open } from "../Machine";
import { Bulb, useTrail } from "../station/Frame";
import { hornDegrees } from "../station/ServoDrawing";
import { status, statusValue, useStatus } from "../status";
import { Arc, Coils, Reading, Ring, Sensors, Steps, Switch } from "./Devices/gauges";

// the page each tile opens, by the tile's place; a tile without a page opens nothing
const PAGES: (string | null)[] = [
  "test-sea-lion",
  "test-drain-beam",
  "test-solenoids",
  "ball-sensors",
  null,
  "test-separator",
  "test-lights",
  null,
  "test-card",
  "test-toggle",
  null,
];
const COILS = ["1", "2", "3", "Scoop"]; // the coils in the solenoid driver's order
const IR_PREFIX = "ir."; // a ball sensor's state in the status line, by its channel
const IR_BALL = 1;
const SENSES = 3; // the coils with a contact, the bumpers
const TENTHS_PER_TURN = 3600; // the status line gives the sea lion's angle in tenths of a degree
const PERCENT = 100;
const TRAIL_MS = 60_000; // the span the drain beam's line shows
const TRAIL_MOST = 200; // the changes of the beam kept for it
const WORDS: Record<string, string> = { works: "Works", warning: "Warning", failed: "Failed", unconfirmed: "Not confirmed" };

// the light word of a tile, as the warning lights show it
function word(light: string | undefined): string {
  const n = Number(light ?? NaN);
  return Number.isNaN(n) ? "–" : (WORDS[["lit", "unlit", "works", "warning", "failed", "unconfirmed"][n] ?? ""] ?? "–");
}

const flag = (name: string): boolean | null => {
  const v = statusValue(name);
  return v === null ? null : v === 1;
};

// The live gauges and figures of a tile, by the tile's place.
function Live({ tile }: { tile: number }) {
  switch (tile) {
    case 0: {
      const angle = statusValue("angle");
      return (
        <Ring turn={angle === null ? null : angle / TENTHS_PER_TURN} name="angle">
          <Reading value={angle === null ? "–" : String(Math.round(angle / 10))} unit="°" under={angle === null ? "" : `turn ${statusValue("turns")}`} />
        </Ring>
      );
    }
    case 1: {
      const beam = flag("beam");
      return <Beam beam={beam} />;
    }
    case 2: {
      const armed = flag("armed");
      return (
        <div class="gauge-stack">
          <Coils
            labels={COILS}
            touched={COILS.map((_, c) => (c < SENSES ? flag(`ball.${c}`) : null))}
            pulls={COILS.map((_, c) => statusValue(`pulls.${c}`))}
            name="coils"
          />
          <p class={`gauge-badge${armed ? " on" : ""}`} data-value="armed">
            {armed === null ? "–" : armed ? "Armed" : "Disarmed"}
          </p>
        </div>
      );
    }
    case 3: {
      // the status line names the sensors in the read order
      const sensors = Object.entries(status.value ?? {})
        .filter(([key]) => key.startsWith(IR_PREFIX))
        .map(([key, v]) => ({ channel: Number(key.slice(IR_PREFIX.length)), state: Number(v) }));
      const balls = sensors.filter((s) => s.state === IR_BALL).length;
      return (
        <div class="gauge-stack">
          <Sensors sensors={sensors} name="sensors" />
          <p class={`gauge-badge${balls ? " on" : ""}`} data-value="balls-on">
            {status.value ? `${balls} ball${balls === 1 ? "" : "s"} on a sensor` : "–"}
          </p>
        </div>
      );
    }
    case 5: {
      const atEnd = flag("servo");
      const start = statusValue("servo_start");
      const end = statusValue("servo_end");
      const horn = hornDegrees(atEnd, start, end);
      return (
        <Arc value={horn} max={start !== null && end !== null ? end - start : 0} name="servo">
          <Reading value={horn === null ? "–" : String(horn)} unit="°" under={atEnd === null ? "" : atEnd ? "at the end" : "at the start"} />
        </Arc>
      );
    }
    case 6:
      return (
        <div class="gauge-pair">
          {(["playfield", "ambient"] as const).map((name) => {
            const v = statusValue(name);
            return (
              <Arc key={name} value={v} max={PERCENT} name={name}>
                <Reading value={v === null ? "–" : String(v)} unit="%" under={name} />
              </Arc>
            );
          })}
        </div>
      );
    case 8: {
      const lost = statusValue("lost");
      return (
        <p class="device-big" data-value="lost">
          {lost === null ? "–" : lost}
          <small>log lines lost</small>
        </p>
      );
    }
    case 9:
      return <Switch position={statusValue("toggle")} name="toggle" />;
    default:
      return null;
  }
}

// The drain beam's state and its breaks over the last minute.
function Beam({ beam }: { beam: boolean | null }) {
  const trail = useTrail(beam === null ? null : beam ? 1 : 0, TRAIL_MOST);
  return (
    <div class="gauge-stack">
      <p class={`gauge-badge${beam ? " on" : ""}`} data-value="beam">
        {beam === null ? "–" : beam ? "Ball in the beam" : "Clear"}
      </p>
      <Steps points={trail} spanMs={TRAIL_MS} name="beam" />
    </div>
  );
}

export default function Devices() {
  useStatus();
  const s = status.value;
  // a ball is a break of the beam while the page shows
  const beam = useTrail(statusValue("beam"), 200);
  const balls = beam.filter((p) => p.v === 1).length;
  return (
    <section class="machine-page devices">
      <header class="station-head">
        <h2>Devices</h2>
        <span class={`station-chip ${s ? "live" : "off"}`}>{s ? "Live" : "No machine"}</span>
        {s?.testing === "1" && <span class="station-chip waiting">The operator test runs</span>}
        <span class="device-balls" data-value="balls">
          {s ? `${balls} ball${balls === 1 ? "" : "s"} drained since the page opened` : ""}
        </span>
      </header>
      <div class="devices-grid">
        {TILES.map((name, i) => {
          const page = PAGES[i];
          const light = s?.[`tile.${i}`];
          const body = (
            <>
              <header>
                <span>{name}</span>
                <Bulb light={light} />
                <span class="device-word">{word(light)}</span>
              </header>
              <div class="device-live">
                <Live tile={i} />
              </div>
            </>
          );
          // a tile opens its page whatever the link, so it is no button, which a locked page disables
          return page ? (
            <div
              key={name}
              class="device-tile opens"
              data-tile={i}
              role="link"
              tabIndex={0}
              onClick={() => (open.value = page)}
              onKeyDown={(e) => e.key === "Enter" && (open.value = page)}
            >
              {body}
            </div>
          ) : (
            <div key={name} class="device-tile" data-tile={i}>
              {body}
            </div>
          );
        })}
      </div>
    </section>
  );
}
