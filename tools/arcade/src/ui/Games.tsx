// The games of the three sources: the memory card, the firmware and the repository. The card's games
// come from the machine over USB while the pinball firmware is connected, or from a card the browser
// opens. The Games view shows the picked game as the machine's launch card beside a line-up of every
// game as the card the machine shows for it, in the look of the machine's screens, and installs a game
// of the repository on the machine or brings it up to the repository's version. The firmware's loader
// reads each game's files in WebAssembly, so the launch card lists the mistakes the machine would find and
// opens the rules explorer with the game's rule card. The studio lists the games to pick the game it edits.
import { signal } from "@preact/signals";
import { useEffect, useState } from "preact/hooks";
import { joinPath, upload } from "../link/card-link";
import { installOf, readCardGames, readMachineGames, type DirectoryHandle, type GameEntry, type GameSource } from "../model/games";
import { checkGame, loadGameCheck, mistakesOf, problemLine, type GameCheck } from "../sim/game-check";
import { sources } from "../sources";
import type { Model, State } from "../state";
import { connection } from "./machine/connection";
import { RulesExplorer } from "./rules/RulesExplorer";

// what the firmware's loader made of each game, by the game's entry, which a new read of its files replaces
export const gameChecks = signal<Map<GameEntry, GameCheck>>(new Map());
// the game whose rules stand open, by its key
const rulesOpen = signal<string | null>(null);
// the mistakes the launch card lists, the rest counted
const PROBLEMS_SHOWN = 8;

// Reads every game the checks lack with the firmware's loader, where "npm run wasm" has built it.
async function checkGames(games: GameEntry[]) {
  const missing = games.filter((g) => !gameChecks.value.has(g));
  if (missing.length === 0) return;
  const m = await loadGameCheck(sources.configYml);
  if (!m) return;
  const next = new Map([...gameChecks.value].filter(([g]) => games.includes(g)));
  for (const g of missing) next.set(g, checkGame(m, g));
  gameChecks.value = next;
}

// how many mistakes the firmware finds in a game, 0 before its check
const mistakes = (g: GameEntry): number => mistakesOf(gameChecks.value.get(g)).length;

// what the last install did, or why it failed
const installed = signal<{ key: string; text: string; failed: boolean } | null>(null);
const installing = signal(false);

// Reads the machine's games into the card's games.
async function loadMachineGames(state: State) {
  const c = connection.value;
  if (c) state.cardGames.value = await readMachineGames(c.link);
}

// Copies every file of a repository game to /games/<id>/ on the machine, each through a part file,
// then reads the machine's games again.
async function install(state: State, game: GameEntry) {
  const c = connection.value;
  if (!c || installing.value) return;
  installing.value = true;
  installed.value = null;
  const prefix = `games/${game.id}/`;
  try {
    const files = Object.entries(sources.repoGameFiles)
      .map(([path, url]) => ({ rel: path.replace(/^(\.\.\/)+/, ""), url }))
      .filter((f) => f.rel.startsWith(prefix));
    for (const f of files) {
      const bytes = new Uint8Array(await (await fetch(f.url)).arrayBuffer());
      await upload(c.link, joinPath(`/games/${game.id}`, f.rel.slice(prefix.length)), bytes);
    }
    installed.value = { key: game.key, text: `${files.length} files on the machine`, failed: false };
    await loadMachineGames(state);
  } catch (e) {
    installed.value = { key: game.key, text: (e as Error).message, failed: true };
  } finally {
    installing.value = false;
  }
}

const SOURCES: { source: GameSource; label: string }[] = [
  { source: "card", label: "Memory card" },
  { source: "firmware", label: "Firmware" },
  { source: "repo", label: "Repository" },
  { source: "test", label: "Tests" },
];

// the browser's folder picker, which Chrome and Edge offer
type Picker = () => Promise<DirectoryHandle>;
const picker = (): Picker | undefined => (globalThis as { showDirectoryPicker?: Picker }).showDirectoryPicker;

async function openCard(state: State) {
  const pick = picker();
  if (!pick) return;
  try {
    state.cardGames.value = await readCardGames(await pick());
  } catch {
    // the picker was closed without a folder
  }
}

// A game's picture: its thumbnail, or its initials on the hue its id picks.
export function GameThumb({ game, size = "large" }: { game: GameEntry; size?: "large" | "small" }) {
  if (game.thumbnail) {
    return <img class={`game-thumb ${size}`} src={game.thumbnail} alt="" />;
  }
  const hash = gameHue(game);
  const initials = game.title
    .split(/\s+/)
    .filter(Boolean)
    .slice(0, 2)
    .map((w) => w[0]!.toUpperCase())
    .join("");
  return (
    <span class={`game-thumb placeholder ${size}`} style={{ "--hue": String(hash) }}>
      {initials}
    </span>
  );
}

// the games of every source as tiles, the picked one marked; a click picks a game
export function GameList({ state, compact = false, onPick }: { state: State; compact?: boolean; onPick?: () => void }) {
  const games = state.games.value;
  const selected = state.selectedGame.value;
  return (
    <div class={`game-list${compact ? " compact" : ""}`}>
      {SOURCES.map(({ source, label }) => {
        const mine = games.filter((g) => g.source === source);
        return (
          <section key={source} data-source={source}>
            <h3>
              {label}
              {source === "card" && (
                <button class="small" data-action="open-card" disabled={!picker()} onClick={() => void openCard(state)}>
                  Open…
                </button>
              )}
            </h3>
            {mine.length === 0 ? (
              <p class="muted none">No games</p>
            ) : (
              <div class="game-tiles">
                {mine.map((g) => (
                  <button
                    key={g.key}
                    class={`game-tile${g.key === selected ? " selected" : ""}`}
                    data-game={g.key}
                    onClick={() => {
                      state.selectedGame.value = g.key;
                      onPick?.();
                    }}
                  >
                    <GameThumb game={g} size={compact ? "small" : "large"} />
                    <span class="game-title">{g.title}</span>
                    {g.error ? <span class="game-error">unreadable</span> : mistakes(g) > 0 && <span class="game-error">{mistakes(g)} mistakes</span>}
                  </button>
                ))}
              </div>
            )}
          </section>
        );
      })}
    </div>
  );
}

// the color a game's placeholder and glow take, picked by its id
export function gameHue(game: GameEntry): number {
  let hash = 0;
  for (const ch of game.id) hash = (hash * 31 + ch.charCodeAt(0)) % 360;
  return hash;
}

type Filter = "all" | GameSource;
const FILTERS: { value: Filter; label: string }[] = [
  { value: "all", label: "All" },
  { value: "card", label: "Memory card" },
  { value: "firmware", label: "Firmware" },
  { value: "repo", label: "Repository" },
  { value: "test", label: "Tests" },
];

// The Games view over the whole screen: the sources to choose from on the header band, and the line-up of
// every game of the chosen source as a card, the picked game opened in its place as the launch card. A
// picked game the source leaves out opens ahead of the line-up.
export function GamesView({ model, state }: { model: Model; state: State }) {
  const [filter, setFilter] = useState<Filter>("all");
  const c = connection.value;
  // the machine's games stand in for the card's while the pinball firmware is connected
  useEffect(() => {
    if (c) void loadMachineGames(state);
  }, [c]);
  const games = state.games.value;
  useEffect(() => {
    void checkGames(games);
  }, [games]);
  const shown = filter === "all" ? games : games.filter((g) => g.source === filter);
  const game = state.game.value ?? shown[0] ?? null;
  const rules = game && rulesOpen.value === game.key ? gameChecks.value.get(game)?.rules : null;
  if (game && rules)
    return (
      <main class="games-view">
        <RulesExplorer model={model} state={state} game={game} rules={rules} onClose={() => (rulesOpen.value = null)} />
      </main>
    );
  return (
    <main class="games-view">
      <div class="games-bar">
        <nav class="filter-chips">
          {FILTERS.map((f) => {
            const n = f.value === "all" ? games.length : games.filter((g) => g.source === f.value).length;
            return (
              <button
                key={f.value}
                class={`filter-chip${filter === f.value ? " on" : ""}`}
                data-filter={f.value}
                onClick={() => setFilter(f.value)}
              >
                {f.label}
                <span class="count">{n}</span>
              </button>
            );
          })}
        </nav>
        <button class="open-card plate gold" data-action="open-card" disabled={!picker()} onClick={() => void openCard(state)}>
          <span class="glyph" data-glyph="card" aria-hidden="true" />
          Open memory card
        </button>
      </div>
      <div class="bulbs" aria-hidden="true" />
      <section class="games-stage">
        {!game ? (
          <GameHero game={null} state={state} />
        ) : (
          <div class="cover-grid" aria-label="Games">
            {!shown.some((g) => g.key === game.key) && <GameHero game={game} state={state} />}
            {shown.map((g) =>
              g.key === game.key ? (
                <GameHero key={g.key} game={g} state={state} inLineUp />
              ) : (
                <button
                  key={g.key}
                  class="cover"
                  data-game={g.key}
                  style={{ "--hue": String(gameHue(g)) }}
                  onClick={() => (state.selectedGame.value = g.key)}
                >
                  <GameThumb game={g} />
                  <span class="cover-info">
                    <span class="game-title">{g.title}</span>
                    <span class={`badge cover-badge ${g.source}`}>{SOURCE_NAMES[g.source]}</span>
                  </span>
                  {g.error ? <span class="game-error">unreadable</span> : mistakes(g) > 0 && <span class="game-error">{mistakes(g)} mistakes</span>}
                </button>
              ),
            )}
          </div>
        )}
      </section>
    </main>
  );
}

const SOURCE_NAMES: Record<GameSource, string> = { card: "Memory card", firmware: "Firmware", repo: "Repository", test: "Tests" };

// The install of a game on the machine: for a game of the repository, or for a game on the machine
// the repository holds a newer version of.
function MachineInstall({ game, state }: { game: GameEntry; state: State }) {
  const games = state.games.value;
  const repo = game.source === "repo" ? game : games.find((g) => g.source === "repo" && g.id === game.id);
  if (!repo || game.source === "firmware") return null;
  const machine = games.find((g) => g.source === "card" && g.id === game.id);
  const need = installOf(repo, machine);
  const c = connection.value;
  const done = installed.value?.key === repo.key ? installed.value : null;
  return (
    <p class="machine-install" data-install={need}>
      {need === "current" ? (
        <span class="muted">On the machine at version {machine?.version ?? "none"}</span>
      ) : (
        <button
          class="plate"
          data-action="install"
          disabled={!c || installing.value}
          title={c ? undefined : "Connect the pinball firmware"}
          onClick={() => void install(state, repo)}
        >
          <span class="glyph" data-glyph="upload" aria-hidden="true" />
          {need === "install" ? "Install on the machine" : `Update on the machine to ${repo.version ?? "the repository's version"}`}
        </button>
      )}
      {done && <span class={done.failed ? "errors" : "muted"}> {done.text}</span>}
    </p>
  );
}

// Gets why the play view cannot play a game, or null where it can: the simulated machine holds the
// firmware's games, the repository's and the loader test's, which lie on its card, and starts none
// with a mistake.
function unplayable(state: State, game: GameEntry, problems: number): string | null {
  if (game.source === "firmware") return null;
  if (game.source === "test") return problems > 0 ? "The game holds mistakes" : null;
  if (!state.games.value.some((g) => g.source === "repo" && g.id === game.id)) return "Not in the repository";
  return problems > 0 ? "The game holds mistakes" : null;
}

// Plays a game the firmware carries or the repository holds in the play view.
function play(state: State, game: GameEntry): void {
  state.selectedGame.value = game.key;
  state.view.value = "play";
}

// The picked game as the machine's launch card, or the way to a card while no game is found. In the
// line-up the launch card stands as the picked game's card.
function GameHero({ game, state, inLineUp = false }: { game: GameEntry | null; state: State; inLineUp?: boolean }) {
  if (!game) {
    return (
      <div class="game-hero empty">
        <div class="hero-body">
          <h1>No games yet</h1>
          <button class="plate gold" data-action="open-card" disabled={!picker()} onClick={() => void openCard(state)}>
            <span class="glyph" data-glyph="card" aria-hidden="true" />
            Open memory card
          </button>
        </div>
      </div>
    );
  }
  const hue = gameHue(game);
  const check = gameChecks.value.get(game);
  const problems = mistakesOf(check);
  return (
    <div
      class={`game-hero${inLineUp ? " cover selected" : ""}`}
      data-hero={game.key}
      data-game={inLineUp ? game.key : undefined}
      style={{ "--hue": String(hue) }}
    >
      <div class="hero-stage">
        <div class="hero-art">
          <GameThumb game={game} />
        </div>
      </div>
      <div class="hero-body">
        <span class={`badge ${game.source}`}>{SOURCE_NAMES[game.source]}</span>
        <h1>{game.title}</h1>
        {(game.path || game.version) && (
          <p class="hero-path">
            {game.path && <code>{game.path}</code>}
            {game.version && <span class="hero-version">Version {game.version}</span>}
          </p>
        )}
        {game.error ? (
          <p class="errors">{game.error}</p>
        ) : (
          game.sections.length > 0 && (
            <div class="chips">
              {game.sections.map((s) => (
                <span key={s} class="chip">
                  {s}
                </span>
              ))}
            </div>
          )
        )}
        {problems.length > 0 && (
          <ul class="errors game-problems">
            {problems.slice(0, PROBLEMS_SHOWN).map((p, i) => (
              <li key={i}>{problemLine(p)}</li>
            ))}
            {problems.length > PROBLEMS_SHOWN && <li>{problems.length - PROBLEMS_SHOWN} more</li>}
          </ul>
        )}
        <div class="hero-actions">
          <button
            class="hero-play plate gold"
            data-action="play"
            disabled={unplayable(state, game, problems.length) !== null}
            title={unplayable(state, game, problems.length) ?? undefined}
            onClick={() => play(state, game)}
          >
            <span class="glyph" data-glyph="play" aria-hidden="true" />
            Play
          </button>
          <button
            class="hero-rules plate violet"
            data-action="rules"
            disabled={!check?.rules}
            onClick={() => (rulesOpen.value = game.key)}
          >
            <span class="glyph" data-glyph="rules" aria-hidden="true" />
            Rules
          </button>
        </div>
        <MachineInstall game={game} state={state} />
      </div>
    </div>
  );
}
