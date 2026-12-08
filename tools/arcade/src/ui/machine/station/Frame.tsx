// The frame of a device's page: its name with the device's light and whether the machine answers,
// its failure, why the last press did nothing, and the cards of the device below. Parts the pages
// share sit here.
import type { ComponentChildren } from "preact";
import { useRef } from "preact/hooks";
import { lightOf } from "../../../link/test-lines";
import { port } from "../connection";
import { live, station, text, useStation } from "./session";

export function StationFrame({ device, title, children }: { device: string; title: string; children: ComponentChildren }) {
  useStation(device);
  const s = station.value;
  const fault = text("fault");
  const note = text("note");
  const state = !port.value ? "off" : live(device) ? "live" : s.device === device && s.waiting && !s.failed ? "waiting" : "off";
  return (
    <section class="machine-page station" data-page={`test-${device}`}>
      <header class="station-head">
        <Bulb light={text("state")} />
        <h2>{title}</h2>
        <span class={`station-chip ${state}`} data-waiting={state === "waiting" ? "" : undefined}>
          {state === "live" ? "Live" : state === "waiting" ? "Waiting for the machine" : "No machine"}
        </span>
      </header>
      {s.failed && (
        <p class="station-failed" data-failed>
          {s.failed}
        </p>
      )}
      {fault && (
        <p class="station-fault" data-fault>
          {fault}
        </p>
      )}
      {note && (
        <p class="station-note" data-note>
          {note}
        </p>
      )}
      <div class="station-grid">{children}</div>
    </section>
  );
}

// A card of the page, titled. A wide card takes the whole row.
export function Card({ title, wide, children, class: cls }: { title: string; wide?: boolean; children: ComponentChildren; class?: string }) {
  return (
    <div class={`station-card${wide ? " wide" : ""}${cls ? ` ${cls}` : ""}`}>
      <h3>{title}</h3>
      {children}
    </div>
  );
}

// A figure of the device, large, with its unit. "–" stands while the machine sends no value.
export function Figure({ label, value, unit, name }: { label: string; value: string | number | null; unit?: string; name?: string }) {
  const shown = value === null || value === "" ? "–" : value;
  return (
    <div class="station-figure">
      <span class="station-figure-label">{label}</span>
      <span class="station-figure-value" data-value={name}>
        {shown}
        {unit && value !== null && value !== "" ? <small>{unit}</small> : null}
      </span>
    </div>
  );
}

// A light of the station, in the colors of the display's bulbs.
export function Bulb({ light }: { light: string | undefined }) {
  const l = lightOf(light);
  return <span class={`station-bulb ${l}`} data-light={l} aria-label={l} />;
}

// A button that presses an action of the station.
export function Press({ label, onPress, disabled, class: cls }: { label: string; onPress: () => void; disabled?: boolean; class?: string }) {
  return (
    <button class={cls} data-press={label} disabled={disabled || station.value.waiting} onClick={onPress}>
      {label}
    </button>
  );
}

// A setting's value between its minus and its plus.
export function Stepper({ value, unit, name, onMinus, onPlus }: { value: string | number | null; unit: string; name: string; onMinus: () => void; onPlus: () => void }) {
  return (
    <div class="station-stepper">
      <Press label="−" onPress={onMinus} />
      <span data-value={name}>
        {value === null ? "–" : unit.startsWith("°") ? `${value}${unit}` : `${value} ${unit}`}
      </span>
      <Press label="+" onPress={onPlus} />
    </div>
  );
}

// The values a figure had while the page showed, oldest first, with the time each came. A value
// joins when it differs from the last.
export function useTrail<T>(value: T | null, most: number): { t: number; v: T }[] {
  const trail = useRef<{ t: number; v: T }[]>([]);
  const last = trail.current[trail.current.length - 1];
  if (value !== null && (last === undefined || last.v !== value)) {
    trail.current = [...trail.current, { t: Date.now(), v: value }].slice(-most);
  }
  return trail.current;
}

// A curve of numbers over the last `spanMs`, scaled to the range they cover, on a grid of quarters.
export function Curve({ points, spanMs, label, steps }: { points: { t: number; v: number }[]; spanMs: number; label: string; steps?: boolean }) {
  const width = 600;
  const height = 140;
  const now = Date.now();
  const shown = points.filter((p) => p.t >= now - spanMs);
  const values = shown.map((p) => p.v);
  const low = Math.min(...values, 0);
  const high = Math.max(...values, 1);
  const x = (t: number) => ((t - (now - spanMs)) / spanMs) * width;
  const y = (v: number) => height - 6 - ((v - low) / (high - low || 1)) * (height - 12);
  // a value holds until the next, so a step curve runs flat to it, and the last runs on to now
  const corners = shown.flatMap((p, i) => (steps && i > 0 ? [[x(p.t), y(shown[i - 1]!.v)], [x(p.t), y(p.v)]] : [[x(p.t), y(p.v)]]));
  if (steps && shown.length) corners.push([width, y(shown[shown.length - 1]!.v)]);
  const path = corners.map(([a, b]) => `${a!.toFixed(1)},${b!.toFixed(1)}`).join(" ");
  const quarters = [1, 2, 3].map((q) => (q * width) / 4);
  return (
    <figure class="station-curve" data-curve={label}>
      <svg viewBox={`0 0 ${width} ${height}`} preserveAspectRatio="none">
        {quarters.map((q) => (
          <line key={q} class="grid" x1={q} x2={q} y1={0} y2={height} />
        ))}
        <line class="grid" x1={0} x2={width} y1={height / 2} y2={height / 2} />
        <polyline points={path} />
      </svg>
      <figcaption>
        <span>
          {label}: {Math.round(low)} to {Math.round(high)}
        </span>
        <span>last {spanMs / 1000} s</span>
      </figcaption>
    </figure>
  );
}
