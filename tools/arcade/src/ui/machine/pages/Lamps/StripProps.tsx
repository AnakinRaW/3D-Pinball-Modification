// The Lamps page's right panel for an open strip: its count of LEDs, the LED picked on the drawing and
// the gaps, each from its first hidden LED to its last.
import { CHAIN_MAX_LEDS } from "../../../../model/config";
import { gapBetween, setGaps, setStripCount, type Strip, type Wiring } from "../../../../model/lamp-wiring";
import { useChange } from "../../../use-change";
import { PastTheChain } from "./PastTheChain";
import { edit, gapByClick, LABELS, pickedLed } from "./wiring-state";

// A number that enters the config as the field loses the focus or takes Enter.
function Led({ field, value, min = 0, max, onChange }: { field: string; value: number; min?: number; max: number; onChange: (v: number) => void }) {
  const ref = useChange<HTMLInputElement>(value, (el) => {
    const v = Number(el.value);
    if (el.value !== "" && Number.isInteger(v) && v >= min && v <= max) onChange(v);
    else el.value = String(value);
  });
  return <input key={value} ref={ref} type="number" data-field={field} min={min} max={max} defaultValue={String(value)} />;
}

export function StripProps({ w, strip }: { w: Wiring; strip: Strip }) {
  const count = w.counts[strip]!;
  const gaps = w.gaps[strip] ?? [];
  const last = Math.max(0, count - 1);
  const put = (i: number, a: number, b: number) => edit(setGaps(w, strip, gaps.map((g, k) => (k === i ? gapBetween(a, b) : [...g]))));
  const making = gapByClick.value;
  return (
    <>
      <h3>{LABELS[strip]}</h3>
      <div class="group" data-testid="strip">
        <label class="field">
          <span>Count</span>
          <Led field="strip-count" value={count} max={CHAIN_MAX_LEDS} onChange={(v) => edit(setStripCount(w, strip, v))} />
        </label>
        <label class="field">
          <span>Picked LED</span>
          <input
            type="number"
            data-field="strip-led"
            min={0}
            max={last}
            value={pickedLed.value ?? ""}
            onInput={(e) => {
              const el = e.target as HTMLInputElement;
              const v = Number(el.value);
              pickedLed.value = el.value !== "" && Number.isInteger(v) && v >= 0 && v <= last ? v : null;
            }}
          />
        </label>
        <PastTheChain chain={w.chains[strip]!} last={last} />
      </div>
      <div class="lamps-head">
        <h3>Gaps</h3>
        <button data-action="gap" class={making === "off" ? "" : "on"} aria-pressed={making !== "off"} onClick={() => (gapByClick.value = making === "off" ? "first" : "off")}>
          {making === "off" ? "Gap by click" : making === "first" ? "Click its first LED" : "Click its last LED"}
        </button>
      </div>
      <ul class="lamps-gaps">
        {gaps.map(([first, n], i) => (
          <li key={i} data-gap={`${first}-${first + n - 1}`}>
            <Led field={`gap-first-${i}`} value={first} max={last} onChange={(v) => put(i, v, Math.max(v, first + n - 1))} />
            <span>–</span>
            <Led field={`gap-last-${i}`} value={first + n - 1} max={last} onChange={(v) => put(i, Math.min(v, first), v)} />
            <span class="muted">{n}</span>
            <button title="Show these LEDs again" data-action={`delete-gap-${i}`} onClick={() => edit(setGaps(w, strip, gaps.filter((_, k) => k !== i).map((g) => [...g])))}>
              ×
            </button>
          </li>
        ))}
      </ul>
    </>
  );
}
