// The Machine view's Drain beam page: the drain on the playfield with the beam across it and the
// ball in it while something breaks it, the balls counted and timed while the page shows, and each
// pass on a timeline.
import { DrainCut } from "../station/device-cuts";
import { Card, Curve, Figure, StationFrame, useTrail } from "../station/Frame";
import { live, num } from "../station/session";

const TIMELINE_MS = 30000;

export default function DrainBeam() {
  const on = live("drain-beam");
  const ball = num("ball") === 1;
  const trail = useTrail(on ? (ball ? 1 : 0) : null, 400);
  // a pass is a break of the beam, the step from clear to broken
  const breaks = trail.filter((p) => p.v === 1);
  const last = breaks[breaks.length - 1];
  const state = !on ? "off" : ball ? "broken" : "clear";
  return (
    <StationFrame device="drain-beam" title="Drain beam">
      <Card title="Beam" wide>
        <DrainCut state={state} />
        <p class={`station-state ${state}`} data-value="beam">
          {state === "off" ? "–" : ball ? "Ball in the beam" : "Beam clear"}
        </p>
      </Card>
      <Card title="Since the page opened">
        <div class="station-figures">
          <Figure label="Balls" value={on ? breaks.length : null} name="passes" />
          <Figure label="Last ball" value={last ? new Date(last.t).toLocaleTimeString() : on ? "none yet" : null} name="last" />
        </div>
      </Card>
      <Card title="Beam broken">
        <Curve points={trail} spanMs={TIMELINE_MS} label="Broken" steps />
      </Card>
    </StationFrame>
  );
}
