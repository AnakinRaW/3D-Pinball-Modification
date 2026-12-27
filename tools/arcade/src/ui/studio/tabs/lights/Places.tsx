// The Lights tab's place editor: where the perimeter strips' LEDs lie on the machine in 3D. A strip's
// anchors list on the left, each an LED and its point, with the stretches the strip hides. A click on
// the machine moves the picked anchor there, the LEDs between two anchors follow evenly, and the right
// panel edits the picked anchor's LED and point. Save writes tools/arcade/config/led-places.json. The
// playground's effects stay on the lamps, so a lit strip shows where its LEDs land.
import { signal } from "@preact/signals";
import { useEffect, useRef, useState } from "preact/hooks";
import { drawingPlaces, PLACED_STRIPS, placeLeds, placesText, type Anchor, type Places, type Run, type StripPlaces } from "../../../../model/led-places";
import type { Strip } from "../../../../model/playfield";
import type { Model, State } from "../../../../state";
import { useChange } from "../../../use-change";

const PLACES_PATH = "/led-places"; // where the dev server's writer takes the file, server/led-places.ts
const MM = 10; // a point is kept to a tenth of a millimeter
const round = (v: number) => Math.round(v * MM) / MM;

export const placesOpen = signal(false);
export const placeStrip = signal(PLACED_STRIPS[0]);
export const pickedAnchor = signal(0);
// the file's text as it was read or written last, null until the editor first saves
const savedText = signal<string | null>(null);
// the places before each change and after each change taken back
const undone = signal<Places[]>([]);
const redone = signal<Places[]>([]);
let historyOf: State | null = null; // the app's state the history belongs to

const stripOf = (model: Model, id: string) => model.pf.items.get(id) as Strip;
const sortedAnchors = (p: StripPlaces) => [...p.anchors].sort((a, b) => a[0] - b[0]);

export function openPlaces(state: State, open: () => void): void {
  open();
  if (historyOf !== state) {
    historyOf = state;
    undone.value = [];
    redone.value = [];
    placeStrip.value = PLACED_STRIPS[0];
    pickedAnchor.value = 0;
  }
  placesOpen.value = true;
  pickedAnchor.value = Math.min(pickedAnchor.value, Math.max(0, (state.places.value[placeStrip.value]?.anchors.length ?? 1) - 1));
}

export function closePlaces(): void {
  placesOpen.value = false;
}

export const placesChanged = (model: Model, state: State) => placesText(state.places.value) !== (savedText.value ?? placesText(model.places));

// Puts a strip's new places in, with the places before them on the history.
function edit(state: State, strip: string, next: StripPlaces): void {
  undone.value = [...undone.value, state.places.value];
  redone.value = [];
  state.places.value = { ...state.places.value, [strip]: { anchors: sortedAnchors(next), hidden: next.hidden } };
}

export function undoPlaces(state: State): void {
  const last = undone.value[undone.value.length - 1];
  if (!last) return;
  undone.value = undone.value.slice(0, -1);
  redone.value = [...redone.value, state.places.value];
  state.places.value = last;
}

export function redoPlaces(state: State): void {
  const last = redone.value[redone.value.length - 1];
  if (!last) return;
  redone.value = redone.value.slice(0, -1);
  undone.value = [...undone.value, state.places.value];
  state.places.value = last;
}

async function savePlaces(state: State): Promise<string> {
  const text = placesText(state.places.value);
  try {
    const answer = await fetch(PLACES_PATH, { method: "POST", body: text });
    const said = await answer.text();
    if (answer.ok) savedText.value = text;
    return said;
  } catch (error) {
    return `not written: ${error instanceof Error ? error.message : String(error)}`;
  }
}

// A click on the machine moves the picked anchor to the drawing's point under it.
export function usePlacePicks(model: Model, state: State): void {
  const pointed = state.pointed.value;
  const seen = useRef(pointed);
  useEffect(() => {
    if (seen.current === pointed) return;
    seen.current = pointed;
    if (!placesOpen.value || !pointed) return;
    const strip = placeStrip.value;
    const p = state.places.value[strip];
    const a = sortedAnchors(p)[pickedAnchor.value];
    if (!a || !stripOf(model, strip)) return;
    const anchors = sortedAnchors(p).map((x, i): Anchor => (i === pickedAnchor.value ? [a[0], round(pointed[0]), round(pointed[1])] : x));
    edit(state, strip, { ...p, anchors });
  }, [pointed]);
}

// A number that enters the places once the field loses the focus or takes Enter, as one step of Undo.
function NumberInput({ field, value, step = 1, min, max, onChange }: { field: string; value: number; step?: number; min?: number; max?: number; onChange: (v: number) => void }) {
  const ref = useChange<HTMLInputElement>(value, (el) => {
    const v = Number(el.value);
    if (el.value !== "" && Number.isFinite(v)) onChange(v);
  });
  return <input key={String(value)} ref={ref} type="number" data-field={field} defaultValue={String(value)} step={step} min={min} max={max} />;
}

// The strips, the picked strip's anchors and the stretches it hides, with Undo, Redo, Reset and Save.
export function PlacesList({ model, state }: { model: Model; state: State }) {
  const [said, setSaid] = useState("");
  const strip = placeStrip.value;
  const s = stripOf(model, strip);
  const p = state.places.value[strip];
  const anchors = p ? sortedAnchors(p) : [];
  const picked = Math.min(pickedAnchor.value, anchors.length - 1);

  // the machine shows where every LED of the strip lies and its anchors, the picked one marked
  useEffect(() => {
    if (!s || !p) return;
    state.placeMarks.value = {
      leds: placeLeds(s.leds.length, p)
        .filter((l) => !l.hidden)
        .map((l) => l.point),
      anchors: anchors.map((a) => [a[1], a[2]]),
      picked,
    };
  }, [strip, p, picked]);
  useEffect(() => () => void (state.placeMarks.value = null), []);
  if (!s || !p) return null;

  const setHidden = (hidden: Run[]) => edit(state, strip, { ...p, hidden });
  const next = anchors[picked + 1];
  const a = anchors[picked];
  // a new anchor halfway between the picked one and the next, where the LED lies now
  const addAnchor = () => {
    if (!a || !next || next[0] - a[0] < 2) return;
    const led = Math.round((a[0] + next[0]) / 2);
    const at = placeLeds(s.leds.length, p)[led].point;
    edit(state, strip, { ...p, anchors: [...anchors, [led, round(at[0]), round(at[1])]] });
    pickedAnchor.value = picked + 1;
  };

  return (
    <div class="lights-places">
      <div class="lights-tracks-head">
        <h3>LED places</h3>
        <button data-action="close-places" title="Back to the playground" onClick={closePlaces}>
          Done
        </button>
      </div>
      <div class="actions">
        <button data-action="undo" disabled={!undone.value.length} onClick={() => undoPlaces(state)}>
          Undo
        </button>
        <button data-action="redo" disabled={!redone.value.length} onClick={() => redoPlaces(state)}>
          Redo
        </button>
        <button data-action="save" disabled={!placesChanged(model, state)} onClick={() => void savePlaces(state).then(setSaid)}>
          Save
        </button>
      </div>
      {said && <p class="muted">{said}</p>}
      <div class="seg lights-place-strips">
        {PLACED_STRIPS.map((id) => (
          <button
            key={id}
            data-strip={id}
            class={id === strip ? "on" : ""}
            onClick={() => {
              placeStrip.value = id;
              pickedAnchor.value = 0;
            }}
          >
            {stripOf(model, id)?.label ?? id}
          </button>
        ))}
      </div>
      <div class="lights-tracks-head">
        <h3>Anchors</h3>
        <button data-action="add-anchor" title="Add an anchor after the picked one" disabled={!a || !next || next[0] - a[0] < 2} onClick={addAnchor}>
          +
        </button>
      </div>
      <ol class="lights-anchors">
        {anchors.map((x, i) => (
          <li key={`${x[0]}-${i}`}>
            <button class={i === picked ? "active" : ""} data-anchor={i} onClick={() => (pickedAnchor.value = i)}>
              <span class="muted">LED {x[0]}</span> {x[1].toFixed(1)}, {x[2].toFixed(1)}
            </button>
          </li>
        ))}
      </ol>
      <div class="lights-tracks-head">
        <h3>Hidden</h3>
        <button data-action="add-hidden" title="Add a hidden stretch" onClick={() => setHidden([...p.hidden, [0, 1]])}>
          +
        </button>
      </div>
      <ul class="lights-hidden">
        {p.hidden.map((r, i) => (
          <li key={i} class="field" data-hidden={i}>
            <span>LED</span>
            <NumberInput field="hidden-first" value={r[0]} min={0} max={s.leds.length - 1} onChange={(v) => setHidden(p.hidden.map((x, k): Run => (k === i ? [v, x[1]] : x)))} />
            <span>×</span>
            <NumberInput field="hidden-count" value={r[1]} min={1} max={s.leds.length} onChange={(v) => setHidden(p.hidden.map((x, k): Run => (k === i ? [x[0], v] : x)))} />
            <button class="close" title="Remove the stretch" onClick={() => setHidden(p.hidden.filter((_, k) => k !== i))}>
              ×
            </button>
          </li>
        ))}
      </ul>
      <div class="actions">
        <button data-action="reset" title="Put the strip's LEDs where the drawing places them" onClick={() => edit(state, strip, drawingPlaces(s))}>
          Reset
        </button>
      </div>
    </div>
  );
}

// The picked anchor's LED and point, and Delete.
export function PlaceProps({ model, state }: { model: Model; state: State }) {
  const strip = placeStrip.value;
  const s = stripOf(model, strip);
  const p = state.places.value[strip];
  if (!s || !p) return null;
  const anchors = sortedAnchors(p);
  const picked = Math.min(pickedAnchor.value, anchors.length - 1);
  const a = anchors[picked];
  if (!a) return null;
  const set = (next: Anchor) => edit(state, strip, { ...p, anchors: anchors.map((x, i) => (i === picked ? next : x)) });
  // an anchor's LED stays between the LEDs of the anchors beside it
  const lowest = picked > 0 ? anchors[picked - 1][0] + 1 : 0;
  const highest = picked + 1 < anchors.length ? anchors[picked + 1][0] - 1 : s.leds.length - 1;
  return (
    <>
      <h3>Anchor</h3>
      <div class="group lights-anchor">
        <label class="field">
          <span>LED</span>
          <NumberInput field="anchor-led" value={a[0]} min={lowest} max={highest} onChange={(v) => set([Math.min(highest, Math.max(lowest, Math.round(v))), a[1], a[2]])} />
        </label>
        <label class="field">
          <span>X mm</span>
          <NumberInput field="anchor-x" value={a[1]} step={0.5} onChange={(v) => set([a[0], round(v), a[2]])} />
        </label>
        <label class="field">
          <span>Y mm</span>
          <NumberInput field="anchor-y" value={a[2]} step={0.5} onChange={(v) => set([a[0], a[1], round(v)])} />
        </label>
        <div class="actions">
          <button
            data-action="delete-anchor"
            disabled={anchors.length <= 2}
            onClick={() => {
              edit(state, strip, { ...p, anchors: anchors.filter((_, i) => i !== picked) });
              pickedAnchor.value = Math.max(0, picked - 1);
            }}
          >
            Delete
          </button>
        </div>
      </div>
    </>
  );
}
