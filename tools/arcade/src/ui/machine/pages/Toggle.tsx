// The Machine view's Toggle page: the switch drawn in its position, and the flips counted while the
// page shows, each with its time.
import { Card, Figure, StationFrame, useTrail } from "../station/Frame";
import { Lever } from "../station/Lever";
import { live, num, value } from "../station/session";

export default function Toggle() {
  const on = live("toggle");
  const positions = useTrail(on ? num("position") : null, 50);
  // the first position is where the switch stood when the page opened, each later one a flip
  const flips = positions.slice(1);
  const position = value("position");
  return (
    <StationFrame device="toggle" title="Toggle">
      <Card title="Switch" class="station-lever-card">
        <Lever position={position} />
        <Figure label="Position" value={position} name="position" />
      </Card>
      <Card title="Flips since the page opened">
        <Figure label="Flips" value={on ? flips.length : null} name="flips" />
        <ol class="station-log" data-log="flips">
          {flips.map((f) => (
            <li key={f.t}>
              <time>{new Date(f.t).toLocaleTimeString()}</time> to {f.v}
            </li>
          ))}
        </ol>
      </Card>
    </StationFrame>
  );
}
