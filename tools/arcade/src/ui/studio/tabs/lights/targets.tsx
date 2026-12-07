// What an effect or a step of a show goes to: every playfield lamp, a lamp or a named group by its
// name, or a strip. A click on the machine names a lamp or a strip, and the names a .lights file
// gives the strips are mapped to the module's targets here.
import type { Item } from "../../../../model/playfield";
import type { Target } from "../../../../sim/lights";
import type { Model } from "../../../../state";

export type TargetRef =
  | { kind: "playfield" }
  | { kind: "lamp"; name: string }
  | { kind: "group"; name: string }
  | { kind: "strip"; target: Target };

export const STRIPS: { target: Target; label: string; file: string }[] = [
  { target: "perimeterLeft", label: "Perimeter left", file: "perimeter_left" },
  { target: "perimeterRight", label: "Perimeter right", file: "perimeter_right" },
  { target: "perimeter", label: "Perimeter", file: "perimeter" },
  { target: "ceiling", label: "Ceiling", file: "ceiling" },
  { target: "ambient", label: "Ambient", file: "ambient" },
];
// the strips of the config's groups a click on the machine picks
const STRIP_TARGETS: Record<string, Target> = {
  perimeter_left: "perimeterLeft",
  perimeter_right: "perimeterRight",
  ceiling: "ceiling",
};

export const stripFile = (t: Target) => STRIPS.find((s) => s.target === t)?.file ?? "";

export const targetLabel = (t: TargetRef) =>
  t.kind === "playfield" ? "Playfield" : t.kind === "strip" ? STRIPS.find((s) => s.target === t.target)!.label : t.name;
export const sameTarget = (a: TargetRef, b: TargetRef) => targetLabel(a) === targetLabel(b) && a.kind === b.kind;
// the value of a target in a list that adds one
export const targetValue = (t: TargetRef) => (t.kind === "playfield" ? "playfield" : t.kind === "strip" ? `strip:${t.target}` : `${t.kind}:${t.name}`);
export function targetFrom(value: string): TargetRef | null {
  if (value === "playfield") return { kind: "playfield" };
  const [kind, name] = [value.slice(0, value.indexOf(":")), value.slice(value.indexOf(":") + 1)];
  if (kind === "strip") return { kind: "strip", target: name as Target };
  if (kind === "lamp" || kind === "group") return { kind, name };
  return null;
}

// the playfield lamp or the strip a click on the machine picked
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

// Shift held while a click on the machine lands adds the part to the targets.
let shiftHeld = false;
export const shiftDown = () => shiftHeld;
export function trackShift(): () => void {
  const track = (e: KeyboardEvent) => (shiftHeld = e.shiftKey);
  window.addEventListener("keydown", track);
  window.addEventListener("keyup", track);
  return () => {
    window.removeEventListener("keydown", track);
    window.removeEventListener("keyup", track);
  };
}

// The list that adds a target: the playfield, the named groups, the lamps and the strips.
export function TargetSelect({ names, groups, onAdd }: { names: string[]; groups: { name: string; size: number }[]; onAdd: (value: string) => void }) {
  return (
    <select
      data-field="target"
      value=""
      onChange={(e) => {
        const el = e.target as HTMLSelectElement;
        onAdd(el.value);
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
  );
}
