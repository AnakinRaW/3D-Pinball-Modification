// The trace of a game's rules in a simulated run: each event the interpreter took, the handlers it
// ran with their places in the game's files, and the game as it stood afterwards. The interpreter's
// watch of the rules hands the steps over, one call at a time, and a run that started from a
// situation takes its ball and its values from the Studio.

// a handler the interpreter ran for an event
export interface TraceHandler {
  mode: string;
  priority: number;
  event: string; // the handler's key, such as "group.ramps.collected"
  file: string; // the mode's file, such as "modes/comet.yml"
  line: number; // the line of the handler's key, counted from 1
  score: number; // the points its actions scored
}

// a mode that runs, with the time it has left, null for one without a timeout
export interface TraceMode {
  name: string;
  priority: number;
  leftMs: number | null;
}

// the game after a step
export interface TraceState {
  player: number; // the player whose turn it is, from 0
  ball: number; // the ball that player plays, from 1
  scores: number[];
  modes: TraceMode[];
  values: Record<string, number | string>; // the variables of the player whose turn it is
  counts: Record<string, number>; // each count by its mode and name, such as "comet.comets"
}

// an event the interpreter took
export interface TraceStep {
  us: number; // the game's time in µs since it started
  event: string; // such as "ramp_passed:2"
  handlers: TraceHandler[];
  started: string[]; // the modes the step started
  ended: string[]; // the modes the step ended
  state: TraceState;
}

// where a run starts: the ball and the values a player holds
export interface Situation {
  ball: number;
  values: Record<string, number | string>;
}

// the module's functions of the trace, as firmware/sim binds the interpreter's watch
export interface TraceModule {
  ruleTrace(): TraceStep[]; // the steps since the last call, oldest first
  ruleSituation(situation: Situation): boolean; // false where no game runs
}

export const hasTrace = (m: unknown): m is TraceModule => typeof (m as Partial<TraceModule> | null)?.ruleTrace === "function";
export const hasSituation = (m: unknown): m is Pick<TraceModule, "ruleSituation"> =>
  typeof (m as Partial<TraceModule> | null)?.ruleSituation === "function";

// Gets a time in µs as minutes, seconds and milliseconds, "01:12.480".
export function clockOf(us: number): string {
  const ms = Math.max(0, Math.floor(us / 1000));
  const m = Math.floor(ms / 60000);
  const s = Math.floor((ms % 60000) / 1000);
  return `${String(m).padStart(2, "0")}:${String(s).padStart(2, "0")}.${String(ms % 1000).padStart(3, "0")}`;
}

// Gets a number with a thin space between its thousands, "38 400".
export const figureOf = (n: number) => String(Math.round(n)).replace(/\B(?=(\d{3})+(?!\d))/g, " ");

// Gets the lines a handler holds in its file: the line of its key and every line below it indented
// deeper, counted from 1.
export function handlerLines(text: string, line: number): number[] {
  const lines = text.split("\n");
  const head = lines[line - 1];
  if (head === undefined) return [];
  const indent = (s: string) => s.length - s.trimStart().length;
  const own = indent(head);
  const out = [line];
  for (let i = line; i < lines.length; ++i) {
    const s = lines[i]!;
    if (s.trim() === "") continue;
    if (indent(s) <= own) break;
    out.push(i + 1);
  }
  return out;
}

// Gets the lines a step lit in a mode's file and the figure beside the first line that scores, the
// points and the player's score after them, "+38 400 → 412 900".
export function firedIn(step: TraceStep, file: string, text: string): { lit: number[]; values: Map<number, string> } {
  const lit: number[] = [];
  const values = new Map<number, string>();
  const score = step.state.scores[step.state.player] ?? 0;
  for (const h of step.handlers.filter((h) => h.file === file)) {
    const lines = handlerLines(text, h.line);
    lit.push(...lines);
    if (h.score === 0) continue;
    const lines2 = text.split("\n");
    const at = lines.find((n) => /score\s*\+=/.test(lines2[n - 1] ?? "")) ?? h.line;
    values.set(at, `+${figureOf(h.score)} → ${figureOf(score)}`);
  }
  return { lit, values };
}

// Gets the Flow at a step: the modes running after it, the modes that ran and ended up to it and are
// not running, and each counter's figure, "2/3", by its step's id in the Flow.
export function momentAt(steps: TraceStep[], index: number, targets: Map<string, number>) {
  const step = steps[index];
  const running = new Set(step?.state.modes.map((m) => m.name) ?? []);
  const ended = new Set<string>();
  for (const s of steps.slice(0, index + 1)) for (const m of s.ended) if (!running.has(m)) ended.add(m);
  const counts = new Map<string, string>();
  for (const [key, count] of Object.entries(step?.state.counts ?? {})) {
    const id = `count:${key}`;
    counts.set(id, `${count}/${targets.get(id) ?? "?"}`);
  }
  return { running, ended, counts };
}

// what a run ends with, which a run again after a change has to repeat
export interface Outcome {
  scores: number[];
  started: string[]; // the modes started, in their order
}

export function outcomeOf(steps: TraceStep[]): Outcome {
  return { scores: steps.at(-1)?.state.scores ?? [], started: steps.flatMap((s) => s.started) };
}

export const sameOutcome = (a: Outcome, b: Outcome) =>
  a.scores.length === b.scores.length && a.scores.every((s, i) => s === b.scores[i]) && a.started.join() === b.started.join();

// Gets a situation's text in the trace's first row, "ball 2 · comets 2 · scoop lit".
export const situationText = (s: Situation) => [`ball ${s.ball}`, ...Object.entries(s.values).map(([k, v]) => `${k} ${v}`)].join(" · ");
