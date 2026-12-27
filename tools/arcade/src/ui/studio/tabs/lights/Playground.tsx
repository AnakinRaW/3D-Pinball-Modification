// The Lights tab's playground: lamps, named groups and strips picked by their names or by a click on
// the machine, an effect started on them with one click, and the running effects as a stack whose
// order gives their priorities. The effect tried last can go into a show as a step.
import { signal } from "@preact/signals";
import { useState } from "preact/hooks";
import { shortName } from "../../../../model/playfield";
import { PALETTES, type EffectSpec, type Kind, type LightsModule, type Paint } from "../../../../sim/lights";
import type { Model, State } from "../../../../state";
import { cap, FRAME_MS, lights, nowMs, running, speed } from "./lights-state";
import { runClock } from "./show-state";
import type { Value } from "./show-edit";
import { sameTarget, stripFile, targetFrom, targetLabel, TargetSelect, targetValue, type TargetRef } from "./targets";

const LAST_KEY = 199; // the effects started by hand take keys 1 to 199
export const SPEEDS = [0.25, 1, 4];

// a running effect of the stack: its layer's key, what it shows, the effects it started, and whether
// it is muted, which takes it off the lamps and keeps it in the stack
export interface Layer {
  key: number;
  label: string;
  specs: EffectSpec[];
  muted: boolean;
}

// a paint as the controls hold it: a color, a palette, or the effect below
export interface PaintChoice {
  source: "color" | "below" | (typeof PALETTES)[number];
  color: string;
  by: "time" | "position" | "value";
}

// the effect started last, with every control it was started with
export interface Tried {
  kind: Kind;
  targets: TargetRef[];
  a: PaintChoice;
  b: PaintChoice;
  onMs: number;
  offMs: number;
  periodMs: number;
  fadeMs: number;
  pattern: "chase" | "asteroid" | "wipe";
  down: boolean;
  step: number;
  lastingMs: number;
}

// the running effects, the top of the stack first, which lies at the highest priority
export const layers = signal<Layer[]>([]);
export const selection = signal<TargetRef[]>([{ kind: "playfield" }]);
export const tried = signal<Tried | null>(null);
let nextKey = 1;
let dragged = -1; // the stack's place of the effect being dragged

// the effects, each started with one click
const EFFECTS: { kind: Kind; label: string }[] = [
  { kind: "set", label: "Set" },
  { kind: "blink", label: "Blink" },
  { kind: "pulse", label: "Pulse" },
  { kind: "fade", label: "Fade" },
  { kind: "run", label: "Run" },
  { kind: "alternate", label: "Alternate" },
  { kind: "off", label: "Off" },
];
export const SWATCHES = ["#ff0000", "#ff7800", "#ffd000", "#00ff00", "#00e0ff", "#0000ff", "#a000ff", "#ffffff"];
// the colors a .lights file names, Color in firmware/src/components/lamp-effects.h
const NAMED: Record<string, string> = { "#000000": "black", "#ffffff": "white", "#ff0000": "red", "#00ff00": "green", "#0000ff": "blue", "#ff7800": "amber" };

export const toRgb = (h: string) => ({ r: parseInt(h.slice(1, 3), 16), g: parseInt(h.slice(3, 5), 16), b: parseInt(h.slice(5, 7), 16) });
const toPaint = (c: PaintChoice): Paint => (c.source === "color" ? toRgb(c.color) : c.source === "below" ? { none: true } : { palette: c.source, by: c.by });
// a palette's name as a .lights file writes it, rainbow_stripe for rainbowStripe
const fileName = (p: string) => p.replace(/[A-Z]/g, (c) => `_${c.toLowerCase()}`);
const paintValue = (c: PaintChoice): Value =>
  c.source === "color" ? (NAMED[c.color.toLowerCase()] ?? c.color.toLowerCase()) : c.source === "below" ? "below" : { palette: fileName(c.source), by: c.by };

// The steps of a show that start the tried effect at atMs on track 0: one with the lamps and the
// first strip, and one for each further strip, since a step names one strip.
export function triedSteps(t: Tried, atMs: number): [string, Value][][] {
  const lamps = t.targets.filter((x) => x.kind !== "strip").map((x) => (x.kind === "playfield" ? "playfield" : x.name));
  const strips = t.targets.flatMap((x) => (x.kind === "strip" ? [stripFile(x.target)] : []));
  const groups: { lamps: string[]; strip?: string }[] = [];
  if (lamps.length || strips.length) groups.push({ lamps, strip: strips[0] });
  for (const s of strips.slice(1)) groups.push({ lamps: [], strip: s });
  return groups.map((g) => {
    const keys: [string, Value][] = [["at", atMs], ["track", 0]];
    if (g.lamps.length) keys.push(["lamps", g.lamps.length === 1 ? g.lamps[0] : g.lamps]);
    if (g.strip) keys.push(["strip", g.strip]);
    keys.push(["effect", t.kind]);
    if (t.kind !== "off") keys.push(["a", paintValue(t.a)]);
    if (t.kind !== "set" && t.kind !== "off" && t.kind !== "fade") keys.push(["b", paintValue(t.b)]);
    if (t.kind === "blink" || t.kind === "alternate") keys.push(["on", t.onMs], ["off", t.offMs]);
    if (t.kind === "pulse") keys.push(["period", t.periodMs]);
    if (t.kind === "fade") keys.push(["ms", t.fadeMs]);
    if (t.kind === "run") {
      keys.push(["pattern", t.pattern]);
      if (t.down) keys.push(["direction", "down"]);
      keys.push(g.strip && !g.lamps.length ? ["mm_per_s", t.step] : ["ms_per_lamp", t.step]);
    }
    keys.push(["for", t.lastingMs > 0 ? t.lastingMs : 1000]);
    return keys;
  });
}

function PaintPicker({ label, value, onChange }: { label: string; value: PaintChoice; onChange: (v: PaintChoice) => void }) {
  return (
    <div class="field paint">
      <span>{label}</span>
      <select value={value.source} onChange={(e) => onChange({ ...value, source: (e.target as HTMLSelectElement).value as PaintChoice["source"] })}>
        <option value="color">Color</option>
        <option value="below">Below</option>
        {PALETTES.map((p) => (
          <option key={p} value={p}>
            {p}
          </option>
        ))}
      </select>
      {value.source === "color" && <input type="color" value={value.color} onInput={(e) => onChange({ ...value, color: (e.target as HTMLInputElement).value })} />}
      {value.source !== "color" && value.source !== "below" && (
        <select value={value.by} onChange={(e) => onChange({ ...value, by: (e.target as HTMLSelectElement).value as PaintChoice["by"] })}>
          <option value="value">by value</option>
          <option value="time">by time</option>
          <option value="position">by position</option>
        </select>
      )}
    </div>
  );
}

function NumberField({ label, value, onChange, min = 0, max = 65535 }: { label: string; value: number; onChange: (v: number) => void; min?: number; max?: number }) {
  return (
    <label class="field">
      <span>{label}</span>
      <input type="number" min={min} max={max} value={value} onInput={(e) => onChange(Number((e.target as HTMLInputElement).value))} />
    </label>
  );
}

// The effect calls of a target: a lamp is the playfield's lamp of its name, as the firmware orders them.
function specOf(m: LightsModule, t: TargetRef): Pick<EffectSpec, "target" | "group" | "first" | "count"> {
  if (t.kind === "lamp") return { target: "playfield", first: m.lampNames().indexOf(t.name), count: 1 };
  if (t.kind === "group") return { target: "group", group: t.name };
  if (t.kind === "strip") return { target: t.target };
  return { target: "playfield" };
}

// Gives each effect of the stack the priority of its place, the bottom lowest, and starts again on the
// lamps every effect whose priority or mute changed.
function restack(m: LightsModule, next: Layer[]) {
  const before = new Map(layers.value.map((l, i) => [l.key, { priority: layers.value.length - i, muted: l.muted }]));
  next.forEach((l, i) => {
    const priority = next.length - i;
    const was = before.get(l.key);
    if (was && was.priority === priority && was.muted === l.muted) return;
    m.removeLayer(l.key);
    l.specs = l.specs.map((s) => ({ ...s, priority }));
    if (!l.muted) for (const s of l.specs) m.effect(s);
  });
  layers.value = next;
}

// Takes the stack's effects off the lamps while a show is open, and puts them back afterwards.
export function hidePlayground(m: LightsModule): void {
  for (const l of layers.value) m.removeLayer(l.key);
}
export function showPlayground(m: LightsModule): void {
  for (const l of layers.value) if (!l.muted) for (const s of l.specs) m.effect(s);
}

// Carries the stack onto a module started with another config, whose lamps may stand in another order.
export function movePlayground(from: LightsModule, to: LightsModule): void {
  const [before, after] = [from.lampNames(), to.lampNames()];
  layers.value = layers.value.map((l) => ({
    ...l,
    specs: l.specs
      .map((s) => (s.target === "playfield" && s.first !== undefined ? { ...s, first: after.indexOf(before[s.first]) } : s))
      .filter((s) => s.first === undefined || s.first >= 0),
  }));
}

// Takes every effect off the lamps.
export function clearPlayground(m: LightsModule): void {
  m.clearLamps();
  layers.value = [];
}

// A click on the machine picks the target, with Shift held it adds one.
export function pickPlaygroundTarget(t: TargetRef, add: boolean): void {
  if (!add) selection.value = [t];
  else if (!selection.value.some((x) => sameTarget(x, t))) selection.value = [...selection.value, t];
}

export function EffectPanel() {
  const m = lights.value;
  const [a, setA] = useState<PaintChoice>({ source: "color", color: "#ff7800", by: "value" });
  const [b, setB] = useState<PaintChoice>({ source: "color", color: "#000000", by: "value" });
  const [onMs, setOnMs] = useState(300);
  const [offMs, setOffMs] = useState(300);
  const [periodMs, setPeriodMs] = useState(1500);
  const [fadeMs, setFadeMs] = useState(800);
  const [pattern, setPattern] = useState<"chase" | "asteroid" | "wipe">("chase");
  const [down, setDown] = useState(false);
  const [step, setStep] = useState(60);
  const [lastingMs, setLastingMs] = useState(0);
  if (!m) return null;

  const targets = selection.value;
  const add = (value: string) => {
    const t = targetFrom(value);
    if (t && !targets.some((x) => sameTarget(x, t))) selection.value = [...targets, t];
  };
  const start = (kind: Kind) => {
    if (!targets.length) return;
    const key = nextKey;
    nextKey = nextKey >= LAST_KEY ? 1 : nextKey + 1;
    const priority = layers.value.length + 1;
    const specs = targets.map(
      (t): EffectSpec => ({
        ...specOf(m, t),
        key,
        priority,
        kind,
        a: toPaint(a),
        b: toPaint(b),
        onMs,
        offMs,
        dark: b.source === "color" && b.color === "#000000",
        periodMs,
        ms: fadeMs,
        pattern,
        down,
        step,
        ...(lastingMs > 0 ? { lastingMs } : {}),
      }),
    );
    if (!specs.map((s) => m.effect(s)).some(Boolean)) return;
    const label = `${EFFECTS.find((e) => e.kind === kind)!.label} · ${targets.map(targetLabel).join(", ")}`;
    // a new effect lies on top of the stack
    layers.value = [{ key, label, specs, muted: false }, ...layers.value];
    tried.value = { kind, targets, a, b, onMs, offMs, periodMs, fadeMs, pattern, down, step, lastingMs };
  };

  return (
    <div class="group lights-effect">
      <div class="chips targets">
        {targets.map((t) => (
          <span key={targetValue(t)} class="chip" data-target={targetValue(t)}>
            {targetLabel(t)}
            <button class="close" title="Remove the target" onClick={() => (selection.value = targets.filter((x) => !sameTarget(x, t)))}>
              ×
            </button>
          </span>
        ))}
      </div>
      <TargetSelect names={m.lampNames()} groups={m.lampGroups()} onAdd={add} />
      <div class="swatches">
        {SWATCHES.map((c) => (
          <button
            key={c}
            class={a.source === "color" && a.color === c ? "swatch on" : "swatch"}
            data-color={c}
            title={c}
            style={{ background: c }}
            onClick={() => setA({ ...a, source: "color", color: c })}
          />
        ))}
        <input type="color" value={a.color} title="Another color" onInput={(e) => setA({ ...a, source: "color", color: (e.target as HTMLInputElement).value })} />
      </div>
      <div class="effects">
        {EFFECTS.map((e) => (
          <button key={e.kind} data-kind={e.kind} disabled={!targets.length} onClick={() => start(e.kind)}>
            {e.label}
          </button>
        ))}
      </div>
      <details class="more">
        <summary>More</summary>
        <PaintPicker label="Color" value={a} onChange={setA} />
        <PaintPicker label="Second" value={b} onChange={setB} />
        <NumberField label="On ms" value={onMs} onChange={setOnMs} />
        <NumberField label="Off ms" value={offMs} onChange={setOffMs} />
        <NumberField label="Period ms" value={periodMs} onChange={setPeriodMs} />
        <NumberField label="Fade ms" value={fadeMs} onChange={setFadeMs} />
        <label class="field">
          <span>Pattern</span>
          <select value={pattern} onChange={(e) => setPattern((e.target as HTMLSelectElement).value as typeof pattern)}>
            <option value="chase">chase</option>
            <option value="asteroid">asteroid</option>
            <option value="wipe">wipe</option>
          </select>
        </label>
        <label class="field">
          <span>Down</span>
          <input type="checkbox" checked={down} onChange={(e) => setDown((e.target as HTMLInputElement).checked)} />
        </label>
        <NumberField label="ms/lamp" value={step} onChange={setStep} />
        <NumberField label="Lasting ms" value={lastingMs} onChange={setLastingMs} />
      </details>
    </div>
  );
}

// The running effects, the top of the stack first: dragging one to another place gives it that place's
// priority, a muted one leaves the lamps and keeps its place.
function Stack({ m }: { m: LightsModule }) {
  return (
    <ul class="layers">
      {layers.value.map((l, i) => (
        <li
          key={l.key}
          class={l.muted ? "muted" : ""}
          draggable
          data-layer={l.key}
          onDragStart={() => (dragged = i)}
          onDragOver={(e) => e.preventDefault()}
          onDrop={(e) => {
            e.preventDefault();
            if (dragged < 0 || dragged === i) return;
            const next = [...layers.value];
            const [moved] = next.splice(dragged, 1);
            next.splice(i, 0, moved);
            dragged = -1;
            restack(m, next);
          }}
        >
          <span>
            {l.label} · p{layers.value.length - i}
          </span>
          <span class="layer-actions">
            <button
              data-action="mute"
              title={l.muted ? "Show the effect" : "Mute the effect"}
              onClick={() => restack(m, layers.value.map((x) => (x.key === l.key ? { ...x, muted: !x.muted } : x)))}
            >
              {l.muted ? "Unmute" : "Mute"}
            </button>
            <button
              class="close"
              title="Remove the effect"
              onClick={() => {
                m.removeLayer(l.key);
                restack(m, layers.value.filter((x) => x.key !== l.key));
              }}
            >
              ×
            </button>
          </span>
        </li>
      ))}
    </ul>
  );
}

// The clock's pace: Pause or Run, a step of one frame while paused, and the speed.
export function Pace() {
  return (
    <div class="pace">
      <button data-action="run" onClick={() => (running.value = !running.value)}>
        {running.value ? "Pause" : "Run"}
      </button>
      {!running.value && <button onClick={() => runClock(FRAME_MS)}>+10 ms</button>}
      <div class="seg">
        {SPEEDS.map((s) => (
          <button key={s} class={s === speed.value ? "on" : ""} onClick={() => (speed.value = s)}>
            {s}×
          </button>
        ))}
      </div>
    </div>
  );
}

// The running effects, the top of the stack first.
export function PlaygroundEffects() {
  const m = lights.value;
  if (!m) return null;
  return (
    <>
      <h3>Effects</h3>
      <Stack m={m} />
    </>
  );
}

// The clock, the profile the adapter gives and the part picked.
export function PlaygroundStatus({ model, state }: { model: Model; state: State }) {
  const m = lights.value;
  if (!m) return null;
  const p = m.profile();
  const picked = state.picked.value;
  const pickedLampId = picked?.kind === "lamp" ? picked.id : picked ? model.pf.lamps.find((l) => l.on === picked.id)?.id : undefined;
  const pickedLamp = pickedLampId ? model.hw.spans.get(pickedLampId)?.name : undefined;
  return (
    <section class="card studio-status">
      <Pace />
      <dl>
        <dt>Time</dt>
        <dd>{(nowMs.value / 1000).toFixed(2)} s</dd>
        <dt>Cap</dt>
        <dd>
          {p.capMa} mA · {cap.value === 255 ? "not dimming" : `dims to ${cap.value}`}
        </dd>
        <dt>Perimeter</dt>
        <dd>{p.perimeterStep === 1 ? "every LED" : p.perimeterStep === 2 ? "every second LED" : `every ${p.perimeterStep}th LED`}</dd>
        <dt>Ambient max</dt>
        <dd>{m.ambientLimit()}</dd>
        <dt>Playfield max</dt>
        <dd>{p.playfieldMax}</dd>
        <dt>Refused</dt>
        <dd>{m.refused()}</dd>
        {picked && (
          <>
            <dt>Picked</dt>
            <dd>
              {shortName(model.pf, picked.id)}
              {pickedLamp !== undefined && ` · lamp ${pickedLamp}`}
            </dd>
          </>
        )}
      </dl>
    </section>
  );
}

