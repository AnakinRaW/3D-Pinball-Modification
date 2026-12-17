// The Machine view's Ball sensors page: a tile for every ball sensor with its light and its value,
// the chosen sensor's value as a curve across the levels of its start-up calibration, and the
// recording of every sensor in turn. The recording measures the clear track, then the ball on each
// sensor, then sets the read order from the pairs and saves them, and the restart lets the IR driver
// read in that order. The firmware's recorder keeps every rule, so a press it refuses comes back as
// the station's note.
import { restartMachine } from "../connection";
import { Bulb, Card, Figure, Press, StationFrame, useTrail } from "../station/Frame";
import { live, num, press, text, value } from "../station/session";
import { LevelChart } from "./BallSensors/LevelChart";

const TENTHS = 10; // the station sends each level in tenths of a converter step
const TRAIL_MS = 10_000; // the span the curve shows
const TRAIL_MOST = 400; // the values kept for it
const MEASURING_CLEAR = 1; // the station's "measuring" over a clear track
const PAIR_WORDS = ["", "measured", "saved"]; // the station's "pair" of a sensor

// a level of the station in converter steps, null where it sends none
const steps = (name: string): number | null => {
  const v = value(name);
  return v === null ? null : v / TENTHS;
};

// The step of the recording that comes next: the clear track, the ball on the first sensor without
// one, or the read order once every sensor has its pair.
function nextStep(count: number): { kind: "clear" } | { kind: "ball"; place: number } | { kind: "order" } {
  if (!num("cleared")) return { kind: "clear" };
  for (let place = 0; place < count; ++place) if (!num(`pair.${place}`)) return { kind: "ball", place };
  return { kind: "order" };
}

function Record({ count }: { count: number }) {
  const measuring = num("measuring");
  const step = nextStep(count);
  const name = (place: number) => text(`name.${place}`);
  return (
    <Card title="Record all sensors" wide>
      <ol class="ir-steps">
        <li class={step.kind === "clear" ? "now" : "done"} data-step="clear">
          Clear track
        </li>
        {Array.from({ length: count }, (_, place) => (
          <li key={place} class={step.kind === "ball" && step.place === place ? "now" : num(`pair.${place}`) ? "done" : ""} data-step={`ball.${place}`}>
            Ball on {name(place)}
          </li>
        ))}
        <li class={step.kind === "order" ? "now" : ""} data-step="order">
          Read order, then restart
        </li>
      </ol>
      {measuring ? (
        <div class="station-meter" data-measuring={measuring === MEASURING_CLEAR ? "clear" : "ball"}>
          <span>{measuring === MEASURING_CLEAR ? "Clear track" : "Ball"}</span>
          <div class="station-meter-bar">
            <div style={{ width: `${num("progress")}%` }} />
          </div>
          <span>{num("progress")} %</span>
        </div>
      ) : null}
      <div class="station-actions" data-record>
        {step.kind === "clear" && <Press label="MEASURE CLEAR" disabled={measuring > 0} onPress={() => press("clear")} />}
        {step.kind === "ball" && (
          <>
            <span data-value="lay">Lay the ball on {name(step.place)}</span>
            <Press label="MEASURE BALL" disabled={measuring > 0} onPress={() => press("ball", step.place)} />
          </>
        )}
        {step.kind === "order" && (
          <>
            <Press label="SET ORDER" disabled={measuring > 0} onPress={() => press("order")} />
            <Press label="RESTART" disabled={measuring > 0} onPress={() => void restartMachine()} />
          </>
        )}
        {step.kind !== "clear" && <Press label="CLEAR AGAIN" disabled={measuring > 0} onPress={() => press("clear")} />}
      </div>
    </Card>
  );
}

export default function BallSensors() {
  const on = live("ball-sensors");
  const count = num("sensors");
  const chosen = Array.from({ length: count }, (_, place) => place).find((place) => num(`chosen.${place}`) === 1) ?? 0;
  const level = steps("level");
  const trail = useTrail(on ? level : null, TRAIL_MOST);
  return (
    <StationFrame device="ball-sensors" title="Ball sensors">
      <div class="ir-tiles">
        {Array.from({ length: count }, (_, place) => (
          <button key={place} class={`ir-tile${place === chosen ? " chosen" : ""}`} data-sensor={place} onClick={() => press("choose", place)}>
            <header>
              <span>{text(`name.${place}`)}</span>
              <Bulb light={text(`light.${place}`)} />
            </header>
            <span class="station-figure-value" data-value={`value.${place}`}>
              {value(`value.${place}`) ?? "–"}
            </span>
            <span class="ir-pair" data-pair={place}>
              {PAIR_WORDS[num(`pair.${place}`)] ?? ""}
            </span>
          </button>
        ))}
      </div>
      <Card title={on ? `${text(`name.${chosen}`)}, channel ${num("channel")}` : "Chosen sensor"} wide>
        <LevelChart
          points={trail}
          spanMs={TRAIL_MS}
          levels={{ clear: steps("clear"), ball: steps("ball"), threshold: steps("threshold"), release: steps("release") }}
        />
        <div class="station-figures">
          <Figure label="Value" value={level === null ? null : level.toFixed(1)} name="level" />
          <Figure label="Measured clear" value={steps("rec_clear")?.toFixed(1) ?? null} name="rec_clear" />
          <Figure label="Measured ball" value={steps("rec_ball")?.toFixed(1) ?? null} name="rec_ball" />
          <Figure label="Noise" value={steps("noise")?.toFixed(1) ?? null} name="noise" />
        </div>
        <div class="station-actions">
          <Press label="MEASURE BALL" disabled={num("measuring") > 0} onPress={() => press("ball", chosen)} />
          <Press label="SAVE" disabled={num("measuring") > 0} onPress={() => press("save", chosen)} />
        </div>
      </Card>
      <Record count={count} />
    </StationFrame>
  );
}
