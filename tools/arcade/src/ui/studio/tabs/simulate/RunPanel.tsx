// The run's card in the Simulate tab: the clock with play, pause, a single pass and the pace, the
// game's time, the run being recorded with its save, and a saved run opened to play back, with the
// seek bar over its length.
import { useRef, useState } from "preact/hooks";
import { parseRecording, RUN_EXTENSION, serializeRecording } from "../../../../sim/recording";
import { SPEEDS } from "../../../../sim/run";
import type { Model, State } from "../../../../state";
import { busy, currentRun, lastRun, machine, paused, playRun, position, power, recording, replay, runMachine, seek, speed } from "./simulate-state";

// the seek bar's step, in µs
const SEEK_STEP_US = 10_000;

// Gets a time in µs as seconds with tenths.
const seconds = (us: number) => `${(us / 1e6).toFixed(1)} s`;

// Hands the browser a run as a file to save.
function download(text: string, name: string): void {
  const url = URL.createObjectURL(new Blob([text], { type: "application/json" }));
  const a = document.createElement("a");
  a.href = url;
  a.download = name;
  a.click();
  URL.revokeObjectURL(url);
}

export function RunPanel({ model, state }: { model: Model; state: State }) {
  const [problem, setProblem] = useState<string | null>(null);
  const picker = useRef<HTMLInputElement>(null);
  const on = power.value === "on";
  const r = replay.value;
  const rec = recording.value;
  const saved = rec ?? lastRun.value;

  const save = () => {
    const run = currentRun();
    if (run) download(serializeRecording(run), `${run.game}${RUN_EXTENSION}`);
  };
  const open = async (e: Event) => {
    const input = e.currentTarget as HTMLInputElement;
    const file = input.files?.[0];
    input.value = "";
    if (!file) return;
    const read = parseRecording(await file.text());
    if ("error" in read) {
      setProblem(`${file.name}: ${read.error}`);
      return;
    }
    setProblem(await playRun(read.run));
    paused.value = false;
  };
  const stepOnce = () => {
    const m = machine.value;
    if (m) runMachine(m, 1, model, state);
  };

  return (
    <section class="card simulate-run">
      <h2>Run</h2>
      <div class="simulate-transport" role="toolbar" aria-label="Clock">
        <button data-action="pause" aria-pressed={paused.value} disabled={!on} onClick={() => (paused.value = !paused.value)}>
          {paused.value ? "Play" : "Pause"}
        </button>
        <button data-action="step" disabled={!on || !paused.value} onClick={stepOnce} title="One pass">
          +1 ms
        </button>
        <select data-action="speed" aria-label="Pace" value={String(speed.value)} onChange={(e) => (speed.value = Number((e.currentTarget as HTMLSelectElement).value))}>
          {SPEEDS.map((s) => (
            <option key={s} value={String(s)}>
              {s}×
            </option>
          ))}
        </select>
      </div>
      {r && (
        <input
          class="simulate-seek"
          data-action="seek"
          type="range"
          min={0}
          max={r.run.lengthUs}
          step={SEEK_STEP_US}
          value={position.value}
          disabled={busy.value}
          aria-label="Seek"
          onChange={(e) => void seek(Number((e.currentTarget as HTMLInputElement).value), model, state)}
        />
      )}
      <dl class="simulate-readout">
        <dt>Run</dt>
        <dd data-testid="run-mode">{r ? `Playback · ${r.run.game}` : rec ? "Recording" : "–"}</dd>
        <dt>Time</dt>
        <dd data-testid="run-time">{r ? `${seconds(position.value)} / ${seconds(r.run.lengthUs)}` : rec ? seconds(position.value) : "–"}</dd>
        <dt>Events</dt>
        <dd data-testid="run-events">{r ? r.run.events.length : rec ? rec.events : (lastRun.value?.events.length ?? "–")}</dd>
      </dl>
      <div class="simulate-files">
        <button data-action="save-run" disabled={!saved} onClick={save}>
          Save run
        </button>
        <button data-action="open-run" disabled={busy.value} onClick={() => picker.current?.click()}>
          Open run
        </button>
        <input ref={picker} data-testid="run-file" type="file" accept={`${RUN_EXTENSION},application/json`} hidden onChange={(e) => void open(e)} />
      </div>
      {problem && <p class="simulate-problem">{problem}</p>}
    </section>
  );
}
