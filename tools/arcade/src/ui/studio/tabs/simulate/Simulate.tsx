// The Simulate tab: the simulated machine. The stage shows the machine in 3D beside its display, a click
// on a part raises what that part's driver reports, and the firmware's host leads the display as on
// the machine. The right panel holds the power switch, the toggle switch and the lights' brightness.
import { useEffect } from "preact/hooks";
import { SCREEN_HEIGHT, SCREEN_WIDTH } from "../../../../sim/screen";
import type { Model, State } from "../../../../state";
import { MachineStage } from "../../MachineStage";
import { LightsBrightness } from "../lights/Lights";
import { ScreenPanel } from "../screens/ScreenPanel";
import { clickPart, flipToggle, machine, pickChanged, power, powerOff, powerOn, pulled, runMachine, stage, toggle } from "./simulate-state";
import "./simulate.css";

const MAX_STEP_MS = 100; // a pass of the clock never runs the machine further, so a hidden tab does not jump
const OFF_SCALE = 2; // the dark display's scale, the display's own at first

const POWER_LABELS: Record<string, string> = {
  off: "Off",
  starting: "Starting",
  on: "On",
  missing: "Not built: npm run wasm",
  failed: "The machine did not start",
};

// Runs the machine in real time while Simulate shows, and paints the machine dark while it is off.
function useSimulateClock(model: Model, state: State) {
  useEffect(() => {
    let frame = 0;
    let last = performance.now();
    let carry = 0;
    const tick = (now: number) => {
      const dt = Math.min(now - last, MAX_STEP_MS);
      last = now;
      const m = machine.value;
      if (m && power.value === "on") {
        carry += dt;
        const ms = Math.floor(carry);
        carry -= ms;
        if (ms > 0) runMachine(m, ms, model, state);
      }
      frame = requestAnimationFrame(tick);
    };
    frame = requestAnimationFrame(tick);
    return () => {
      cancelAnimationFrame(frame);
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
  useSimulateClock(model, state);
  const m = machine.value;
  return (
    <div class="simulate-stage">
      <div class="simulate-machine">
        <MachineStage model={model} state={state} onPart={clickPart} pulled={new Set(pulled.value.keys())} />
      </div>
      <div class="simulate-display">{m && power.value === "on" ? <ScreenPanel module={m} /> : <DarkDisplay />}</div>
    </div>
  );
}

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
          <dd data-testid="simulate-game">{game ? `${game.title}${game.source === "firmware" ? "" : " · not in the firmware"}` : "–"}</dd>
        </dl>
      </section>
      <section class="card simulate-inputs">
        <h2>Inputs</h2>
        <button class={`simulate-toggle${toggle.value ? " on" : ""}`} data-action="toggle" aria-pressed={toggle.value === 1} disabled={!on} onClick={flipToggle}>
          Toggle switch · {toggle.value}
        </button>
      </section>
      <LightsBrightness model={model} module={on ? machine.value : null} />
    </div>
  );
}
