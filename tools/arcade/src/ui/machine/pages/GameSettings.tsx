// The settings of each game on the machine as a form, read from the game's settings.yml on the card
// and written back as the firmware writes it, with the defaults of the repository's game.yml one
// press away and the reset of the game's statistics, as the display's Game settings page offers.
import { signal } from "@preact/signals";
import { useEffect } from "preact/hooks";
import { parse } from "yaml";
import { joinPath, upload, type CardLink } from "../../../link/card-link";
import { gamesFromFiles, readMachineGames, type GameEntry } from "../../../model/games";
import { checkGame, loadGameCheck, type RuleSetting } from "../../../sim/game-check";
import { sources } from "../../../sources";
import { busy, cardChanged, connection, run, status } from "../connection";

// the files of a game's folder the form reads and the reset removes
export const SETTINGS_FILE = "settings.yml";
export const STATS_FILES = ["highscores.yml", "machine.yml"];

// a game of the machine with the settings its definition declares
export interface SettingsGame {
  id: string;
  title: string;
  settings: RuleSetting[];
  defaults: number[]; // the default of each setting in the repository's game.yml, else the machine's
  values: number[]; // what settings.yml holds, an option's number where the setting has options
  stats: string[]; // the files of the statistics that stand on the card
}

const games = signal<SettingsGame[]>([]);
const picked = signal<string | null>(null);
const asking = signal(false);

// Gets the value a line of settings.yml gives a setting, or null where the firmware would keep the
// default: an unknown option, a number outside the range or no value.
export function readValue(s: RuleSetting, value: unknown): number | null {
  if (s.options.length > 0) {
    const k = s.options.indexOf(String(value));
    return k >= 0 ? k : null;
  }
  const n = typeof value === "number" ? value : Number.NaN;
  return Number.isInteger(n) && n >= s.min && n <= s.max ? n : null;
}

// Reads settings.yml over a game's settings, each value it lacks or the firmware refuses taken from
// the default.
export function readSettings(settings: RuleSetting[], text: string | undefined): number[] {
  let doc: unknown = null;
  try {
    doc = text ? parse(text) : null;
  } catch {
    doc = null;
  }
  const map = doc !== null && typeof doc === "object" && !Array.isArray(doc) ? (doc as Record<string, unknown>) : {};
  return settings.map((s) => readValue(s, map[s.name]) ?? s.start);
}

// Writes the values as the firmware's settings file holds them: every setting by its name, an option
// by its name.
export function writeSettings(settings: RuleSetting[], values: number[]): string {
  return settings.map((s, i) => `${s.name}: ${s.options.length > 0 ? s.options[values[i]!] : values[i]}\n`).join("");
}

// Reads the machine's games, their settings through the firmware's loader and the defaults of the
// repository's game of the same id.
async function readGames(link: CardLink): Promise<string> {
  const m = await loadGameCheck(sources.configYml);
  if (!m) throw new Error("The game settings need npm run wasm");
  const repo = gamesFromFiles("repo", sources.repoGames);
  const settingsOf = (g: GameEntry | undefined): RuleSetting[] | null => (g ? (checkGame(m, g).rules?.settings ?? null) : null);
  const read: SettingsGame[] = [];
  for (const g of await readMachineGames(link)) {
    const settings = settingsOf(g) ?? [];
    const repoSettings = settingsOf(repo.find((r) => r.id === g.id)) ?? [];
    read.push({
      id: g.id,
      title: g.title,
      settings,
      defaults: settings.map((s) => repoSettings.find((r) => r.name === s.name)?.start ?? s.start),
      values: readSettings(settings, g.files?.[SETTINGS_FILE]),
      stats: STATS_FILES.filter((f) => g.files?.[f] !== undefined),
    });
  }
  games.value = read;
  if (!read.some((g) => g.id === picked.value)) picked.value = read[0]?.id ?? null;
  return `${read.length} games read`;
}

function update(id: string, change: (g: SettingsGame) => SettingsGame) {
  games.value = games.value.map((g) => (g.id === id ? change(g) : g));
}

function Field({ game, index, disabled }: { game: SettingsGame; index: number; disabled: boolean }) {
  const s = game.settings[index]!;
  const value = game.values[index]!;
  const changed = value !== game.defaults[index];
  const set = (v: number) => update(game.id, (g) => ({ ...g, values: g.values.map((x, i) => (i === index ? v : x)) }));
  return (
    <label class={`game-setting${changed ? " changed" : ""}`} data-setting={s.name}>
      <span class="name">{s.label}</span>
      {s.options.length > 0 ? (
        <select disabled={disabled} value={value} onChange={(e) => set(Number((e.target as HTMLSelectElement).value))}>
          {s.options.map((o, k) => (
            <option key={o} value={k}>
              {o}
            </option>
          ))}
        </select>
      ) : (
        <input
          type="number"
          disabled={disabled}
          min={s.min}
          max={s.max}
          value={value}
          onChange={(e) => {
            const v = readValue(s, Number((e.target as HTMLInputElement).value));
            if (v !== null) set(v);
            else (e.target as HTMLInputElement).value = String(value);
          }}
        />
      )}
      <span class="mark" title={changed ? "differs from the default" : undefined}>
        {changed ? "●" : ""}
      </span>
    </label>
  );
}

function GameForm({ game }: { game: SettingsGame }) {
  const c = connection.value;
  const working = status.value.kind === "busy";
  const off = !c || working;
  return (
    <section class="game-form" data-game={game.id}>
      <h2>{game.title}</h2>
      {game.settings.length === 0 ? (
        <p class="muted" data-check="no-settings">
          No settings
        </p>
      ) : (
        <div class="game-fields">
          {game.settings.map((s, i) => (
            <Field key={s.name} game={game} index={i} disabled={off} />
          ))}
        </div>
      )}
      <div class="card-toolbar actions">
        <button data-action="defaults" disabled={off || game.settings.length === 0} onClick={() => update(game.id, (g) => ({ ...g, values: [...g.defaults] }))}>
          Load defaults
        </button>
        <button
          class="primary"
          data-action="write"
          disabled={off || game.settings.length === 0}
          onClick={() =>
            void run(`Writing the settings of ${game.title}…`, async (conn) => {
              const path = joinPath(`/games/${game.id}`, SETTINGS_FILE);
              await upload(conn.link, path, new TextEncoder().encode(writeSettings(game.settings, game.values)));
              return `${path} written. The machine reads it when the game is chosen`;
            })
          }
        >
          Write to machine
        </button>
        {asking.value ? (
          <>
            <button
              class="danger"
              data-action="reset"
              disabled={off}
              onClick={() => {
                asking.value = false;
                void run(`Resetting the stats of ${game.title}…`, async (conn) => {
                  for (const f of game.stats) await conn.link.delete(joinPath(`/games/${game.id}`, f));
                  update(game.id, (g) => ({ ...g, stats: [] }));
                  return `Stats of ${game.title} reset`;
                });
              }}
            >
              Reset
            </button>
            <button data-action="cancel" onClick={() => (asking.value = false)}>
              Cancel
            </button>
          </>
        ) : (
          <button class="danger" data-action="ask-reset" disabled={off || game.stats.length === 0} onClick={() => (asking.value = true)}>
            Reset stats
          </button>
        )}
      </div>
    </section>
  );
}

export default function GameSettingsPage() {
  const c = connection.value;
  const working = status.value.kind === "busy";
  // the games come once the Teensy is connected, and again after every piece of work on the card
  useEffect(() => {
    if (c && !busy()) void run("Reading the games…", (conn) => readGames(conn.link));
  }, [c]);
  useEffect(() => {
    asking.value = false;
  }, [picked.value, cardChanged.value]);
  const game = games.value.find((g) => g.id === picked.value);
  return (
    <div class="game-settings">
      <nav class="game-picks">
        <button data-action="read" disabled={!c || working} onClick={() => void run("Reading the games…", (conn) => readGames(conn.link))}>
          Read from machine
        </button>
        {games.value.map((g) => (
          <button key={g.id} class={g.id === picked.value ? "picked" : ""} data-pick={g.id} onClick={() => (picked.value = g.id)}>
            <span class="title">{g.title}</span>
            <span class="detail">
              {g.settings.length === 0 ? "No settings" : `${g.settings.length} setting${g.settings.length === 1 ? "" : "s"}`}
            </span>
          </button>
        ))}
      </nav>
      {game ? <GameForm game={game} /> : <p class="muted">No games on the machine</p>}
    </div>
  );
}
