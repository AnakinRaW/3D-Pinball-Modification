// The trace of the simulated machine's rules in the Studio: the steps its interpreter took since the
// machine started, the step picked, which the Rules tab shows in the text and the Flow, the values
// watched, the situation a run started from, and the runs saved for the game, each with the outcome
// a run again after a change has to repeat. The runs live in the browser's storage by the game's id.
import { effect, signal } from "@preact/signals";
import { parseRecording, serializeRecording, type Recording } from "../../../../sim/recording";
import { firedIn, hasSituation, hasTrace, momentAt, outcomeOf, sameOutcome, type Outcome, type Situation, type TraceStep } from "../../../../sim/rule-trace";
import { fired, moment } from "../rules/trace-state";

// the steps kept, the newest, which a long run would otherwise grow without end
export const STEPS_KEPT = 5000;

export const steps = signal<TraceStep[]>([]);
// the step the Rules tab shows, by its place in steps, null for none
export const pickedStep = signal<number | null>(null);
export const watched = signal<string[]>([]);
// the situation the run on the machine started from, null for a run from the game's start
export const startedFrom = signal<Situation | null>(null);

// Takes the steps the module took since the last call. Gets how many it took.
export function collect(module: unknown): number {
  if (!hasTrace(module)) return 0;
  const taken = module.ruleTrace();
  if (taken.length) steps.value = [...steps.value, ...taken].slice(-STEPS_KEPT);
  return taken.length;
}

// Forgets the trace, as a fresh machine starts.
export function clearTrace(): void {
  steps.value = [];
  pickedStep.value = null;
  startedFrom.value = null;
  fired.value = null;
  moment.value = null;
}

// Starts the game that runs from a situation. Gets false where the module cannot or no game runs.
export function startHere(module: unknown, situation: Situation): boolean {
  if (!hasSituation(module) || !module.ruleSituation(situation)) return false;
  collect(module);
  steps.value = [];
  startedFrom.value = situation;
  return true;
}

// Shows a step in the Rules tab: the lines of its handlers lit in the file open there, with the
// figures they left, and the Flow as the step left it.
export function showStep(index: number | null, files: Record<string, string>, open: string, targets: Map<string, number>): void {
  pickedStep.value = index;
  const step = index === null ? undefined : steps.value[index];
  if (!step) {
    fired.value = null;
    moment.value = null;
    return;
  }
  fired.value = { path: open, ...firedIn(step, open, files[open] ?? "") };
  moment.value = momentAt(steps.value, index!, targets);
}

// The step a scrubber stands on at a time: the last step at or before it.
export function stepAt(us: number): number | null {
  const list = steps.value;
  let found: number | null = null;
  for (let i = 0; i < list.length && list[i]!.us <= us; ++i) found = i;
  return found;
}

// a run saved for a game: its name, the run, and what it ended with
export interface SavedRun {
  name: string;
  run: Recording;
  outcome: Outcome;
}

// each saved run's result after Re-run, by its name: whether it ended as saved
export const runs = signal<SavedRun[]>([]);
export const results = signal<Map<string, boolean>>(new Map());
export const rerunning = signal(false);

const STORE = "studio-runs:";
const storage = (): Storage | null => {
  try {
    return typeof localStorage?.getItem === "function" ? localStorage : null;
  } catch {
    return null;
  }
};

// Reads the runs saved for a game.
export function loadRuns(gameId: string): void {
  results.value = new Map();
  try {
    const kept = JSON.parse(storage()?.getItem(STORE + gameId) ?? "[]") as { name: string; run: string; outcome: Outcome }[];
    runs.value = kept.flatMap((k) => {
      const read = parseRecording(k.run);
      return "run" in read ? [{ name: k.name, run: read.run, outcome: k.outcome }] : [];
    });
  } catch {
    runs.value = [];
  }
}

function keepRuns(gameId: string): void {
  const out = runs.value.map((r) => ({ name: r.name, run: serializeRecording(r.run), outcome: r.outcome }));
  storage()?.setItem(STORE + gameId, JSON.stringify(out));
}

// Saves the run on the machine under a name, with what its trace ended with. A name taken before is
// replaced.
export function saveRun(gameId: string, name: string, run: Recording): void {
  const saved: SavedRun = { name, run, outcome: outcomeOf(steps.value) };
  runs.value = [...runs.value.filter((r) => r.name !== name), saved];
  keepRuns(gameId);
}

export function removeRun(gameId: string, name: string): void {
  runs.value = runs.value.filter((r) => r.name !== name);
  keepRuns(gameId);
}

// Runs every saved run again and notes whether each ends as it was saved. play() plays a run to its
// end on a fresh machine and gets its module, null where it did not run.
export async function rerunAll(play: (run: Recording) => Promise<unknown>): Promise<void> {
  rerunning.value = true;
  results.value = new Map();
  try {
    for (const r of runs.value) {
      clearTrace();
      const module = await play(r.run);
      if (module === null || !hasTrace(module)) continue;
      collect(module);
      results.value = new Map(results.value).set(r.name, sameOutcome(outcomeOf(steps.value), r.outcome));
    }
  } finally {
    rerunning.value = false;
  }
}

// The trace follows the machine: a fresh one starts an empty trace. The machine running as the panel
// opens keeps its trace.
export function followMachine(machine: { value: unknown; peek(): unknown }): () => void {
  let last: unknown = machine.peek();
  return effect(() => {
    const m = machine.value;
    if (m !== last) clearTrace();
    last = m;
  });
}
