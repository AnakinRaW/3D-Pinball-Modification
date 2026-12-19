// The check of the game the Rules tab edits: the firmware's loader and the interpreter's check run on
// the working copy after every change, as the machine reads the game from its card. A mistake stops
// the game and stands in red. A warning of the rule analysis lets it start and stands in amber, until
// it is accepted. The Studio keeps the accepted warnings in the browser's storage by the game's id, the
// warning's text and the entry it names, so an acceptance survives moved lines, and the game's files
// carry nothing of it. A finding of the runs counts in its text how often it showed, so it is kept by
// its entry alone.
import { computed, signal } from "@preact/signals";
import type { GameCheck, GameCheckModule, GameProblem } from "../../../../sim/game-check";
import type { Workspace } from "./workspace";

export type Severity = "error" | "warning";

// A problem as the rule analysis gives it: its severity, the entry a warning names, a second place and
// the seed of the run that showed it. The loader's mistakes come without them.
export type Finding = GameProblem & {
  severity?: "mistake" | "warning";
  entry?: string | null;
  also?: { file: string; line: number; column: number } | null;
  seed?: number | null;
};

export const checked = signal<GameCheck | null>(null);
// the accepted warnings of the open game, by their keys
export const accepted = signal<Set<string>>(new Set());

export const severityOf = (p: Finding): Severity => (p.severity === "warning" ? "warning" : "error");
// The key that names a warning across moved lines: its text and the entry it names, or the entry alone
// for a finding of the runs.
export const acceptKey = (p: Finding) => (p.seed != null ? `\u0000${p.entry ?? ""}` : `${p.text}\u0000${p.entry ?? ""}`);

const STORE = "studio-accepted:";
const storage = (): Storage | null => {
  try {
    return typeof localStorage?.getItem === "function" ? localStorage : null;
  } catch {
    return null;
  }
};

// Reads the accepted warnings of a game.
export function loadAccepted(gameId: string): Set<string> {
  try {
    const kept = storage()?.getItem(STORE + gameId);
    return new Set(kept ? (JSON.parse(kept) as string[]) : []);
  } catch {
    return new Set();
  }
}

// Accepts a warning of a game, or takes the acceptance back.
export function accept(gameId: string, p: Finding, on = true): void {
  const next = new Set(accepted.value);
  if (on) next.add(acceptKey(p));
  else next.delete(acceptKey(p));
  accepted.value = next;
  storage()?.setItem(STORE + gameId, JSON.stringify([...next].sort()));
}

// Reads a working copy as the machine reads the game, with every file of it the folder holds that is
// no text, such as a sound, so the loader finds the files the game names.
export function runCheck(m: GameCheckModule, w: Workspace): GameCheck {
  const files: Record<string, string> = {};
  for (const path of w.assets) files[path] = "";
  Object.assign(files, w.files);
  return m.checkGame(w.id, files);
}

// the problems still shown: every mistake, and the warnings not accepted
export const shown = computed(() => (checked.value?.problems ?? []).filter((p) => severityOf(p) === "error" || !accepted.value.has(acceptKey(p))));
export const counts = computed(() => ({
  errors: shown.value.filter((p) => severityOf(p) === "error").length,
  warnings: shown.value.filter((p) => severityOf(p) === "warning").length,
}));

// Gets the worst severity among a file's problems, null for a file without one.
export function markOf(problems: GameProblem[], file: string): Severity | null {
  const own = problems.filter((p) => p.file === file);
  return own.some((p) => severityOf(p) === "error") ? "error" : own.length ? "warning" : null;
}

// the distance of two names in edits of one character
function distance(a: string, b: string): number {
  const row = Array.from({ length: b.length + 1 }, (_, i) => i);
  for (let i = 1; i <= a.length; i++) {
    let last = row[0]!;
    row[0] = i;
    for (let j = 1; j <= b.length; j++) {
      const was = row[j]!;
      row[j] = Math.min(row[j]! + 1, row[j - 1]! + 1, last + (a[i - 1] === b[j - 1] ? 0 : 1));
      last = was;
    }
  }
  return row[b.length]!;
}

// A repair of a name the loader did not find: the quoted name in the problem's text and the closest
// name the game has, which a click puts in its place.
export interface Fix {
  wrong: string;
  right: string;
}

// Gets the quoted text of a problem that stands on its line, such as the event of 'mode "bonus": event
// "ball.endd" unknown': a quote found at or after the problem's column, else the first found on the
// line, else the first quote. Of several on the line, the one nearest the column wins. Without the
// line it is the last quote, which names the culprit.
export function quotedOf(p: GameProblem, lineText?: string): string | null {
  // A quoted action line with "at column N" names the word at that column of the line.
  const inLine = /^"([^"]+)":.*\bat column (\d+)/.exec(p.text);
  const word = inLine ? /^[A-Za-z_][\w.]*/.exec(inLine[1]!.slice(Number(inLine[2]) - 1))?.[0] : undefined;
  if (word) return word;
  const quotes = [...p.text.matchAll(/"([^"]+)"/g)].map((m) => m[1]!);
  if (quotes.length === 0) return null;
  if (lineText === undefined) return quotes[quotes.length - 1]!;
  const from = Math.max(p.column - 1, 0);
  const after = quotes.filter((q) => lineText.indexOf(q, from) >= 0).sort((a, b) => lineText.indexOf(a, from) - lineText.indexOf(b, from));
  return after[0] ?? quotes.find((q) => lineText.includes(q)) ?? quotes[0]!;
}

// Gets the repair of a problem that quotes a name the game lacks, where a name of the game lies within
// two edits of it, null otherwise.
export function fixOf(p: GameProblem, names: string[], lineText?: string): Fix | null {
  const wrong = quotedOf(p, lineText);
  if (!wrong || names.includes(wrong)) return null;
  let best: string | null = null;
  let bestD = 3;
  for (const n of names) {
    if (n === wrong) continue;
    const d = distance(wrong, n);
    if (d < bestD) {
      best = n;
      bestD = d;
    }
  }
  return best ? { wrong, right: best } : null;
}

// Puts a repair into a file's text: the wrong name on the problem's line, from its column on.
export function applyFix(text: string, p: GameProblem, fix: Fix): string {
  const lines = text.split("\n");
  const i = Math.max(p.line - 1, 0);
  const line = lines[i];
  if (line === undefined) return text;
  const at = line.indexOf(fix.wrong, Math.max(p.column - 1, 0));
  const k = at >= 0 ? at : line.indexOf(fix.wrong);
  if (k < 0) return text;
  lines[i] = line.slice(0, k) + fix.right + line.slice(k + fix.wrong.length);
  return lines.join("\n");
}
