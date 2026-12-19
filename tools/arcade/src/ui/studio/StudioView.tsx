// The studio: a bar with the game it edits, the tabs for the parts of a game and the mode in focus,
// and below it the open tab in three columns that the splitters size. The game's files stand below
// the left column of every tab, and a picked picture, sound or video opens in a card over the stage.
import { useEffect, useRef, useState } from "preact/hooks";
import type { Model, State } from "../../state";
import { GameList, GameThumb } from "../Games";
import { panels, Splitter, swapPanels } from "../Splitter";
import { FilePreview, FilesDrawer, useFileDrop } from "./files/Files";
import { focus, tab } from "./state";
import { TABS, tabOf } from "./tabs";
import { NewGame } from "./tabs/rules/NewGame";
import { RulesBar } from "./tabs/rules/Rules";
import { followGame, makingGame } from "./tabs/rules/rules-state";

function StudioBar({ state }: { state: State }) {
  const [open, setOpen] = useState(false);
  const header = useRef<HTMLDivElement>(null);
  // A press anywhere outside the picker closes it.
  useEffect(() => {
    if (!open) return;
    const close = (event: PointerEvent) => {
      if (!header.current?.contains(event.target as Node)) setOpen(false);
    };
    document.addEventListener("pointerdown", close);
    return () => document.removeEventListener("pointerdown", close);
  }, [open]);
  const game = state.game.value;
  return (
    <div class="studio-bar">
      <div class="studio-header" ref={header}>
        <button class="studio-game" data-action="pick-game" aria-expanded={open} onClick={() => setOpen(!open)}>
          {game ? <GameThumb game={game} size="small" /> : <span class="game-thumb placeholder small">?</span>}
          <span class="game-title">{game ? game.title : state.games.value.length ? "Pick a game" : "No games found"}</span>
          <span class="chevron">{open ? "▴" : "▾"}</span>
        </button>
        {open && (
          <div class="studio-games">
            <button
              class="small"
              data-action="new-game"
              onClick={() => {
                setOpen(false);
                makingGame.value = true;
              }}
            >
              + New game
            </button>
            <GameList state={state} compact onPick={() => setOpen(false)} />
          </div>
        )}
      </div>
      <nav class="sub-tabs">
        {TABS.map((t) => (
          <button
            key={t.key}
            class={`tab${t.key === tab.value ? " active" : ""}`}
            data-studio-tab={t.key}
            aria-current={t.key === tab.value ? "page" : undefined}
            onClick={() => (tab.value = t.key)}
          >
            {t.label}
          </button>
        ))}
      </nav>
      {focus.value && (
        <span class="studio-focus" data-focus={focus.value}>
          focus: mode {focus.value}
          <button class="small" title="Show the whole game" onClick={() => (focus.value = null)}>
            ×
          </button>
        </span>
      )}
      <span class="grow" />
      <RulesBar />
      <button class={`small studio-swap${panels.value.swapped ? " on" : ""}`} data-action="swap-panels" title="Swap the stage and the right panel" onClick={swapPanels}>
        ⇄
      </button>
      {makingGame.value && <NewGame state={state} onClose={() => (makingGame.value = false)} />}
    </div>
  );
}

export function StudioView({ model, state }: { model: Model; state: State }) {
  // the game the bar picks opens as the Rules tab's working copy, which every tab reads
  useEffect(() => followGame(model, state), [model, state]);
  const t = tabOf(tab.value);
  const { left: Left, stage: Stage, side: Side } = t;
  const [over, drop] = useFileDrop();
  return (
    <div class="studio-view">
      <StudioBar state={state} />
      <main
        class={`features-view resizable studio-main${over ? " over" : ""}${panels.value.swapped ? " swapped" : ""}`}
        data-tab={t.key}
        style={{ gridTemplateColumns: `${panels.value.left}px 6px minmax(0, 1fr) 6px ${panels.value.right}px` }}
        {...drop}
      >
        <div class="studio-left">
          {Left ? <Left model={model} state={state} /> : <aside class="list studio-controls" />}
          <FilesDrawer />
        </div>
        <Splitter side="left" />
        <Stage model={model} state={state} />
        <Splitter side="right" />
        <div class="side">{Side && <Side model={model} state={state} />}</div>
        <FilePreview />
      </main>
    </div>
  );
}
