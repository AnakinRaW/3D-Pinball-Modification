// The Replays view: the machine's replays from the card in the Teensy and runs opened from files,
// played back on the simulated machine, and Follow, which plays the game the machine runs now from
// the moment it is pressed. The list stands on the left, the machine in 3D or as the
// drawing in the middle, and on the right the side column in the look of the machine's screens: the
// game's name, the display, the clock with its pace and its seek bar, and the game as the replay's
// records leave it at the clock's time. The firmware plays the replay's events, so the lamps, the
// display, the sounds, the coils, the sea lion and the score come from its code. A run with a ball
// track shows the ball. A replay of the machine has none.
import { Fragment } from "preact";
import { useEffect, useRef } from "preact/hooks";
import { formatBytes } from "../../link/card-link";
import { RUN_EXTENSION } from "../../sim/recording";
import { gameAt, gameAtEnd } from "../../sim/replays";
import { SPEEDS } from "../../sim/run";
import type { Model, State } from "../../state";
import { cardChanged, connection, noCard } from "../machine/connection";
import { live, startFollow, stopFollow } from "./live-state";
import { PlayDisplay } from "../play/Play";
import { MachineStage } from "../studio/MachineStage";
import { shown } from "../studio/tabs/simulate/ball-state";
import { seaLionTurn, useMachineClock } from "../studio/tabs/simulate/Simulate";
import { busy, flashed, machine, paused, position, power, powerOff, pulled, replay, screenShown, seek, speed } from "../studio/tabs/simulate/simulate-state";
import {
  cardItems,
  cardProblem,
  deleteItem,
  diskItems,
  dropPick,
  fetched,
  itemOf,
  loading,
  openFiles,
  pickedKey,
  playItem,
  problem,
  readCard,
  type ReplayItem,
} from "./replays-state";
import "../play/play.css";
import "./replays.css";

// the seek bar's step, in µs
const SEEK_STEP_US = 100_000;

// Gets a time in µs as minutes, seconds and tenths.
export function clock(us: number): string {
  const tenths = Math.floor(us / 100_000);
  const minutes = Math.floor(tenths / 600);
  const seconds = (tenths % 600) / 10;
  return `${minutes}:${seconds.toFixed(1).padStart(4, "0")}`;
}

const points = (n: number) => n.toLocaleString("en-US");

// Gets how far the replay being fetched has come, as a share.
function loaded(): string {
  const f = fetched.value;
  return f && f.total > 0 ? `Loading ${Math.floor((f.bytes / f.total) * 100)} %` : "Loading";
}

// A replay of the list: the game, its number on the card, and once read its length and final scores.
// A replay of the card has a button that deletes it.
function ReplayRow({ item, title }: { item: ReplayItem; title: string }) {
  const picked = pickedKey.value === item.key;
  const end = item.run ? gameAtEnd(item.run) : null;
  return (
    <li class="replays-row">
      <button
        class={`replays-item${picked ? " picked" : ""}`}
        data-key={item.key}
        aria-current={picked ? "true" : undefined}
        disabled={!!loading.value}
        onClick={() => void playItem(item.key)}
      >
        <span class="replays-name">
          {title}
          {item.number !== undefined && <span class="replays-number">#{item.number}</span>}
        </span>
        <span class="replays-facts">
          {item.error ? (
            <span class="replays-error">{item.error}</span>
          ) : item.run ? (
            <>
              <span>{clock(item.run.lengthUs)}</span>
              {end!.scores.map((s, p) => (
                <span key={p} class="replays-score">
                  P{p + 1} {points(s)}
                </span>
              ))}
            </>
          ) : (
            <span data-testid={loading.value === item.key ? "replays-loading" : undefined}>{loading.value === item.key ? loaded() : formatBytes(item.bytes)}</span>
          )}
        </span>
        {item.from === "disk" && <span class="replays-file">{item.name}</span>}
      </button>
      {item.from === "card" && (
        <button
          class="replays-delete"
          data-action="replays-delete"
          title="Delete it from the card"
          disabled={!!loading.value}
          onClick={() => {
            if (confirm(`Delete ${item.name} from the card? This cannot be undone.`)) void deleteItem(item.key);
          }}
        >
          ×
        </button>
      )}
    </li>
  );
}

function ReplayList({ state }: { state: State }) {
  const picker = useRef<HTMLInputElement>(null);
  const linked = connection.value !== null;
  const changed = cardChanged.value;
  useEffect(() => void readCard(), [linked, changed]);
  const title = (game: string) => state.games.value.find((g) => g.source === "firmware" && g.id === game)?.title ?? (game || "Run");
  const following = live.value.state !== "off";
  return (
    <aside class="replays-list">
      <header class="play-marquee">
        <h2 class="play-title">Replays</h2>
      </header>
      <div class="replays-groups">
        <section class="play-group" data-testid="replays-card">
          <div class="replays-head">
            <h3>On the card</h3>
            <button class="replays-refresh" data-action="replays-refresh" disabled={!linked} title="Read the card again" onClick={() => void readCard()}>
              <span class="glyph" data-glyph="restart" aria-hidden="true" />
            </button>
          </div>
          {!linked ? (
            <p class="replays-muted">{noCard()}</p>
          ) : cardProblem.value ? (
            <p class="replays-error">{cardProblem.value}</p>
          ) : cardItems.value.length === 0 ? (
            <p class="replays-muted">No replays</p>
          ) : (
            <ul class="replays-items">
              {cardItems.value.map((i) => (
                <ReplayRow key={i.key} item={i} title={title(i.game)} />
              ))}
            </ul>
          )}
        </section>
        <section class="play-group" data-testid="replays-disk">
          <div class="replays-head">
            <h3>From a file</h3>
          </div>
          <button class="plate quiet replays-open" data-action="replays-open" disabled={!!loading.value} onClick={() => picker.current?.click()}>
            <span class="glyph" data-glyph="upload" aria-hidden="true" />
            Open
          </button>
          <input
            ref={picker}
            data-testid="replays-file"
            type="file"
            multiple
            accept={`${RUN_EXTENSION},application/json`}
            hidden
            onChange={(e) => {
              const input = e.currentTarget as HTMLInputElement;
              const files = [...(input.files ?? [])];
              input.value = "";
              void openFiles(files);
            }}
          />
          {diskItems.value.length > 0 && (
            <ul class="replays-items">
              {diskItems.value.map((i) => (
                <ReplayRow key={i.key} item={i} title={title(i.game)} />
              ))}
            </ul>
          )}
        </section>
        <section class="play-group" data-testid="replays-live">
          <div class="replays-head">
            <h3>Live</h3>
          </div>
          <button
            class={`plate replays-open${following ? "" : " quiet"}`}
            data-action="replays-live"
            aria-pressed={following}
            disabled={!linked || !!loading.value}
            title={linked ? "Play the game the machine runs now" : noCard()}
            onClick={() => (following ? stopFollow() : startFollow())}
          >
            <span class="glyph" data-glyph={following ? "pause" : "play"} aria-hidden="true" />
            {following ? "Stop" : "Follow"}
          </button>
          {following && (
            <p class={live.value.state === "failed" ? "replays-error" : "replays-muted"} data-testid="replays-live-state">
              {live.value.text}
            </p>
          )}
        </section>
      </div>
    </aside>
  );
}

// The clock of the replay that plays: play and pause, back to the start, the pace and the seek bar.
function ReplayClock({ model, state }: { model: Model; state: State }) {
  const r = replay.value;
  const on = power.value === "on" && !!r && !r.live;
  const ended = !!r && position.value >= r.run.lengthUs;
  const go = () => {
    if (!r) return;
    if (!paused.value) paused.value = true;
    // a replay the machine still writes goes on where it stopped, a whole one from its start
    else if (ended && !r.run.cut) void seek(0, model, state).then(() => (paused.value = false));
    else paused.value = false;
  };
  return (
    <>
      <div class="play-actions replays-actions" role="toolbar" aria-label="Replay">
        <button class="plate gold" data-action="replays-play" aria-pressed={on && !paused.value} disabled={!on || busy.value} onClick={go}>
          <span class="glyph" data-glyph={on && !paused.value ? "pause" : "play"} aria-hidden="true" />
          {on && !paused.value ? "Pause" : "Play"}
        </button>
        <button class="plate" data-action="replays-restart" disabled={!on || busy.value} onClick={() => void seek(0, model, state)}>
          <span class="glyph" data-glyph="restart" aria-hidden="true" />
          Start
        </button>
      </div>
      <input
        class="replays-seek"
        data-action="replays-seek"
        type="range"
        min={0}
        max={r?.run.lengthUs ?? 0}
        step={SEEK_STEP_US}
        value={position.value}
        disabled={!on || busy.value}
        aria-label="Seek"
        onChange={(e) => void seek(Number((e.currentTarget as HTMLInputElement).value), model, state)}
      />
      <div class="replays-time">
        <output data-testid="replays-time">{r ? clock(Math.min(position.value, r.run.lengthUs)) : "0:00.0"}</output>
        <span>{r ? clock(r.run.lengthUs) : "0:00.0"}</span>
      </div>
      <div class="play-option">
        <span id="replays-pace-label">Pace</span>
        <div class="play-segments" role="group" aria-labelledby="replays-pace-label" data-action="replays-pace">
          {SPEEDS.map((s) => (
            <button key={s} data-speed={String(s)} aria-pressed={speed.value === s} onClick={() => (speed.value = s)}>
              {s}×
            </button>
          ))}
        </div>
      </div>
    </>
  );
}

// The game as the replay's records leave it at the clock's time, and the replay's header.
function ReplayFacts() {
  const r = replay.value;
  if (!r) return null;
  const g = gameAt(r.run, position.value);
  const here = machine.value?.firmwareVersion() ?? "";
  return (
    <>
      <section class="play-group" data-testid="replays-game">
        <h3>Game</h3>
        <dl class="replays-facts-list">
          <dt>Phase</dt>
          <dd data-testid="replays-phase">{g.phase?.replace("_", " ") ?? "–"}</dd>
          {g.ball !== null && (
            <>
              <dt>Ball</dt>
              <dd>
                P{g.player! + 1} · {g.ball}
              </dd>
            </>
          )}
          {g.scores.map((s, p) => (
            <Fragment key={p}>
              <dt>P{p + 1}</dt>
              <dd class="replays-points" data-testid={`replays-score-${p}`}>
                {points(s)}
              </dd>
            </Fragment>
          ))}
          {g.lost > 0 && (
            <>
              <dt>Lost</dt>
              <dd>{g.lost}</dd>
            </>
          )}
          {g.modes.length > 0 && (
            <>
              <dt>Modes</dt>
              <dd>{g.modes.join(", ")}</dd>
            </>
          )}
          {g.completed.length > 0 && (
            <>
              <dt>Done</dt>
              <dd>{g.completed.join(", ")}</dd>
            </>
          )}
        </dl>
      </section>
      <section class="play-group" data-testid="replays-header">
        <h3>Replay</h3>
        <dl class="replays-facts-list">
          <dt>Firmware</dt>
          <dd class={here && here !== r.run.firmware ? "replays-differs" : undefined} title={here && here !== r.run.firmware ? `The Arcade runs ${here}` : undefined}>
            {r.run.firmware}
          </dd>
          <dt>Events</dt>
          <dd>{r.run.events.length}</dd>
          <dt>Seed</dt>
          <dd>{r.run.seed}</dd>
          {(r.run.cut || g.limit) && (
            <>
              <dt>File</dt>
              <dd class="replays-differs">{r.run.cut ? "cut off" : "size limit"}</dd>
            </>
          )}
        </dl>
      </section>
    </>
  );
}

export function ReplaysView({ model, state }: { model: Model; state: State }) {
  useMachineClock(model, state);
  // the machine goes off with the view, and the next visit picks afresh
  useEffect(
    () => () => {
      powerOff();
      dropPick();
    },
    [],
  );
  const m = machine.value;
  const on = power.value === "on";
  const picked = itemOf(pickedKey.value);
  const title = replay.value
    ? (state.games.value.find((g) => g.source === "firmware" && g.id === replay.value!.run.game)?.title ?? replay.value.run.game)
    : (picked?.game ?? "No replay");
  return (
    <main class="replays-view">
      <ReplayList state={state} />
      <div class="play-machine">
        <MachineStage
          model={model}
          state={state}
          pulled={new Set(pulled.value.keys())}
          flashed={new Set(flashed.value.keys())}
          turned={seaLionTurn()}
          moving={shown}
          screen={screenShown}
        />
      </div>
      <aside class="play-side">
        <header class="play-marquee">
          <h2 class="play-title" data-testid="replays-title">
            {title}
          </h2>
        </header>
        <div class="play-display sunburst">{m && on ? <PlayDisplay module={m} touch={false} /> : <div class="play-screen dark" data-testid="replays-dark" />}</div>
        <div class="play-body">
          <ReplayClock model={model} state={state} />
          {power.value === "missing" && <p class="errors">Not built: npm run wasm</p>}
          {problem.value && (
            <p class="errors" data-testid="replays-problem">
              {problem.value}
            </p>
          )}
          <ReplayFacts />
        </div>
      </aside>
    </main>
  );
}
