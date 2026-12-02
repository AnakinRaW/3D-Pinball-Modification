// The studio's Lights tab: the firmware's lamps component, lighting driver and screen run in the
// browser on a simulated clock. The left panel picks lamps, named groups and strips by their names
// and starts an effect on them with one click, the drawing shows the colors the chains carry, and
// the right panel shows the clock, the profile, the running effects as a stack and the current the
// machine draws. The Screens tab runs on the same module.
import { signal } from "@preact/signals";
import { useEffect, useState } from "preact/hooks";
import { ADAPTERS, type Adapter } from "../../../../model/current";
import { shortName, type Item } from "../../../../model/playfield";
import {
  drawingColors,
  loadLights,
  PALETTES,
  readChains,
  type EffectSpec,
  type Kind,
  type LightsModule,
  type Paint,
  type Target,
} from "../../../../sim/lights";
import { advanceWith, lampNames, parseSequence, SequencePlayer, type Parsed } from "../../../../sim/sequence";
import type { Model, State } from "../../../../state";
import { CurrentReadout } from "../../../CurrentReadout";

const MAX_STEP_MS = 100; // a pass of the loop never advances the clock further, so a hidden tab does not jump
const LAST_KEY = 199; // the effects started by hand take keys 1 to 199
const SEQUENCE_KEY = 200; // a light sequence's tracks take the keys from here
const SEQUENCE_PRIORITY = 10; // its track 0 lies at this priority, each higher track one above
const SPEEDS = [0.25, 1, 4];

type Status = "loading" | "missing" | "failed" | "ready";

// what an effect goes to: every playfield lamp, one lamp or a named group by its name, or a strip
export type TargetRef =
  | { kind: "playfield" }
  | { kind: "lamp"; name: string }
  | { kind: "group"; name: string }
  | { kind: "strip"; target: Target };

// a running effect of the stack: its layer's key, what it shows, the effects it started, and whether
// it is muted, which takes it off the lamps and keeps it in the stack
export interface Layer {
  key: number;
  label: string;
  specs: EffectSpec[];
  muted: boolean;
}

// the module and what runs on it, kept across switches between the views
const lights = signal<LightsModule | null>(null);
const status = signal<Status>("loading");
const running = signal(true);
const speed = signal(1);
const nowMs = signal(0);
const cap = signal(255);
const chains = signal<Uint8Array[]>([]); // the colors of the frame shown
const adapter = signal<Adapter>(3);
// the running effects, the top of the stack first, which lies at the highest priority
const layers = signal<Layer[]>([]);
const selection = signal<TargetRef[]>([{ kind: "playfield" }]);
// the .lights files of the Arcade, by their file name
const SEQUENCE_FILES = Object.fromEntries(
  Object.entries(import.meta.glob<string>("../../../../../lights/*.lights", { query: "?raw", import: "default", eager: true })).map(
    ([path, text]) => [path.split("/").pop()!.replace(/\.lights$/, ""), text],
  ),
);
const player = signal<SequencePlayer | null>(null);
const sequenceName = signal(Object.keys(SEQUENCE_FILES)[0] ?? "");
const parsedSequence = signal<Parsed>({ sequence: null, errors: [] });
let nextKey = 1;
let loading: Promise<void> | null = null;
let shiftHeld = false; // a click in the drawing with Shift adds to the targets
let dragged = -1; // the stack's place of the effect being dragged

function ensureLoaded(model: Model) {
  loading ??= loadLights()
    .then((m) => {
      if (!m) {
        status.value = "missing";
        return;
      }
      if (!m.setUp(model.hw.configText)) {
        status.value = "failed";
        return;
      }
      adapter.value = m.adapterA() as Adapter;
      lights.value = m;
      status.value = "ready";
    })
    .catch(() => {
      status.value = "failed";
    });
  return loading;
}

const STRIPS: { target: Target; label: string }[] = [
  { target: "perimeterLeft", label: "Perimeter left" },
  { target: "perimeterRight", label: "Perimeter right" },
  { target: "perimeter", label: "Perimeter" },
  { target: "ceiling", label: "Ceiling" },
  { target: "ambient", label: "Ambient" },
];
const STRIP_TARGETS: Record<string, Target> = {
  perimeter_left: "perimeterLeft",
  perimeter_right: "perimeterRight",
  ceiling: "ceiling",
};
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
const SWATCHES = ["#ff0000", "#ff7800", "#ffd000", "#00ff00", "#00e0ff", "#0000ff", "#a000ff", "#ffffff"];

const rgb = (h: string) => ({ r: parseInt(h.slice(1, 3), 16), g: parseInt(h.slice(3, 5), 16), b: parseInt(h.slice(5, 7), 16) });

export const targetLabel = (t: TargetRef) =>
  t.kind === "playfield" ? "Playfield" : t.kind === "strip" ? STRIPS.find((s) => s.target === t.target)!.label : t.name;
const sameTarget = (a: TargetRef, b: TargetRef) => targetLabel(a) === targetLabel(b) && a.kind === b.kind;
// the value of a target in the list that adds one
const targetValue = (t: TargetRef) => (t.kind === "playfield" ? "playfield" : t.kind === "strip" ? `strip:${t.target}` : `${t.kind}:${t.name}`);
function targetFrom(value: string): TargetRef | null {
  if (value === "playfield") return { kind: "playfield" };
  const [kind, name] = [value.slice(0, value.indexOf(":")), value.slice(value.indexOf(":") + 1)];
  if (kind === "strip") return { kind: "strip", target: name as Target };
  if (kind === "lamp" || kind === "group") return { kind, name };
  return null;
}

// a paint as the controls hold it: a color, a palette, or the effect below
interface PaintChoice {
  source: "color" | "below" | (typeof PALETTES)[number];
  color: string;
  by: "time" | "position" | "value";
}
const toPaint = (c: PaintChoice): Paint =>
  c.source === "color" ? rgb(c.color) : c.source === "below" ? { none: true } : { palette: c.source, by: c.by };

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
      {value.source === "color" && (
        <input type="color" value={value.color} onInput={(e) => onChange({ ...value, color: (e.target as HTMLInputElement).value })} />
      )}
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

// the playfield lamp or the strip a click in the drawing picked
export function targetOf(model: Model, item: Item | null): TargetRef | null {
  if (!item) return null;
  const lampId = item.kind === "lamp" ? item.id : item.kind === "placement" ? model.pf.lamps.find((l) => l.on === item.id)?.id : undefined;
  const span = lampId ? model.hw.spans.get(lampId) : undefined;
  if (span) return { kind: "lamp", name: span.name };
  const strip = item.kind === "led" ? item.strip : item.kind === "strip" ? item.id : undefined;
  const group = strip ? model.hw.map.strips[strip] : undefined;
  if (group && STRIP_TARGETS[group]) return { kind: "strip", target: STRIP_TARGETS[group] };
  return null;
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

export function StudioControls({ model, state }: { model: Model; state: State }) {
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
  const [playfield, setPlayfield] = useState(1);
  const [ambient, setAmbient] = useState(1);

  // Shift held while a click in the drawing lands adds the part to the targets
  useEffect(() => {
    const track = (e: KeyboardEvent) => (shiftHeld = e.shiftKey);
    window.addEventListener("keydown", track);
    window.addEventListener("keyup", track);
    return () => {
      window.removeEventListener("keydown", track);
      window.removeEventListener("keyup", track);
    };
  }, []);

  // a click in the drawing picks the target
  const picked = state.picked.value;
  useEffect(() => {
    const t = targetOf(model, picked);
    if (!t) return;
    if (!shiftHeld) selection.value = [t];
    else if (!selection.value.some((x) => sameTarget(x, t))) selection.value = [...selection.value, t];
  }, [picked]);

  if (!m) return <aside class="list studio-controls" />;

  const names = m.lampNames();
  const groups = m.lampGroups();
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
  };

  return (
    <aside class="list studio-controls">
      <div class="group">
        <div class="field">
          <span>Adapter</span>
          <div class="seg">
            {ADAPTERS.map((v) => (
              <button
                key={v}
                class={v === adapter.value ? "on" : ""}
                onClick={() => {
                  if (m.setAdapter(v)) adapter.value = v;
                }}
              >
                {v} A
              </button>
            ))}
          </div>
        </div>
        <label class="field">
          <span>Playfield</span>
          <input type="range" min={0} max={1} step={0.05} value={playfield} onInput={(e) => {
            const v = Number((e.target as HTMLInputElement).value);
            setPlayfield(v);
            m.setBrightness(v, ambient);
          }} />
          <output>{Math.round(playfield * 100)} %</output>
        </label>
        <label class="field">
          <span>Ambient</span>
          <input type="range" min={0} max={1} step={0.05} value={ambient} onInput={(e) => {
            const v = Number((e.target as HTMLInputElement).value);
            setAmbient(v);
            m.setBrightness(playfield, v);
          }} />
          <output>{Math.round(ambient * 100)} %</output>
        </label>
      </div>

      <h3>Light sequences</h3>
      <div class="group sequences">
        <label class="field">
          <span>File</span>
          <select value={sequenceName.value} onChange={(e) => (sequenceName.value = (e.target as HTMLSelectElement).value)}>
            {Object.keys(SEQUENCE_FILES).map((n) => (
              <option key={n} value={n}>
                {n}.lights
              </option>
            ))}
          </select>
        </label>
        <div class="actions">
          <button
            class="primary"
            data-sequence="play"
            onClick={() => {
              player.value?.stop();
              const parsed = parseSequence(SEQUENCE_FILES[sequenceName.value] ?? "", lampNames(model.hw));
              parsedSequence.value = parsed;
              if (!parsed.sequence) {
                player.value = null;
                return;
              }
              const p = new SequencePlayer(m, parsed.sequence, SEQUENCE_KEY, SEQUENCE_PRIORITY);
              p.start();
              player.value = p;
            }}
          >
            Play
          </button>
          <button
            data-sequence="stop"
            onClick={() => {
              player.value?.stop();
              player.value = null;
            }}
          >
            Stop
          </button>
        </div>
        {parsedSequence.value.errors.length > 0 && (
          <ul class="errors">
            {parsedSequence.value.errors.map((e) => (
              <li key={e}>{e}</li>
            ))}
          </ul>
        )}
      </div>

      <h3>Effect</h3>
      <div class="group">
        <div class="chips targets">
          {targets.map((t) => (
            <span key={targetValue(t)} class="chip" data-target={targetValue(t)}>
              {targetLabel(t)}
              <button
                class="close"
                title="Remove the target"
                onClick={() => (selection.value = targets.filter((x) => !sameTarget(x, t)))}
              >
                ×
              </button>
            </span>
          ))}
        </div>
        <select
          data-field="target"
          value=""
          onChange={(e) => {
            const el = e.target as HTMLSelectElement;
            add(el.value);
            el.value = "";
          }}
        >
          <option value="">Add a target</option>
          <option value="playfield">Playfield</option>
          <optgroup label="Groups">
            {groups.map((g) => (
              <option key={g.name} value={`group:${g.name}`}>
                {g.name} ({g.size})
              </option>
            ))}
          </optgroup>
          <optgroup label="Lamps">
            {names.map((n) => (
              <option key={n} value={`lamp:${n}`}>
                {n}
              </option>
            ))}
          </optgroup>
          <optgroup label="Strips">
            {STRIPS.map((s) => (
              <option key={s.target} value={`strip:${s.target}`}>
                {s.label}
              </option>
            ))}
          </optgroup>
        </select>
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
      <div class="actions">
        <button
          onClick={() => {
            player.value?.stop();
            player.value = null;
            m.clearLamps();
            layers.value = [];
          }}
        >
          Clear
        </button>
      </div>
    </aside>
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

export function StudioStatus({ model, state }: { model: Model; state: State }) {
  const m = lights.value;
  const st = status.value;
  if (st !== "ready" || !m) {
    return (
      <section class="card">
        <p class="eyebrow">Studio</p>
        <h2>{st === "loading" ? "Loading the firmware's lamps" : st === "missing" ? "The firmware's lamps are not built" : "The firmware's lamps did not start"}</h2>
        {st === "missing" && (
          <p>
            <code>npm run wasm</code>
          </p>
        )}
      </section>
    );
  }
  const p = m.profile();
  const picked = state.picked.value;
  const t = nowMs.value;
  const pickedLampId = picked?.kind === "lamp" ? picked.id : picked ? model.pf.lamps.find((l) => l.on === picked.id)?.id : undefined;
  const pickedLamp = pickedLampId ? model.hw.spans.get(pickedLampId)?.name : undefined;
  return (
    <section class="card studio-status">
      <div class="pace">
        <button onClick={() => (running.value = !running.value)}>{running.value ? "Pause" : "Run"}</button>
        {!running.value && <button onClick={() => advance(m, model, state, 10)}>+10 ms</button>}
        <div class="seg">
          {SPEEDS.map((s) => (
            <button key={s} class={s === speed.value ? "on" : ""} onClick={() => (speed.value = s)}>
              {s}×
            </button>
          ))}
        </div>
      </div>
      <dl>
        <dt>Time</dt>
        <dd>{(t / 1000).toFixed(2)} s</dd>
        <dt>Cap</dt>
        <dd>
          {p.capMa} mA · {cap.value === 255 ? "not dimming" : `dims to ${cap.value}`}
        </dd>
        <dt>Perimeter</dt>
        <dd>{p.perimeterStep === 1 ? "every LED" : p.perimeterStep === 2 ? "every second LED" : `every ${p.perimeterStep}th LED`}</dd>
        <dt>Ambient max</dt>
        <dd>{p.ambientMax}</dd>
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
      {player.value?.playing && (
        <>
          <h4>Sequence</h4>
          <p class="sequence-status">
            {player.value.sequence.name} · {player.value.sequence.tracks} tracks · {player.value.sequence.steps.length} steps
          </p>
        </>
      )}
      <h4>Effects</h4>
      <Stack m={m} />
    </section>
  );
}

// What the machine draws in the frame shown, beside the coils and the servo the readout fires.
export function StudioCurrent({ model }: { model: Model }) {
  if (status.value !== "ready") return null;
  return <CurrentReadout hw={model.hw} adapter={adapter.value} chains={chains.value} capBrightness={cap.value} nowMs={nowMs.value} />;
}

// Runs the main loop for ms of simulated time and hands the drawing and the readout the colors.
function advance(m: LightsModule, model: Model, state: State, ms: number) {
  advanceWith(m, player.value, ms);
  nowMs.value = m.nowMs();
  cap.value = m.capBrightness();
  chains.value = readChains(m);
  state.glow.value = drawingColors(model.pf, model.hw, chains.value);
}

// Loads the module as the app starts, so the studio opens ready, and runs its clock in real time
// while the studio shows.
export function useStudioClock(model: Model, state: State) {
  const active = state.view.value === "studio";
  useEffect(() => {
    void ensureLoaded(model);
  }, []);
  useEffect(() => {
    if (!active) {
      state.glow.value = null;
      return;
    }
    void ensureLoaded(model).then(() => {
      if (lights.value) advance(lights.value, model, state, 0);
    });
    let frame = 0;
    let last = performance.now();
    let carry = 0;
    const tick = (now: number) => {
      const m = lights.value;
      const dt = Math.min(now - last, MAX_STEP_MS);
      last = now;
      if (m && running.value) {
        carry += dt * speed.value;
        const ms = Math.floor(carry);
        carry -= ms;
        if (ms > 0) advance(m, model, state, ms);
      }
      frame = requestAnimationFrame(tick);
    };
    frame = requestAnimationFrame(tick);
    return () => cancelAnimationFrame(frame);
  }, [active]);
}

// the studio's module, its status, its stack of effects, its targets, its pace, its adapter, its light
// sequence and the part in view
export const studio = { lights, status, layers, selection, running, adapter, player, parsedSequence };
