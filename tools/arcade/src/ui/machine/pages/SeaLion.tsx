// The Machine view's Sea lion page: the sea lion on the playfield turning with its rod inside a
// compass, the sensor's figures beside it, and the angle's curve while the page shows.
import { SeaLionCut } from "../station/device-cuts";
import { Bulb, Card, Curve, Figure, Press, StationFrame, useTrail } from "../station/Frame";
import { live, num, press, text, value } from "../station/session";

const FULL_TURN = 360;
const CURVE_MS = 10000;
const GAIN_MAX = 128; // the rotary sensor's highest gain step

export default function SeaLion() {
  const on = live("sea-lion");
  // the angle counted on over whole turns, so the curve runs on past a full turn
  const trail = useTrail(on ? num("turns") * FULL_TURN + num("degrees") : null, 400);
  const degrees = value("degrees");
  const agc = value("agc");
  const magnet = text("magnet");
  return (
    <StationFrame device="sea-lion" title="Sea lion">
      <Card title="Rod" class="station-dial-card">
        <SeaLionCut tenths={on ? value("needle") : null} />
        <span class="station-dial-angle" data-value="degrees">
          {degrees === null ? "–" : `${degrees}°`}
        </span>
        <Press label="ZERO" onPress={() => press("zero")} />
      </Card>
      <Card title="Sensor">
        <div class="station-figures">
          <Figure label="Turns" value={value("turns")} name="turns" />
          <Figure label="Steps" value={value("steps")} name="steps" />
          <Figure label="Turning" value={text("direction")} />
          <div class="station-figure">
            <span class="station-figure-label">Magnet</span>
            <span class="station-figure-value small">
              <Bulb light={magnet} /> {!magnet ? "–" : num("weak") ? "too weak" : num("strong") ? "too strong" : "in range"}
            </span>
          </div>
        </div>
        <div class="station-meter" data-value="agc">
          <span class="station-figure-label">Gain</span>
          <div class="station-meter-bar">
            <div style={{ width: `${agc ?? 0}%` }} />
          </div>
          <span>{agc === null ? "–" : `${agc} %, step ${num("gain")} of ${GAIN_MAX}`}</span>
        </div>
      </Card>
      <Card title="Angle" wide>
        <Curve points={trail} spanMs={CURVE_MS} label="Degrees" />
      </Card>
    </StationFrame>
  );
}
