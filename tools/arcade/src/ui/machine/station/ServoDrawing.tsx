// The separator's servo drawn flat from its CAD model, seen along its shaft: the SER0049 and the horn
// lying level at the servo's start and turning up toward its end at the servo's speed.
// servo-drawing.ts holds the outlines, which scripts/servo-drawing.py traces from the model.
import { useEffect, useRef } from "preact/hooks";
import { BOX, HORN, HORN_REACH, SERVO, SHAFT, TOP } from "./servo-drawing";

const DEFAULT_SPEED_DEG_S = 90; // the turn's speed until the machine names the servo's
const ROOM_MM = 1.5; // the room around the horn's sweep in the view
// the view: the bodies and the half circle the horn sweeps above them
const VIEW_LEFT = BOX[0];
const VIEW_TOP = Math.min(BOX[1], SHAFT.y - HORN_REACH - ROOM_MM);
const VIEW_RIGHT = Math.max(BOX[2], SHAFT.x + HORN_REACH + ROOM_MM);
const VIEW_BOTTOM = BOX[3];
const SWEEP_R = HORN_REACH + 0.6;

// Gets how far the horn stands above level: 0 at the start, the span from the start to the end at
// the end, null while the machine names neither.
export function hornDegrees(atEnd: boolean | null, start: number | null, end: number | null): number | null {
  if (atEnd === null || start === null || end === null) return null;
  return atEnd ? end - start : 0;
}

// a point on the sweep's circle at an angle above level, in the drawing's frame with y pointing down
function onSweep(degrees: number, r = SWEEP_R): [number, number] {
  const a = (degrees * Math.PI) / 180;
  return [SHAFT.x + r * Math.cos(a), SHAFT.y - r * Math.sin(a)];
}

// Shows the servo with its horn at an angle above level, turning there at a speed, and the span it
// travels when the machine names it. Null for the angle keeps the horn level.
export function ServoDrawing({ degrees, spanDeg, speedDegS }: { degrees: number | null; spanDeg?: number | null; speedDegS: number | null }) {
  const horn = useRef<SVGGElement>(null);
  const shown = useRef(degrees ?? 0);
  const target = degrees ?? 0;
  const speed = speedDegS && speedDegS > 0 ? speedDegS : DEFAULT_SPEED_DEG_S;

  useEffect(() => {
    let frame = 0;
    let last = performance.now();
    const turn = (deg: number) => horn.current?.setAttribute("transform", `rotate(${-deg} ${SHAFT.x} ${SHAFT.y})`);
    const step = () => {
      const now = performance.now();
      const most = (speed * (now - last)) / 1000;
      last = now;
      const left = target - shown.current;
      shown.current = Math.abs(left) <= most ? target : shown.current + Math.sign(left) * most;
      turn(shown.current);
      frame = shown.current === target ? 0 : requestAnimationFrame(step);
    };
    turn(shown.current);
    if (shown.current !== target) frame = requestAnimationFrame(step);
    return () => frame && cancelAnimationFrame(frame);
  }, [target, speed]);

  const span = spanDeg ?? null;
  const [ex, ey] = onSweep(span ?? 0);
  const [sx, sy] = onSweep(0);
  return (
    <svg
      class="station-servo-drawing"
      viewBox={`${VIEW_LEFT} ${VIEW_TOP} ${VIEW_RIGHT - VIEW_LEFT} ${VIEW_BOTTOM - VIEW_TOP}`}
      data-servo-angle={degrees ?? ""}
      role="img"
      aria-label="Servo"
    >
      {span !== null && span > 0 && (
        <g class="sweep">
          <path d={`M${SHAFT.x} ${SHAFT.y}L${sx} ${sy}A${SWEEP_R} ${SWEEP_R} 0 ${span > 180 ? 1 : 0} 0 ${ex} ${ey}Z`} />
          <line class="end" x1={SHAFT.x} y1={SHAFT.y} x2={ex} y2={ey} />
        </g>
      )}
      <path class="servo" d={SERVO} fill-rule="evenodd" />
      <path class="top" d={TOP} />
      <g ref={horn}>
        <path class="horn" d={HORN} fill-rule="evenodd" />
        <circle class="screw" cx={SHAFT.x} cy={SHAFT.y} r="1.1" />
      </g>
    </svg>
  );
}
