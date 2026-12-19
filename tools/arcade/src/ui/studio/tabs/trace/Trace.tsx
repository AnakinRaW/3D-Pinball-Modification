// The trace of the simulated machine's rules in the Studio's Simulate tab: the players, the modes
// that run with the time they have left and the values watched, the steps newest first with the
// handlers each ran, the situation a run starts from, and the game's saved runs with their result
// after Re-run all. A step picked opens its handler in the Rules tab, whose scrubber walks the steps
// with the text and the Flow following.
import "./trace.css";
import { Fragment } from "preact";
import { useEffect, useState } from "preact/hooks";
import type { Model, State } from "../../../../state";
import type { Recording } from "../../../../sim/recording";
import { clockOf, figureOf, hasSituation, situationText, type TraceStep } from "../../../../sim/rule-trace";
import { tab } from "../../state";
import { checked } from "../rules/check";
import { flowOf } from "../rules/flow";
import { openAt, openPath, stageView } from "../rules/rules-state";
import { workspace } from "../rules/workspace";
import { currentRun, machine, playRun, seek } from "../simulate/simulate-state";
import {
  collect,
  followMachine,
  loadRuns,
  pickedStep,
  removeRun,
  rerunAll,
  rerunning,
  results,
  runs,
  saveRun,
  showStep,
  startedFrom,
  startHere,
  stepAt,
  steps,
  watched,
} from "./trace-state";

// how often the panel takes the machine's new steps, ms
const COLLECT_MS = 100;

// Gets each count's target in the Flow of the game the Rules tab edits, by its step's id.
function targets(): Map<string, number> {
  const rules = checked.value?.rules;
  const out = new Map<string, number>();
  if (rules) for (const s of flowOf(rules).steps) if (s.target !== null) out.set(s.id, s.target);
  return out;
}

// Shows a step in the Rules tab, with the file of its first handler open at the handler's key. A
// game without files in the Studio, such as the firmware's, has no Rules to show, so its step is
// picked in the list.
export function openStep(index: number): void {
  const step = steps.value[index];
  const h = step?.handlers[0];
  if (!workspace.value) {
    showStep(index, {}, "", new Map());
    return;
  }
  if (h) openAt(h.file, h.line);
  tab.value = "rules";
  stageView.value = "flow";
  showStep(index, workspace.value.files, h?.file ?? openPath.value, targets());
}

const last = (list: TraceStep[]) => list.at(-1)?.state ?? null;

// The game as the newest step left it: the players, the modes that run and the values watched.
export function TraceGame({ state }: { model: Model; state: State }) {
  const now = last(steps.value);
  const game = state.game.value;
  useEffect(() => followMachine(machine), []);
  useEffect(() => {
    if (game) loadRuns(game.id);
  }, [game?.id]);
  const names = Object.keys(now?.values ?? {}).filter((n) => !watched.value.includes(n)).sort();
  return (
    <section class="trace-game">
      {now && (
        <>
          <h3>Players</h3>
          <ul class="trace-rows" data-list="players">
            {now.scores.map((s, i) => (
              <li key={i} class={i === now.player ? "on" : ""}>
                <span>
                  {i === now.player ? "▸ " : ""}Player {i + 1}
                </span>
                <span class="num">{figureOf(s)}</span>
              </li>
            ))}
          </ul>
          <h3>Modes</h3>
          <ul class="trace-modes" data-list="modes">
            {now.modes.map((m) => (
              <li key={m.name}>
                <span class="rules-pr">{m.priority}</span>
                <span class="grow">{m.name}</span>
                {m.leftMs !== null && <span class="num amber">{(m.leftMs / 1000).toFixed(1)} s</span>}
              </li>
            ))}
          </ul>
        </>
      )}
      <h3>Watch</h3>
      <ul class="trace-rows mono" data-list="watch">
        {watched.value.map((n) => (
          <li key={n}>
            <span class="grow">{n}</span>
            <span class="num amber">{typeof now?.values[n] === "number" ? figureOf(now.values[n] as number) : (now?.values[n] ?? "")}</span>
            <button class="trace-x" data-unwatch={n} onClick={() => (watched.value = watched.value.filter((w) => w !== n))}>
              ×
            </button>
          </li>
        ))}
      </ul>
      {names.length > 0 && (
        <select
          data-action="watch"
          value=""
          onChange={(e) => {
            const v = (e.currentTarget as HTMLSelectElement).value;
            if (v) watched.value = [...watched.value, v];
          }}
        >
          <option value="">+ watch</option>
          {names.map((n) => (
            <option key={n} value={n}>
              {n}
            </option>
          ))}
        </select>
      )}
    </section>
  );
}

// The start from a situation and the game's saved runs.
export function TraceRuns(panel: { model: Model; state: State }) {
  return (
    <section class="trace-game">
      <StartFrom />
      <SavedRuns {...panel} />
    </section>
  );
}

// Simulate's left panel: the game as the newest step left it, the start and the saved runs.
export function TraceLeft(panel: { model: Model; state: State }) {
  return (
    <aside class="list studio-controls trace-left">
      <TraceGame {...panel} />
      <TraceRuns {...panel} />
    </aside>
  );
}

// The situation a run starts from: the ball and the values watched.
function StartFrom() {
  const now = last(steps.value);
  const [ball, setBall] = useState("1");
  const [values, setValues] = useState<Record<string, string>>({});
  const m = machine.value;
  const go = () => {
    const given: Record<string, number | string> = {};
    for (const n of watched.value) {
      const v = values[n] ?? String(now?.values[n] ?? "");
      given[n] = v !== "" && !Number.isNaN(Number(v)) ? Number(v) : v;
    }
    startHere(m, { ball: Number(ball) || 1, values: given });
  };
  return (
    <>
      <h3>Start from</h3>
      <div class="trace-fields">
        <label>Ball</label>
        <input data-field="ball" type="number" min={1} value={ball} onBlur={(e) => setBall((e.currentTarget as HTMLInputElement).value)} />
        {watched.value.map((n) => (
          <Fragment key={n}>
            <label class="mono">{n}</label>
            <input
              data-field={n}
              defaultValue={values[n] ?? String(now?.values[n] ?? "")}
              onBlur={(e) => setValues({ ...values, [n]: (e.currentTarget as HTMLInputElement).value })}
            />
          </Fragment>
        ))}
      </div>
      <button class="small primary" data-action="start-here" disabled={!hasSituation(m)} onClick={go}>
        Start here
      </button>
    </>
  );
}

// The game's saved runs, each marked ✓ where Re-run all ended it as saved and ≠ where not.
function SavedRuns({ model, state }: { model: Model; state: State }) {
  const game = state.game.value;
  const [name, setName] = useState("");
  const run = currentRun();
  const play = async (r: Recording): Promise<unknown> => {
    if ((await playRun(r)) !== null) return null;
    await seek(r.lengthUs, model, state);
    return machine.value;
  };
  return (
    <>
      <h3>Saved runs</h3>
      <ul class="trace-runs" data-list="runs">
        {runs.value.map((r) => {
          const result = results.value.get(r.name);
          return (
            <li key={r.name} data-run={r.name}>
              <span class={`trace-mark ${result === undefined ? "" : result ? "same" : "differs"}`}>{result === undefined ? "" : result ? "✓" : "≠"}</span>
              <button class="link grow" onClick={() => void playRun(r.run)}>
                {r.name}
              </button>
              <button class="trace-x" data-remove-run={r.name} onClick={() => game && removeRun(game.id, r.name)}>
                ×
              </button>
            </li>
          );
        })}
      </ul>
      <div class="trace-save">
        <input data-field="run-name" placeholder="name" value={name} onInput={(e) => setName((e.currentTarget as HTMLInputElement).value)} />
        <button
          class="small"
          data-action="save-run"
          disabled={!run || !game || !name.trim()}
          onClick={() => {
            if (run && game) saveRun(game.id, name.trim(), run);
            setName("");
          }}
        >
          Save run
        </button>
      </div>
      {runs.value.length > 0 && (
        <button class="small" data-action="rerun" disabled={rerunning.value} onClick={() => void rerunAll(play)}>
          Re-run all
        </button>
      )}
    </>
  );
}

// The steps newest first, the step picked or the newest one framed.
export function TraceList() {
  useEffect(() => {
    const id = setInterval(() => collect(machine.value), COLLECT_MS);
    return () => clearInterval(id);
  }, []);
  const list = steps.value;
  const from = startedFrom.value;
  const framed = pickedStep.value ?? list.length - 1;
  if (!list.length && !from) return null;
  return (
    <section class="card trace-list" data-list="trace">
      {list
        .map((s, i) => (
          <button key={i} class={`trace-step${i === framed ? " on" : ""}`} data-step={i} onClick={() => openStep(i)}>
            <div class="trace-head">
              <span class="mono muted">{clockOf(s.us)}</span>
              <span class="rules-ev">{s.event}</span>
            </div>
            {s.handlers.map((h, k) => (
              <div key={k} class="trace-handler">
                <span class="rules-pr">{h.priority}</span>
                <b>{h.mode}</b>
                <span class="rules-ev">{h.event}</span>
                <span class="grow" />
                {h.score > 0 && <span class="num amber">+{figureOf(h.score)}</span>}
              </div>
            ))}
            {s.started.map((m) => (
              <div key={m} class="trace-handler muted">
                {m} started
              </div>
            ))}
          </button>
        ))
        .reverse()}
      {from && <div class="trace-step from mono muted">{`${clockOf(0)} ${situationText(from)}`}</div>}
    </section>
  );
}

// The Rules tab's walk through the trace: back, the time of the step shown, its place on the run,
// and forward.
export function TraceScrubber() {
  const list = steps.value;
  const at = pickedStep.value;
  if (!list.length || at === null) return null;
  const go = (i: number) => {
    const step = list[i];
    if (!step) return;
    const h = step.handlers[0];
    if (h && h.file !== openPath.value) openAt(h.file, h.line);
    showStep(i, workspace.value?.files ?? {}, h?.file ?? openPath.value, targets());
  };
  const end = list.at(-1)!.us;
  return (
    <div class="trace-scrubber" data-testid="scrubber">
      <button class="trace-arrow" data-action="step-back" disabled={at === 0} onClick={() => go(at - 1)}>
        ◀
      </button>
      <span class="mono">{clockOf(list[at]!.us)}</span>
      <input
        type="range"
        min={0}
        max={end}
        value={list[at]!.us}
        onInput={(e) => {
          const i = stepAt(Number((e.currentTarget as HTMLInputElement).value));
          if (i !== null && i !== at) go(i);
        }}
      />
      <button class="trace-arrow" data-action="step-on" disabled={at === list.length - 1} onClick={() => go(at + 1)}>
        ▶
      </button>
    </div>
  );
}
