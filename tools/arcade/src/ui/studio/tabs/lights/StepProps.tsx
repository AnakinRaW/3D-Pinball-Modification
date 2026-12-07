// The properties of the step picked in the open show: its effect, its paints, the times the effect
// takes, its targets, its track and its times. Each field changes the file's text in place, as one
// step of Undo. A click on the machine sets the step's targets, with Shift held it adds one.
import { useEffect, useRef } from "preact/hooks";
import { lights } from "./lights-state";
import {
  chain,
  moveStep,
  removeStep,
  renameStepKey,
  resizeStep,
  setStepKey,
  setStepKeys,
  showOf,
  stepValue,
  type PaletteValue,
  type StepNode,
  type Value,
} from "./show-edit";
import { editShow, openText, selectedStep } from "./show-state";
import { STRIPS, stripFile, TargetSelect, targetFrom, type TargetRef } from "./targets";

const EFFECTS = ["set", "off", "blink", "alternate", "pulse", "fade", "run", "clear"];
// the colors a .lights file names, and its palettes, as show-player.h lists them
const COLORS = ["black", "white", "red", "green", "blue", "amber"];
const PALETTES = ["rainbow", "rainbow_stripe", "party", "ocean", "lava", "forest", "cloud", "heat"];
const PATTERNS = ["chase", "asteroid", "wipe"];
// the times a new effect takes where the step lacks them
const TIMES: Record<string, [string, number][]> = {
  blink: [["on", 100], ["off", 100]],
  alternate: [["on", 100], ["off", 100]],
  pulse: [["period", 1000]],
  fade: [["ms", 500]],
};
const TRACKS = 8; // ShowPlayer::TRACKS

const PAINTED = (effect: string) => effect !== "off" && effect !== "clear";
const SECOND = (effect: string) => ["blink", "alternate", "pulse", "run"].includes(effect);

// Sets the targets of a step: a lamp, a group or the playfield goes into lamps, a strip into strip.
// Without `add` the target replaces every other one, and the key of the other kind gives way to it
// in its place.
export function setStepTarget(text: string, s: StepNode, t: TargetRef, add: boolean) {
  if (t.kind === "strip") {
    const name = stripFile(t.target);
    if (add) return setStepKey(text, s.index, "strip", name);
    return chain(text, [(x) => renameStepKey(x, s.index, "lamps", "strip"), (x) => setStepKey(x, s.index, "strip", name), (x) => setStepKey(x, s.index, "lamps", undefined)]);
  }
  const name = t.kind === "playfield" ? "playfield" : t.name;
  if (add) {
    if (s.lamps.includes(name)) return null;
    const lamps = [...s.lamps, name];
    return setStepKey(text, s.index, "lamps", lamps.length === 1 ? name : lamps);
  }
  return chain(text, [(x) => renameStepKey(x, s.index, "strip", "lamps"), (x) => setStepKey(x, s.index, "lamps", name), (x) => setStepKey(x, s.index, "strip", undefined)]);
}

// preact/compat, which the app loads for the 3D view, turns onChange of a text, number or color field
// into onInput. A field here takes the browser's change event instead, so a value enters the text
// once the field loses the focus or takes Enter, as one step of Undo. The field holds what is typed
// and starts again from the file's value whenever that value changes.
export function useChange<T extends HTMLInputElement>(value: unknown, handler: (el: T) => void) {
  const ref = useRef<T>(null);
  const latest = useRef(handler);
  latest.current = handler;
  useEffect(() => {
    const el = ref.current;
    if (!el) return;
    const on = () => latest.current(el);
    el.addEventListener("change", on);
    return () => el.removeEventListener("change", on);
  }, [value]);
  return ref;
}

function NumberKey({ label, k, value, onSet, min = 0, placeholder }: { label: string; k: string; value: number | undefined; onSet: (v: number | undefined) => void; min?: number; placeholder?: string }) {
  const ref = useChange<HTMLInputElement>(value, (el) => onSet(el.value === "" ? undefined : Math.max(min, Math.round(Number(el.value)))));
  return (
    <label class="field">
      <span>{label}</span>
      <input key={String(value)} ref={ref} type="number" data-key={k} min={min} defaultValue={value === undefined ? "" : String(value)} placeholder={placeholder} />
    </label>
  );
}

// A paint: a named color, a color given as "#rrggbb", the effect below, or a palette by time,
// position or value.
function PaintKey({ label, k, value, onSet, optional }: { label: string; k: string; value: Value | undefined; onSet: (v: Value | undefined) => void; optional?: boolean }) {
  const palette = typeof value === "object" && !Array.isArray(value) ? (value as PaletteValue) : null;
  const text = typeof value === "string" ? value : "";
  const source = palette ? palette.palette : text.startsWith("#") ? "#" : text;
  const color = useChange<HTMLInputElement>(text, (el) => onSet(el.value));
  return (
    <div class="field paint">
      <span>{label}</span>
      <select
        data-key={k}
        value={source}
        onChange={(e) => {
          const v = (e.currentTarget as HTMLSelectElement).value;
          if (v === "") onSet(undefined);
          else if (v === "#") onSet(text.startsWith("#") ? text : "#ff7800");
          else if (PALETTES.includes(v)) onSet({ palette: v, by: palette?.by ?? "position" });
          else onSet(v);
        }}
      >
        {(optional || value === undefined) && <option value="">–</option>}
        {COLORS.map((c) => (
          <option key={c} value={c}>
            {c}
          </option>
        ))}
        <option value="below">below</option>
        <option value="#">#rrggbb</option>
        {PALETTES.map((p) => (
          <option key={p} value={p}>
            {p}
          </option>
        ))}
      </select>
      {source === "#" && <input key={text} ref={color} type="color" data-key={`${k}-color`} defaultValue={text} />}
      {palette && (
        <select data-key={`${k}-by`} value={palette.by ?? "value"} onChange={(e) => onSet({ palette: palette.palette, by: (e.currentTarget as HTMLSelectElement).value })}>
          <option value="value">by value</option>
          <option value="time">by time</option>
          <option value="position">by position</option>
        </select>
      )}
    </div>
  );
}

export function StepProps() {
  const m = lights.value;
  const text = openText();
  const show = showOf(text);
  const s = show.steps.find((x) => x.index === selectedStep.value);
  if (!m || !s) return null;
  const v = (k: string) => stepValue(text, s.index, k);
  const num = (k: string) => {
    const x = v(k);
    return typeof x === "number" ? x : undefined;
  };
  const set = (k: string) => (value: Value | undefined) => editShow(setStepKey(text, s.index, k, value));
  const effect = s.effect;
  const run = effect === "run";
  const setEffect = (e: string) => {
    const keys: [string, Value | undefined][] = [["effect", e]];
    for (const [k, ms] of TIMES[e] ?? []) if (v(k) === undefined) keys.push([k, ms]);
    if (e === "run" && s.lamps.length && v("ms_per_lamp") === undefined) keys.push(["ms_per_lamp", 80]);
    if (e === "run" && s.strip && v("mm_per_s") === undefined) keys.push(["mm_per_s", 300]);
    if (PAINTED(e) && v("a") === undefined) keys.push(["a", "white"]);
    editShow(setStepKeys(text, s.index, keys));
  };
  const targets: TargetRef[] = [
    ...s.lamps.map((n): TargetRef => (n === "playfield" ? { kind: "playfield" } : { kind: "lamp", name: n })),
    ...(s.strip ? [{ kind: "strip", target: STRIPS.find((x) => x.file === s.strip)?.target ?? "ambient" } as TargetRef] : []),
  ];
  const dropLamp = (name: string) => {
    const rest = s.lamps.filter((n) => n !== name);
    editShow(setStepKey(text, s.index, "lamps", rest.length === 0 ? undefined : rest.length === 1 ? rest[0] : rest));
  };
  return (
    <section class="card lights-step" data-step={s.index}>
      <h3>
        Step {s.index + 1} · {(s.atMs / 1000).toFixed(2)} s
      </h3>
      <label class="field">
        <span>Effect</span>
        <select data-key="effect" value={effect} onChange={(e) => setEffect((e.currentTarget as HTMLSelectElement).value)}>
          {!EFFECTS.includes(effect) && <option value={effect}>{effect}</option>}
          {EFFECTS.map((e) => (
            <option key={e} value={e}>
              {e}
            </option>
          ))}
        </select>
      </label>
      {PAINTED(effect) && <PaintKey label="a" k="a" value={v("a")} onSet={set("a")} />}
      {SECOND(effect) && <PaintKey label="b" k="b" value={v("b")} onSet={set("b")} optional />}
      {(effect === "blink" || effect === "alternate") && (
        <>
          <NumberKey label="on ms" k="on" min={1} value={num("on")} onSet={set("on")} />
          <NumberKey label="off ms" k="off" min={1} value={num("off")} onSet={set("off")} />
        </>
      )}
      {effect === "pulse" && <NumberKey label="period ms" k="period" min={1} value={num("period")} onSet={set("period")} />}
      {effect === "fade" && <NumberKey label="fade ms" k="ms" min={1} value={num("ms")} onSet={set("ms")} />}
      {run && (
        <>
          <label class="field">
            <span>pattern</span>
            <select data-key="pattern" value={String(v("pattern") ?? "chase")} onChange={(e) => set("pattern")((e.currentTarget as HTMLSelectElement).value)}>
              {PATTERNS.map((p) => (
                <option key={p} value={p}>
                  {p}
                </option>
              ))}
            </select>
          </label>
          <label class="field">
            <span>direction</span>
            <select data-key="direction" value={String(v("direction") ?? "up")} onChange={(e) => set("direction")((e.currentTarget as HTMLSelectElement).value)}>
              <option value="up">up</option>
              <option value="down">down</option>
            </select>
          </label>
          {s.lamps.length > 0 && <NumberKey label="ms/lamp" k="ms_per_lamp" min={1} value={num("ms_per_lamp")} onSet={set("ms_per_lamp")} />}
          {s.strip && <NumberKey label="mm/s" k="mm_per_s" min={1} value={num("mm_per_s")} onSet={set("mm_per_s")} />}
        </>
      )}
      {s.strip && run && (
        <label class="field">
          <span>skip gaps</span>
          <input type="checkbox" data-key="skip_gaps" checked={v("skip_gaps") === true} onChange={(e) => set("skip_gaps")((e.currentTarget as HTMLInputElement).checked ? true : undefined)} />
        </label>
      )}
      {effect !== "clear" && (
        <>
          <div class="chips targets">
            {targets.map((t) => {
              const value = t.kind === "strip" ? `strip:${t.target}` : t.kind === "playfield" ? "playfield" : `lamp:${t.name}`;
              return (
                <span key={value} class="chip" data-target={value}>
                  {t.kind === "strip" ? s.strip : t.kind === "playfield" ? "playfield" : t.name}
                  <button
                    class="close"
                    title="Remove the target"
                    onClick={() => (t.kind === "strip" ? set("strip")(undefined) : dropLamp(t.kind === "playfield" ? "playfield" : t.name))}
                  >
                    ×
                  </button>
                </span>
              );
            })}
          </div>
          <TargetSelect
            names={m.lampNames()}
            groups={m.lampGroups()}
            onAdd={(value) => {
              const t = targetFrom(value);
              if (t) editShow(setStepTarget(text, s, t, true));
            }}
          />
        </>
      )}
      <NumberKey label="track" k="track" value={s.track} onSet={(t) => editShow(setStepKey(text, s.index, "track", Math.min(t ?? 0, TRACKS - 1)))} />
      <NumberKey label="at ms" k="at" value={s.atMs} onSet={(at) => editShow(moveStep(text, s.index, at ?? 0))} />
      <NumberKey label="for ms" k="for" min={1} value={s.forMs ?? undefined} placeholder="to the end" onSet={(ms) => editShow(resizeStep(text, s.index, ms ?? null))} />
      <div class="actions">
        <button
          data-action="remove-step"
          onClick={() => {
            editShow(removeStep(text, s.index));
            selectedStep.value = null;
          }}
        >
          Remove
        </button>
      </div>
    </section>
  );
}
