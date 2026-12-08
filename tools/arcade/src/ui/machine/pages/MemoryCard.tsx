// The Machine view's Memory card page: a test file written, read back and compared, the last result
// large with every result while the page showed, and the log's lost lines.
import { Card, Figure, Press, StationFrame, useTrail } from "../station/Frame";
import { live, press, text, value } from "../station/session";

export default function MemoryCard() {
  const on = live("card");
  const result = text("result");
  const results = useTrail(on && result ? result : null, 50);
  return (
    <StationFrame device="card" title="Memory card">
      <Card title="Card test">
        <Press class="station-big" label="Test the card" onPress={() => press("write")} />
        <Figure label="Last test" value={result} name="result" />
      </Card>
      <Card title="Log">
        <Figure label="Lost log lines" value={value("lost")} name="lost" />
      </Card>
      <Card title="Results while the page showed" wide>
        <ol class="station-log" data-log="results">
          {results.length === 0 && <li class="empty">–</li>}
          {results.map((r) => (
            <li key={r.t}>
              <time>{new Date(r.t).toLocaleTimeString()}</time> {r.v}
            </li>
          ))}
        </ol>
      </Card>
    </StationFrame>
  );
}
