// The Devices page's gauges: a ring, an arc, a step line, a row of coils and a switch, each drawn
// from its values and nothing else.
import type { ComponentChildren } from "preact";
import { useRef } from "preact/hooks";

const ARC_SHARE = 75; // the share of a full circle an arc gauge spans, in percent
const ARC_START_DEG = 135; // where an arc gauge starts, clockwise from three o'clock

const share = (v: number | null, max: number) => (v === null || max <= 0 ? 0 : Math.max(0, Math.min(1, v / max)));

// A full ring filled to a share of a turn with a dot at its end, the figure in its middle.
export function Ring({ turn, children, name }: { turn: number | null; children: ComponentChildren; name: string }) {
  const f = turn === null ? 0 : ((turn % 1) + 1) % 1;
  const a = f * 2 * Math.PI - Math.PI / 2;
  return (
    <div class={`gauge ring${turn === null ? " off" : ""}`} data-gauge={name}>
      <svg viewBox="0 0 100 100">
        <circle class="track" cx="50" cy="50" r="40" />
        <circle class="fill" cx="50" cy="50" r="40" pathLength={100} stroke-dasharray={`${f * 100} 100`} transform="rotate(-90 50 50)" />
        {turn !== null && <circle class="tip" cx={50 + 40 * Math.cos(a)} cy={50 + 40 * Math.sin(a)} r="5" />}
      </svg>
      <div class="gauge-figure">{children}</div>
    </div>
  );
}

// An arc of three quarters filled from its start to a value's share of a maximum, the figure in its middle.
export function Arc({ value, max, children, name }: { value: number | null; max: number; children: ComponentChildren; name: string }) {
  const f = share(value, max);
  return (
    <div class={`gauge arc${value === null ? " off" : ""}`} data-gauge={name}>
      <svg viewBox="0 0 100 100">
        <circle class="track" cx="50" cy="50" r="40" pathLength={100} stroke-dasharray={`${ARC_SHARE} 100`} transform={`rotate(${ARC_START_DEG} 50 50)`} />
        <circle class="fill" cx="50" cy="50" r="40" pathLength={100} stroke-dasharray={`${f * ARC_SHARE} 100`} transform={`rotate(${ARC_START_DEG} 50 50)`} />
      </svg>
      <div class="gauge-figure">{children}</div>
    </div>
  );
}

// The figure in a gauge's middle: a value in large type and a line under it.
export function Reading({ value, unit, under }: { value: string; unit?: string; under?: string }) {
  return (
    <>
      <b>
        {value}
        {unit && <small>{unit}</small>}
      </b>
      {under && <span>{under}</span>}
    </>
  );
}

// A line of 0 and 1 over the last `spanMs`, held flat from each change to the next.
export function Steps({ points, spanMs, name }: { points: { t: number; v: number }[]; spanMs: number; name: string }) {
  const width = 200;
  const height = 36;
  const now = Date.now();
  const x = (t: number) => Math.max(0, ((t - (now - spanMs)) / spanMs) * width);
  const y = (v: number) => (v ? 4 : height - 4);
  let d = "";
  points.forEach((p, i) => {
    d += i === 0 ? `M${x(p.t)} ${y(p.v)}` : `H${x(p.t)}V${y(p.v)}`;
  });
  if (points.length) d += `H${width}`;
  return (
    <svg class="gauge-steps" viewBox={`0 0 ${width} ${height}`} preserveAspectRatio="none" data-gauge={name}>
      <line class="base" x1="0" y1={height - 4} x2={width} y2={height - 4} />
      {d && <path d={d} />}
    </svg>
  );
}

// A row of coils, each lit while a ball touches its contact and flashing at every pull it starts
// while the page shows, with its count of pulls under it. A coil without a contact takes null.
export function Coils({ labels, touched, pulls, name }: { labels: string[]; touched: (boolean | null)[]; pulls: (number | null)[]; name: string }) {
  // the counts the page met, so a coil flashes only for a pull it starts while the page shows
  const met = useRef<(number | null)[] | null>(null);
  if (met.current === null && pulls.some((n) => n !== null)) met.current = [...pulls];
  return (
    <div class="gauge-coils" data-gauge={name}>
      {labels.map((label, i) => {
        const n = pulls[i] ?? null;
        const pulled = n !== null && met.current !== null && n !== met.current[i];
        return (
          <div key={label} class="gauge-coil" data-coil={i}>
            <span class={`disc${touched[i] ? " on" : ""}${n === null ? " off" : ""}`}>
              {pulled && <i key={n} class="flash" data-pulls={n} />}
              {label}
            </span>
            <small data-value={`pulls.${i}`}>{n === null ? "–" : `${n} pull${n === 1 ? "" : "s"}`}</small>
          </div>
        );
      })}
    </div>
  );
}

// A dot for every ball sensor in the read order, lit while a ball lies on it and red while it has
// failed, with its channel under it. A state is 0 for a clear track, 1 for a ball, 2 for a failure.
// A sensor with a flash count flashes once for each count it takes, as a coil does at a pull.
export function Sensors({ sensors, name }: { sensors: { channel: number; state: number; flash?: number }[]; name: string }) {
  const STATES = ["clear", "ball", "failed"];
  return (
    <div class="gauge-sensors" data-gauge={name}>
      {sensors.map(({ channel, state, flash }) => (
        <span key={channel} class={`gauge-sensor ${STATES[state] ?? "clear"}`} data-sensor={channel} data-state={STATES[state] ?? "clear"}>
          {flash !== undefined && <i key={flash} class="flash" data-hits={flash} />}
          {channel}
        </span>
      ))}
    </div>
  );
}

// A switch of two positions with the one it stands in lit.
export function Switch({ position, name }: { position: number | null; name: string }) {
  return (
    <div class={`gauge-switch${position === null ? " off" : ""}`} data-gauge={name} data-position={position ?? "none"}>
      <span class={position === 0 ? "on" : ""}>0</span>
      <span class={position === 1 ? "on" : ""}>1</span>
    </div>
  );
}
