// The playfield around a device as its page and its tile on the Devices page show it: the sea lion
// turning inside a compass, the drain with its beam and the ball in it, and the bumpers and the
// scoop lighting as they pull.
import { Cutout, boxAround, pointOf, type Box } from "./Cutout";

// the sea lion's cut and its compass, in the drawing's millimeters
const SEA_LION_HALF_MM = 30;
const COMPASS_MM = 18; // the ring's radius, just outside the rotor
const TICK_MM = 2;
const MAJOR_MM = 4;
const LABEL_MM = 25;
const TICKS = Array.from({ length: 36 }, (_, i) => i * 10);
const MARKS = [0, 90, 180, 270];

// Draws the sea lion on its rod turned by its angle, with a compass around it and a pointer at the
// angle. Null shows the sea lion as the drawing places it.
export function SeaLionCut({ tenths }: { tenths: number | null }) {
  const c = pointOf("sea-lion");
  const box: Box | null = c ? [c[0] - SEA_LION_HALF_MM, c[1] - SEA_LION_HALF_MM, 2 * SEA_LION_HALF_MM, 2 * SEA_LION_HALF_MM] : null;
  const degrees = tenths === null ? 0 : tenths / 10;
  return (
    <Cutout box={box} name="sea-lion" turn={{ id: "sea-lion", degrees }}>
      {c && (
        <g class="station-compass" transform={`translate(${c[0]} ${c[1]})`} data-angle={degrees}>
          <circle class="ring" r={COMPASS_MM} />
          {TICKS.map((t) => (
            <line key={t} class={t % 90 ? "tick" : "tick major"} y1={-COMPASS_MM} y2={-COMPASS_MM - (t % 90 ? TICK_MM : MAJOR_MM)} transform={`rotate(${t})`} />
          ))}
          {MARKS.map((m) => {
            const r = (m * Math.PI) / 180;
            return (
              <text key={m} class="mark" x={Math.sin(r) * LABEL_MM} y={-Math.cos(r) * LABEL_MM + 1.1}>
                {m}
              </text>
            );
          })}
          {tenths !== null && <path class="pointer" d={`M0 ${-COMPASS_MM + 0.5} L-2 ${-COMPASS_MM - 4} L2 ${-COMPASS_MM - 4} Z`} transform={`rotate(${degrees})`} />}
        </g>
      )}
    </Cutout>
  );
}

// the drain's cut and its beam
const DRAIN_HALF_W_MM = 24;
const DRAIN_HALF_H_MM = 14;
const BEAM_HALF_MM = 15; // from the drain's middle to the emitter and to the receiver
const POST_W_MM = 3;
const POST_H_MM = 6;
const BALL_MM = 4.5; // the ball's radius, as the drawing draws it

// Draws the drain with the beam across it, the ball in the drain while it breaks the beam.
export function DrainCut({ state }: { state: "clear" | "broken" | "off" }) {
  const c = pointOf("drain");
  const box: Box | null = c ? [c[0] - DRAIN_HALF_W_MM, c[1] - DRAIN_HALF_H_MM, 2 * DRAIN_HALF_W_MM, 2 * DRAIN_HALF_H_MM] : null;
  return (
    <Cutout box={box} name="drain">
      {c && (
        <g class={`station-drain ${state}`} transform={`translate(${c[0]} ${c[1]})`} data-beam={state}>
          <rect class="post" x={-BEAM_HALF_MM - POST_W_MM} y={-POST_H_MM / 2} width={POST_W_MM} height={POST_H_MM} rx="0.8" />
          <rect class="post" x={BEAM_HALF_MM} y={-POST_H_MM / 2} width={POST_W_MM} height={POST_H_MM} rx="0.8" />
          {state === "clear" && <line class="ray" x1={-BEAM_HALF_MM} x2={BEAM_HALF_MM} />}
          {state === "broken" && (
            <>
              <line class="ray cut" x1={-BEAM_HALF_MM} x2={-BALL_MM} />
              <circle class="ball" r={BALL_MM} />
            </>
          )}
        </g>
      )}
    </Cutout>
  );
}

// the bumpers' cut: the three bumpers and the scoop, in the coils' order
const COIL_PARTS = ["bumper-1", "bumper-2", "bumper-3", "ball-scoop"];
const SOLENOIDS_MARGIN_MM = 15;
const BUMPER_MM = 12; // a bumper's radius, the skirt's
const SCOOP_MM = 6;

// Draws the bumpers and the scoop. A part flashes each time its coil pulls, a bumper glows while a
// ball touches its contact, and a dashed ring marks a bumper whose contact is armed.
export function SolenoidsCut({ hits, contacts, armed }: { hits: (number | null)[]; contacts: boolean[]; armed: boolean }) {
  const box = boxAround(COIL_PARTS, SOLENOIDS_MARGIN_MM);
  return (
    <Cutout box={box} name="solenoids">
      {COIL_PARTS.map((id, i) => {
        const p = pointOf(id);
        if (!p) return null;
        const r = i < 3 ? BUMPER_MM : SCOOP_MM;
        const n = hits[i] ?? 0;
        return (
          <g key={id} class="station-coil-cut" transform={`translate(${p[0]} ${p[1]})`} data-coil-cut={i}>
            {contacts[i] && <circle class="touch" r={r} />}
            {armed && i < 3 && <circle class="armed" r={r + 1.5} />}
            {n > 0 && <circle key={n} class="flash" r={r} data-hits={n} />}
          </g>
        );
      })}
    </Cutout>
  );
}
