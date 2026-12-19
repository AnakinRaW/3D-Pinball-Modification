// The stage's Setups: the game played with random events in every combination of its options'
// choices, the settings at their defaults, as check-game --play plays it. Each setup gets a row with
// the games that reached the goal, the time in the middle of theirs, what the runs found and the score
// each mode paid. The rows stay until the next play and fade once the game's files have changed.
import { signal } from "@preact/signals";
import { formatTime } from "../../../../model/high-scores";
import type { GamePlay } from "../../../../sim/game-check";
import { choiceCombinations, choicesLabel } from "../../../../sim/setups";
import { checked, counts } from "./check";
import { checker } from "./rules-state";
import { workspace, type Workspace } from "./workspace";

// the runs a setup plays, and the seed the first run draws from
const RUN_COUNTS = [20, 100, 500];
const SEED = 1;

interface SetupRow {
  label: string;
  play: GamePlay;
}

// the last play: the game and the files it played, its rows, and how many setups are done
const played = signal<{ key: string; files: string; rows: SetupRow[]; total: number } | null>(null);
const runs = signal(RUN_COUNTS[1]!);

// the files a play reads, as the check reads them
function filesOf(w: Workspace): Record<string, string> {
  const files: Record<string, string> = {};
  for (const path of w.assets) files[path] = "";
  return Object.assign(files, w.files);
}

// Plays every setup one after another, a setup between two frames of the page, so the rows come in
// as they are done.
async function playAll(): Promise<void> {
  const w = workspace.value;
  const m = checker.value;
  const rules = checked.value?.rules;
  if (!w || !m || !rules) return;
  const files = filesOf(w);
  const stamp = JSON.stringify(w.files);
  const combos = choiceCombinations(rules);
  played.value = { key: w.key, files: stamp, rows: [], total: combos.length };
  for (const picked of combos) {
    await new Promise((r) => setTimeout(r, 0));
    if (played.value?.files !== stamp) return;
    const play = m.playSetup(w.id, files, runs.value, SEED, Object.keys(picked).length ? picked : null);
    played.value = { ...played.value, rows: [...played.value.rows, { label: choicesLabel(rules, picked) || "–", play }] };
  }
}

export function SetupsView() {
  const w = workspace.value;
  const p = played.value?.key === w?.key ? played.value : null;
  const stale = !!p && !!w && p.files !== JSON.stringify(w.files);
  const busy = !!p && !stale && p.rows.length < p.total;
  const modes = [...new Set(p?.rows.flatMap((r) => (r.play.spread ?? []).map((s) => s.mode)) ?? [])];
  const goal = p?.rows.some((r) => r.play.goal);
  return (
    <div class="rules-setups">
      <div class="rules-setups-bar">
        <select class="rules-in" data-field="runs" value={String(runs.value)} onChange={(e) => (runs.value = Number((e.target as HTMLSelectElement).value))}>
          {RUN_COUNTS.map((n) => (
            <option key={n} value={String(n)}>
              {n} runs
            </option>
          ))}
        </select>
        <button class="small" data-action="play-setups" disabled={!checker.value || !checked.value?.rules || counts.value.errors > 0 || busy} onClick={() => void playAll()}>
          Play
        </button>
        {busy && (
          <span class="rules-setups-busy">
            {p.rows.length} / {p.total}
          </span>
        )}
      </div>
      {p && p.rows.length > 0 && (
        <table class={`rules-setups-table${stale ? " stale" : ""}`}>
          <thead>
            <tr>
              <th>Setup</th>
              {goal && <th>Goal</th>}
              {goal && <th>Time</th>}
              <th>Findings</th>
              {modes.map((m) => (
                <th key={m} class="num">
                  {m}
                </th>
              ))}
            </tr>
          </thead>
          <tbody>
            {p.rows.map((r) => {
              const g = r.play.goal;
              const findings = r.play.problems;
              return (
                <tr key={r.label} data-setup={r.label}>
                  <td>{r.label}</td>
                  {goal && <td data-goal>{g ? `${g.reached} of ${g.games}` : "–"}</td>}
                  {goal && <td data-time>{g?.medianMs != null ? formatTime(g.medianMs) : "–"}</td>}
                  <td data-findings title={findings.map((f) => f.text).join("\n") || undefined}>
                    {findings.length}
                  </td>
                  {modes.map((m) => {
                    const s = r.play.spread?.find((x) => x.mode === m);
                    return (
                      <td key={m} class="num" title={s ? `${s.low.toLocaleString("en-US")} to ${s.high.toLocaleString("en-US")} in ${s.runs} runs` : undefined}>
                        {s ? Math.round(s.mean).toLocaleString("en-US") : "–"}
                      </td>
                    );
                  })}
                </tr>
              );
            })}
          </tbody>
        </table>
      )}
    </div>
  );
}
