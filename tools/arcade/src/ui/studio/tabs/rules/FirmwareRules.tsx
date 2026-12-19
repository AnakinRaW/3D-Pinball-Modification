// The Rules tab for a game the Studio holds no files of. A game of the firmware shows its rules as the
// firmware carries them, read only: its modes by priority, the Flow, the rule card, and the handlers
// of the mode picked. Without a game the stage offers the games and + New game.
import { signal } from "@preact/signals";
import type { State } from "../../../../state";
import { GameList } from "../../../Games";
import { focus } from "../../state";
import { checked } from "./check";
import { FlowView } from "./FlowView";
import { EventsView } from "./EventsView";
import { makingGame, stageView, type StageView } from "./rules-state";

// the mode whose handlers the right panel shows, by its name
export const firmwareMode = signal<string | null>(null);

const VIEWS: [StageView, string][] = [
  ["flow", "Flow"],
  ["events", "Events"],
  ["card", "Card"],
];

const rulesOf = () => checked.value?.rules ?? null;

export function FirmwareTree() {
  const rules = rulesOf();
  if (!rules) return <aside class="list studio-controls rules-tree" />;
  const modes = [...rules.modes].sort((a, b) => Number(a.bonus) - Number(b.bonus) || b.priority - a.priority || a.name.localeCompare(b.name));
  return (
    <aside class="list studio-controls rules-tree" data-read-only>
      <div class="rules-head">Game</div>
      <button class={`rules-row${stageView.value === "card" ? " selected" : ""}`} data-row="card" onClick={() => (stageView.value = "card")}>
        Rule card
      </button>
      <div class="rules-head">Modes</div>
      {modes.map((m) => (
        <button
          key={m.name}
          class={`rules-row${firmwareMode.value === m.name ? " selected" : ""}`}
          data-row={`mode:${m.name}`}
          onClick={() => {
            firmwareMode.value = m.name;
            focus.value = m.name;
            stageView.value = "flow";
          }}
        >
          <span class="rules-pr">{m.bonus ? "B" : m.priority}</span>
          {m.name}
        </button>
      ))}
    </aside>
  );
}

export function FirmwareStage({ state }: { state: State }) {
  if (!state.game.value) {
    return (
      <div class="stage rules-stage rules-choose" data-view="choose">
        <button class="primary" data-action="new-game-stage" onClick={() => (makingGame.value = true)}>
          + New game
        </button>
        <GameList state={state} />
      </div>
    );
  }
  const rules = rulesOf();
  const view = stageView.value === "card" || stageView.value === "events" ? stageView.value : "flow";
  return (
    <div class="stage rules-stage" data-view={view}>
      <div class="rules-stagebar">
        <span class="rules-seg">
          {VIEWS.map(([key, label]) => (
            <button key={key} class={view === key ? "on" : ""} data-view={key} onClick={() => (stageView.value = key)}>
              {label}
            </button>
          ))}
        </span>
      </div>
      {view === "flow" && <FlowView />}
      {view === "events" && <EventsView />}
      {view === "card" && (
        <div class="rules-card">
          {(rules?.card ?? []).map((l, i) => (
            <div key={i} class="rules-cline" data-line={i + 1}>
              <span class="n">{i + 1}</span>
              <div>
                <b>{l.title}</b>
                <p>{l.text}</p>
              </div>
            </div>
          ))}
        </div>
      )}
    </div>
  );
}

export function FirmwareSide() {
  const mode = rulesOf()?.modes.find((m) => m.name === firmwareMode.value);
  if (!mode) return null;
  return (
    <div class="rules-side" data-mode={mode.name}>
      <div class="rules-filehead">
        <span class="rules-name">
          <span class="rules-pr">{mode.bonus ? "B" : mode.priority}</span> {mode.name}
        </span>
      </div>
      <div class="rules-handlers">
        {mode.handlers.map((h, i) => (
          <div key={i} class="rules-handler" data-handler={h.event}>
            <span class="rules-ev">{h.event}</span>
            {h.actions.map((a, k) => (
              <div key={k} class="rules-action mono">
                {a}
              </div>
            ))}
          </div>
        ))}
      </div>
    </div>
  );
}
