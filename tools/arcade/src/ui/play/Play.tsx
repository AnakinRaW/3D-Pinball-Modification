// The play view: a game of the firmware played on the simulated machine. The machine shows in 3D or as
// the drawing with the ball of virtual play, its display beside it takes the finger as the touch panel,
// and the keys work the flippers, the plunger and a shove of the cabinet, with the machine off as well.
// A ball lies on the plunger from the start. Start switches the machine on afresh, which starts the game
// on the ball where it lies. The game records as a run, which
// saves for Replays. The view runs on the machine, the clock and the ball of the studio's Simulate tab,
// at real time and without the studio's tools. The side column wears the look of the machine's screens.
import { useEffect, useRef } from "preact/hooks";
import { serializeRecording, RUN_EXTENSION } from "../../sim/recording";
import { SCREEN_HEIGHT, SCREEN_WIDTH, TouchInput, screenPoint, type ScreenModule } from "../../sim/screen";
import type { Model, State } from "../../state";
import { MachineStage } from "../studio/MachineStage";
import { drawScreen } from "../studio/tabs/screens/ScreenPanel";
import { useHandKeys } from "../studio/tabs/simulate/BallPanel";
import { BALL_TEMPOS, KEYS, ball, ballOn, ballTempo, plungerPull, setBallTempo, setVirtualMode, shown, virtualMode } from "../studio/tabs/simulate/ball-state";
import { seaLionTurn, useMachineClock } from "../studio/tabs/simulate/Simulate";
import { currentRun, flashed, lastRun, machine, paused, power, powerOff, powerOn, pulled, recording, replay, screenShown, speed, virtualScore } from "../studio/tabs/simulate/simulate-state";
import "./play.css";

// the keys that pause and go on
const PAUSE_KEYS = ["KeyP", "Escape"];
// how a key's code reads on the legend
const KEY_NAMES: Record<string, string> = {
  ShiftLeft: "Left Shift",
  ShiftRight: "Right Shift",
  Slash: "/",
  ArrowLeft: "←",
  ArrowRight: "→",
  ArrowDown: "↓",
  Escape: "Esc",
};
const keyName = (code: string) => KEY_NAMES[code] ?? code.replace(/^Key/, "");
const LEGEND: { label: string; codes: string[] }[] = [
  { label: "Left flipper", codes: KEYS.left },
  { label: "Right flipper", codes: KEYS.right },
  { label: "Launch, hold and let go", codes: KEYS.launch },
  { label: "Nudge", codes: KEYS.nudge },
  { label: "Pause", codes: PAUSE_KEYS },
];

// Starts a game: the machine switched on afresh at real time, which starts the game picked in the Games view.
async function start(model: Model): Promise<void> {
  powerOff();
  speed.value = 1;
  paused.value = false;
  await powerOn(model);
}

// Hands the browser the game's run as a file to save.
function saveRun(): void {
  const run = currentRun();
  if (!run) return;
  const url = URL.createObjectURL(new Blob([serializeRecording(run)], { type: "application/json" }));
  const a = document.createElement("a");
  a.href = url;
  a.download = `${run.game}${RUN_EXTENSION}`;
  a.click();
  URL.revokeObjectURL(url);
}

// The machine's display, drawn each frame it changes, taking the finger as its touch panel where touch
// is on.
export function PlayDisplay({ module, touch = true }: { module: ScreenModule; touch?: boolean }) {
  const canvas = useRef<HTMLCanvasElement>(null);
  const input = useRef<TouchInput | null>(null);
  useEffect(() => {
    input.current = touch ? new TouchInput(module) : null;
    const ctx = canvas.current?.getContext("2d") ?? null;
    let shownRectangles = -1;
    let frame = 0;
    const tick = () => {
      const rectangles = module.screenRectangles();
      if (rectangles !== shownRectangles && ctx) {
        shownRectangles = rectangles;
        drawScreen(ctx, module);
      }
      // the screen's own logs, which the studio shows, are read so they do not pile up
      module.screenEvents();
      module.screenFrames();
      frame = requestAnimationFrame(tick);
    };
    frame = requestAnimationFrame(tick);
    return () => {
      cancelAnimationFrame(frame);
      input.current?.release();
    };
  }, [module, touch]);
  const at = (e: PointerEvent) => screenPoint(e.clientX, e.clientY, (e.currentTarget as HTMLCanvasElement).getBoundingClientRect());
  return (
    <canvas
      ref={canvas}
      class="play-screen"
      data-testid="play-screen"
      width={SCREEN_WIDTH}
      height={SCREEN_HEIGHT}
      onPointerDown={(e) => {
        if (!input.current?.down(e.pointerId, at(e))) return;
        (e.currentTarget as HTMLCanvasElement).setPointerCapture?.(e.pointerId);
        e.preventDefault();
      }}
      onPointerMove={(e) => input.current?.move(e.pointerId, at(e))}
      onPointerUp={(e) => input.current?.up(e.pointerId)}
      onPointerCancel={(e) => input.current?.up(e.pointerId)}
      onLostPointerCapture={(e) => input.current?.up(e.pointerId)}
    />
  );
}

export function PlayView({ model, state }: { model: Model; state: State }) {
  useMachineClock(model, state);
  useHandKeys();
  const on = power.value === "on";
  const starting = power.value === "starting";
  const m = machine.value;
  const game = state.game.value;
  const startUs = recording.value?.startUs;

  // a ball lies on the plunger from the start, and the flippers and the plunger work with the machine off
  useEffect(() => {
    if (ball.value === "off" && !replay.value) void ballOn(model);
  }, [on, startUs]);
  // the pause keys, and the machine switched off when the view goes
  useEffect(() => {
    const key = (e: KeyboardEvent) => {
      if (!PAUSE_KEYS.includes(e.code) || e.repeat || power.value !== "on") return;
      paused.value = !paused.value;
      e.preventDefault();
    };
    window.addEventListener("keydown", key);
    return () => {
      window.removeEventListener("keydown", key);
      powerOff();
    };
  }, []);

  const leave = () => {
    powerOff();
    state.view.value = "games";
  };
  const run = recording.value ?? lastRun.value;

  return (
    <main class="play-view">
      <div class="play-machine">
        <MachineStage
          model={model}
          state={state}
          pulled={new Set(pulled.value.keys())}
          flashed={new Set(flashed.value.keys())}
          turned={seaLionTurn()}
          moving={shown}
          screen={screenShown}
        />
        {on && paused.value && (
          <div class="play-paused" data-testid="play-paused">
            <span>Paused</span>
          </div>
        )}
      </div>
      {/* A click leaves no button or switch holding the focus, so Space and Enter stay the plunger's keys. */}
      <aside
        class="play-side"
        onClick={(e) => {
          if (e.detail > 0) requestAnimationFrame(() => (document.activeElement as HTMLElement | null)?.blur());
        }}
      >
        <header class="play-marquee">
          <h2 class="play-title">{game?.title ?? "No game"}</h2>
        </header>
        <div class={`bulbs${on && !paused.value ? " chase" : ""}`} aria-hidden="true" />
        <div class="play-display sunburst">{m && on ? <PlayDisplay module={m} /> : <div class="play-screen dark" data-testid="play-dark" />}</div>
        <div class="play-body">
          <div class="play-actions" role="toolbar" aria-label="Game">
            {/* the simulated card holds the repository's games beside the firmware's, and none of the memory card's */}
            <button class="plate gold" data-action="play-start" disabled={starting || !game || game.source === "card"} onClick={() => void start(model)}>
              <span class="glyph" data-glyph={on ? "restart" : "play"} aria-hidden="true" />
              {on ? "Restart" : starting ? "Starting" : "Start"}
            </button>
            <button class="plate" data-action="play-pause" aria-pressed={paused.value} disabled={!on} onClick={() => (paused.value = !paused.value)}>
              <span class="glyph" data-glyph={paused.value ? "play" : "pause"} aria-hidden="true" />
              {paused.value ? "Go on" : "Pause"}
            </button>
            <button class="plate violet" data-action="play-leave" onClick={leave}>
              <span class="glyph" data-glyph="leave" aria-hidden="true" />
              Leave
            </button>
          </div>
          {power.value === "missing" && <p class="errors">Not built: npm run wasm</p>}
          {ball.value === "missing" && <p class="errors">No surfaces for the ball</p>}
          <div class="play-gauges">
            <div class="play-gauge">
              <span class="play-label">Plunger</span>
              <div
                class="play-plunger"
                role="meter"
                aria-label="Plunger"
                aria-valuemin={0}
                aria-valuemax={1}
                aria-valuenow={plungerPull.value}
                data-testid="play-plunger"
                style={{ "--pull": String(plungerPull.value) }}
              >
                <span class="play-plunger-ball" />
              </div>
            </div>
            {virtualMode.value && (
              <div class="play-score">
                <span class="play-label">Spinner</span>
                <output data-testid="play-virtual-score">{virtualScore.value}</output>
              </div>
            )}
          </div>
          <section class="play-group">
            <h3>Keys</h3>
            <table class="play-keys" data-testid="play-keys">
              <tbody>
                {LEGEND.map((l) => (
                  <tr key={l.label}>
                    <th>{l.label}</th>
                    <td>
                      {l.codes.map((c) => (
                        <kbd key={c}>{keyName(c)}</kbd>
                      ))}
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          </section>
          <section class="play-group">
            <h3>Ball</h3>
            <div class="play-option">
              <span id="play-tempo-label">Speed</span>
              <div class="play-segments" role="group" aria-labelledby="play-tempo-label" data-action="play-tempo">
                {BALL_TEMPOS.map((t) => (
                  <button key={t} data-tempo={String(t)} aria-pressed={ballTempo.value === t} onClick={() => setBallTempo(t)}>
                    {Math.round(t * 100)} %
                  </button>
                ))}
              </div>
            </div>
            <label class="play-option play-switch">
              <span>Spinner points</span>
              <input type="checkbox" role="switch" data-action="play-virtual" checked={virtualMode.value} onChange={(e) => setVirtualMode(e.currentTarget.checked)} />
              <span class="play-switch-track" aria-hidden="true" />
            </label>
          </section>
          <button class="plate quiet play-save" data-action="play-save" disabled={!run} onClick={saveRun}>
            <span class="glyph" data-glyph="save" aria-hidden="true" />
            Save run
          </button>
        </div>
      </aside>
    </main>
  );
}
