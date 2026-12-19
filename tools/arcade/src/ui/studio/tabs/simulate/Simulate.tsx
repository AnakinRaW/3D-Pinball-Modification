// The Simulate tab: the simulated machine. The stage shows the machine in 3D beside its display, a click
// on a part raises what that part's driver reports, and the firmware's host leads the display as on
// the machine. The machine shows what the firmware does: the lamps, the coils that pull, the sensors
// that fired and the sea lion's turn. The ball of virtual play rolls on it, played with the keys. The
// right panel holds the power switch, the setup the game starts in, the run with its clock, the ball
// and the toggle switch.
import { useEffect } from "preact/hooks";
import { ROTOR_STEPS } from "../../../../sim/host";
import { SCREEN_HEIGHT, SCREEN_WIDTH } from "../../../../sim/screen";
import { machineSound } from "../../../../sim/sound";
import type { GameEntry } from "../../../../model/games";
import type { Model, State } from "../../../../state";
import { MachineStage } from "../../MachineStage";
import { ScreenPanel } from "../screens/ScreenPanel";
import { BallPanel } from "./BallPanel";
import { shown } from "./ball-state";
import { RunPanel } from "./RunPanel";
import { SetupPanel } from "./SetupPanel";
import { busy, clickPart, flashed, flipToggle, machine, paused, pickChanged, position, power, powerOff, powerOn, pulled, replay, rotor, runMachine, screenShown, speed, stage, toggle } from "./simulate-state";
import "./simulate.css";

const MAX_STEP_MS = 100; // a pass of the clock never runs the machine further, so a hidden tab does not jump
// a pass of the clock runs a live replay at most this far, which takes up the time the fetch of its file
// took in one go
const LIVE_STEP_MS = 5000;
const OFF_SCALE = 2; // the dark display's scale, the display's own at first
// the sea lion's rod in the drawing, mm, as the trailer's runs.py places it
const SEA_LION_PIVOT: [number, number] = [120.43, 169.65];

// The sea lion turned as its last ROTOR_MOVED left it, for the views.
export const seaLionTurn = () => [{ id: "sea-lion", pivot: SEA_LION_PIVOT, radians: (rotor.value / ROTOR_STEPS) * 2 * Math.PI }];

const POWER_LABELS: Record<string, string> = {
  off: "Off",
  starting: "Starting",
  on: "On",
  missing: "Not built: npm run wasm",
  failed: "The machine did not start",
};

// Runs the machine at the clock's pace while Simulate or the play view shows, plays its sound, and
// paints the machine dark while it is off.
export function useMachineClock(model: Model, state: State) {
  useEffect(() => {
    let frame = 0;
    let last = performance.now();
    let carry = 0;
    const tick = (now: number) => {
      const dt = Math.min(now - last, MAX_STEP_MS);
      last = now;
      const m = machine.value;
      if (m && power.value === "on" && !paused.value && !busy.value) {
        carry += dt * speed.value;
        let ms = Math.floor(carry);
        carry -= ms;
        const r = replay.value;
        if (r?.live) {
          // a replay that follows the machine plays to the machine's time, whatever the pace
          ms = Math.min(LIVE_STEP_MS, Math.max(0, Math.floor((r.live.targetUs(now) - position.value) / 1000)));
          carry = 0;
        } else if (r?.run.cut) {
          // a replay cut short plays up to its last entry and no further
          ms = Math.min(ms, Math.max(0, Math.ceil((r.run.lengthUs - position.value) / 1000)));
        }
        if (ms > 0) runMachine(m, ms, model, state);
      }
      machineSound.follow(power.value === "on" ? m : null, paused.value || busy.value, speed.value);
      frame = requestAnimationFrame(tick);
    };
    frame = requestAnimationFrame(tick);
    return () => {
      cancelAnimationFrame(frame);
      machineSound.follow(null, false, 1);
      state.glow.value = null;
    };
  }, []);
  const on = power.value === "on";
  useEffect(() => {
    if (!on) state.glow.value = new Map();
  }, [on]);
  // the game picked at the top left starts the next time the game choice shows
  const picked = state.selectedGame.value;
  useEffect(pickChanged, [picked]);
}

// the display while the machine is off: dark, at the display's size
function DarkDisplay() {
  return (
    <div class="stage screen-stage">
      <div class="screen-area">
        <div class="screen-pane">
          <div class="screen-work">
            <div class="screen-frame">
              <div class="screen-dark" data-testid="screen-dark" style={{ width: `${SCREEN_WIDTH * OFF_SCALE}px`, height: `${SCREEN_HEIGHT * OFF_SCALE}px` }} />
            </div>
          </div>
        </div>
      </div>
    </div>
  );
}

export function SimulateStage({ model, state }: { model: Model; state: State }) {
  useMachineClock(model, state);
  const m = machine.value;
  return (
    <div class="simulate-stage">
      <div class="simulate-machine">
        <MachineStage
          model={model}
          state={state}
          onPart={clickPart}
          pulled={new Set(pulled.value.keys())}
          flashed={new Set(flashed.value.keys())}
          turned={seaLionTurn()}
          moving={shown}
          screen={screenShown}
        />
      </div>
      <div class="simulate-display">{m && power.value === "on" ? <ScreenPanel module={m} /> : <DarkDisplay />}</div>
    </div>
  );
}

// Gets whether the simulated machine holds a game: the firmware's games, the repository's, the
// loader test's and those of the folders the browser may read, which lie on its card.
const simulated = (model: Model, game: GameEntry) =>
  game.source === "firmware" ||
  (game.source === "folder" && !game.locked) ||
  [...model.repoGames, ...model.testGames].some((g) => g.id === game.id);

export function SimulateSide({ model, state }: { model: Model; state: State }) {
  const p = power.value;
  const on = p === "on";
  const game = state.game.value;
  return (
    <div class="simulate-side">
      <section class="card simulate-power">
        <h2>Machine</h2>
        <button
          class={`simulate-switch${on || p === "starting" ? " on" : ""}`}
          data-action="power"
          aria-pressed={on || p === "starting"}
          onClick={() => (on || p === "starting" ? powerOff() : void powerOn(model))}
        >
          {on || p === "starting" ? "Switch off" : "Switch on"}
        </button>
        <dl class="simulate-readout">
          <dt>Power</dt>
          <dd data-testid="power">{POWER_LABELS[p] ?? p}</dd>
          <dt>Screen</dt>
          <dd data-testid="stage">{on ? stage.value || "–" : "–"}</dd>
          <dt>Game</dt>
          <dd data-testid="simulate-game">{game ? `${game.title}${simulated(model, game) ? "" : " · not in the repository"}` : "–"}</dd>
        </dl>
      </section>
      <SetupPanel state={state} />
      <RunPanel model={model} state={state} />
      <BallPanel model={model} />
      <section class="card simulate-inputs">
        <h2>Inputs</h2>
        <button class={`simulate-toggle${toggle.value ? " on" : ""}`} data-action="toggle" aria-pressed={toggle.value === 1} disabled={!on || !!replay.value} onClick={flipToggle}>
          Toggle switch · {toggle.value}
        </button>
      </section>
    </div>
  );
}
