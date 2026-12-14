// The Ball card of the Simulate tab: the switch that puts the ball of virtual play on the machine, the
// virtual mode, the hands as buttons beside their keys, the plunger's pull and the virtual score. The
// keys work while Simulate shows and the focus lies outside a field.
import { useEffect } from "preact/hooks";
import type { Model } from "../../../../state";
import { BALL_TEMPOS, KEYS, ball, ballOff, ballOn, ballTempo, hand, inPlay, keyHand, lostBalls, plungerPull, setBallTempo, setVirtualMode, virtualMode } from "./ball-state";
import { replay, virtualScore } from "./simulate-state";

const BALL_LABELS: Record<string, string> = { off: "Off", loading: "Loading", on: "In play", missing: "No surfaces" };
const HANDS: { hand: keyof typeof KEYS; label: string }[] = [
  { hand: "left", label: "Left flipper" },
  { hand: "launch", label: "Launch" },
  { hand: "right", label: "Right flipper" },
  { hand: "nudge", label: "Nudge" },
];
// a key's name for a button's title
const keyName = (code: string) => code.replace(/^Key/, "").replace(/^Arrow/, "Arrow ");

// Takes the hands' keys while the ball is in play. A key held down repeats, which works no hand twice.
export function useHandKeys() {
  useEffect(() => {
    const field = (e: KeyboardEvent) => e.target instanceof HTMLElement && e.target.closest("input, textarea, select, [contenteditable]");
    const on = (down: boolean) => (e: KeyboardEvent) => {
      const which = keyHand(e.code);
      if (!which || field(e) || (down && e.repeat)) return;
      if (hand(which, down)) e.preventDefault();
    };
    const down = on(true);
    const up = on(false);
    window.addEventListener("keydown", down);
    window.addEventListener("keyup", up);
    return () => {
      window.removeEventListener("keydown", down);
      window.removeEventListener("keyup", up);
      ballOff();
    };
  }, []);
}

export function BallPanel({ model }: { model: Model }) {
  useHandKeys();
  const b = ball.value;
  const on = b === "on" || b === "loading";
  const can = !replay.value;
  return (
    <section class="card simulate-ball">
      <h2>Ball</h2>
      <button
        class={`simulate-switch${on ? " on" : ""}`}
        data-action="ball"
        aria-pressed={on}
        disabled={!can && !on}
        onClick={() => (on ? ballOff() : void ballOn(model))}
      >
        {on ? "Take the ball off" : "Put a ball on"}
      </button>
      <div class="simulate-hands">
        {HANDS.map((h) => (
          <button
            key={h.hand}
            data-hand={h.hand}
            title={KEYS[h.hand].map(keyName).join(" · ")}
            disabled={!inPlay.value}
            onPointerDown={() => hand(h.hand, true)}
            onPointerUp={() => hand(h.hand, false)}
            onPointerLeave={() => h.hand !== "nudge" && hand(h.hand, false)}
          >
            {h.label}
          </button>
        ))}
      </div>
      <label class="simulate-virtual">
        Ball speed
        <select data-action="ball-tempo" value={String(ballTempo.value)} onChange={(e) => setBallTempo(Number((e.currentTarget as HTMLSelectElement).value))}>
          {BALL_TEMPOS.map((t) => (
            <option key={t} value={String(t)}>
              {Math.round(t * 100)} %
            </option>
          ))}
        </select>
      </label>
      <label class="simulate-virtual">
        <input type="checkbox" data-action="virtual" checked={virtualMode.value} onChange={(e) => setVirtualMode(e.currentTarget.checked)} />
        Virtual mode
      </label>
      <dl class="simulate-readout">
        <dt>Ball</dt>
        <dd data-testid="ball-state">{BALL_LABELS[b] ?? b}</dd>
        <dt>Plunger</dt>
        <dd>
          <meter data-testid="plunger" min={0} max={1} value={plungerPull.value} />
        </dd>
        <dt>Virtual score</dt>
        <dd data-testid="virtual-score">{virtualScore.value}</dd>
        {lostBalls.value > 0 && (
          <>
            <dt>Put back</dt>
            <dd data-testid="lost-balls">{lostBalls.value}</dd>
          </>
        )}
      </dl>
    </section>
  );
}
