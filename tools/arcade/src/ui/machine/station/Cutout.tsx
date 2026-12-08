// A part of the machine's drawing cut to the box around a few of its parts, for a device's page and
// its tile on the Devices page. A part can turn as the device reports, such as the sea lion on its
// rod, and the children draw over the drawing in its millimeters, such as a beam or a glow.
import type { ComponentChildren } from "preact";
import { useEffect, useMemo, useRef } from "preact/hooks";
import { prepareSvg } from "../../Drawing";
import { machineModel } from "../drawing";

export type Box = [number, number, number, number];

// The box around parts of the drawing, a margin on every side, in the drawing's millimeters.
export function boxAround(ids: string[], margin: number): Box | null {
  const model = machineModel.value;
  if (!model) return null;
  const points = ids.flatMap((id) => {
    const item = model.pf.items.get(id);
    return item && "point" in item ? [item.point] : [];
  });
  if (points.length === 0) return null;
  const xs = points.map((p) => p[0]);
  const ys = points.map((p) => p[1]);
  const x = Math.min(...xs) - margin;
  const y = Math.min(...ys) - margin;
  return [x, y, Math.max(...xs) + margin - x, Math.max(...ys) + margin - y];
}

// Gets where a part of the drawing sits, null without the drawing or the part.
export function pointOf(id: string): [number, number] | null {
  const item = machineModel.value?.pf.items.get(id);
  return item && "point" in item ? item.point : null;
}

export function Cutout(props: {
  box: Box | null;
  name: string;
  turn?: { id: string; degrees: number }; // a part turned about its anchor, past its place in the drawing
  children?: ComponentChildren;
}) {
  const { box, turn } = props;
  const model = machineModel.value;
  const host = useRef<HTMLDivElement>(null);
  const markup = useMemo(
    () => (model && box ? { __html: prepareSvg(model.svg).replace(/(<svg[^>]*?)\sviewBox="[^"]*"/, `$1 viewBox="${box.join(" ")}"`) } : null),
    [model, box?.join(" ")],
  );
  useEffect(() => {
    if (!turn) return;
    const el = host.current?.querySelector(`[id="${turn.id}"]`);
    if (!el) return;
    // the drawing's transform places the part, and the turn follows it about the part's anchor
    const base = el.getAttribute("data-base-transform") ?? el.getAttribute("transform") ?? "";
    el.setAttribute("data-base-transform", base);
    el.setAttribute("transform", `${base} rotate(${turn.degrees})`);
  }, [markup, turn?.id, turn?.degrees]);
  if (!box || !markup) return <div class="station-cutout empty">–</div>;
  const [x, y, w, h] = box;
  return (
    <div class="station-cutout" data-cutout={props.name} style={{ aspectRatio: `${w} / ${h}` }} ref={host}>
      <div class="station-cutout-drawing" dangerouslySetInnerHTML={markup} />
      <svg class="station-cutout-over" viewBox={`${x} ${y} ${w} ${h}`} preserveAspectRatio="xMidYMid meet">
        {props.children}
      </svg>
    </div>
  );
}
