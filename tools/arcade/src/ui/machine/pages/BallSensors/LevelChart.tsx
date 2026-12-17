// The chosen ball sensor's value over the last seconds, with the levels of the start-up calibration
// across it: its clear and ball values, and the threshold and the release between them, as ir-view
// draws them.
export interface Levels {
  clear: number | null;
  ball: number | null;
  threshold: number | null;
  release: number | null;
}

const WIDTH = 600;
const HEIGHT = 180;
const EDGE = 8; // the room above the highest and below the lowest value
const LINES: { key: keyof Levels; label: string }[] = [
  { key: "ball", label: "Ball" },
  { key: "threshold", label: "Threshold" },
  { key: "release", label: "Release" },
  { key: "clear", label: "Clear" },
];

export function LevelChart({ points, spanMs, levels }: { points: { t: number; v: number }[]; spanMs: number; levels: Levels }) {
  const now = Date.now();
  const shown = points.filter((p) => p.t >= now - spanMs);
  const marks = LINES.map((l) => levels[l.key]).filter((v): v is number => v !== null);
  const all = [...shown.map((p) => p.v), ...marks];
  const low = all.length ? Math.min(...all) : 0;
  const high = all.length ? Math.max(...all) : 1;
  const x = (t: number) => ((t - (now - spanMs)) / spanMs) * WIDTH;
  const y = (v: number) => HEIGHT - EDGE - ((v - low) / (high - low || 1)) * (HEIGHT - 2 * EDGE);
  // a value holds until the next, and the last runs on to now
  const corners = shown.flatMap((p, i) => (i > 0 ? [[x(p.t), y(shown[i - 1]!.v)], [x(p.t), y(p.v)]] : [[x(p.t), y(p.v)]]));
  if (shown.length) corners.push([WIDTH, y(shown[shown.length - 1]!.v)]);
  const path = corners.map(([a, b]) => `${a!.toFixed(1)},${b!.toFixed(1)}`).join(" ");
  return (
    <figure class="station-curve ir-chart" data-curve="level">
      <svg viewBox={`0 0 ${WIDTH} ${HEIGHT}`} preserveAspectRatio="none">
        {LINES.map(({ key }) => {
          const v = levels[key];
          return v === null ? null : <line key={key} class={`ir-level ${key}`} data-level={key} x1={0} x2={WIDTH} y1={y(v)} y2={y(v)} />;
        })}
        <polyline points={path} />
      </svg>
      <figcaption>
        {LINES.map(({ key, label }) => (
          <span key={key} class={`ir-level-label ${key}`}>
            {label} {levels[key] === null ? "–" : levels[key]!.toFixed(1)}
          </span>
        ))}
        <span>last {spanMs / 1000} s</span>
      </figcaption>
    </figure>
  );
}
