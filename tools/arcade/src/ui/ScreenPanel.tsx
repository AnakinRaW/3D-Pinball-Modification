// The machine's display in the studio: the pixels the firmware's screen component sends to the
// simulated display, at the panel's 320 × 240 pixels or scaled up, with the mouse or a finger on the
// canvas as the touch panel's finger, and the touch events and gestures the firmware made of it.
import { signal } from "@preact/signals";
import { useEffect, useRef, useState } from "preact/hooks";
import { budgetOf, WINDOW_MS, type Budget, type Frame } from "../model/budget";
import type { State } from "../state";
import { sources } from "../sources";
import {
  cutFrames,
  putOnCard,
  rgb565ToRgba,
  SCALES,
  SCREEN_HEIGHT,
  SCREEN_WIDTH,
  screenPoint,
  TouchInput,
  type CardFile,
  type Scale,
  type Scene,
  type ScreenEvent,
  type ScreenModule,
} from "../sim/screen";

const EVENTS_SHOWN = 14;
const BUDGET_EVERY_MS = 250; // how often the budget readout follows the frames
const scale = signal<Scale>(2);
const scene = signal("games");
const scenes = signal<Scene[]>([]);
const screenSelection = signal("host");

type ScreenState = Pick<State, "games" | "selectedGame">;

function hasScreen(module: ScreenModule | null): module is ScreenModule {
  if (!module) return false;
  const functions: (keyof ScreenModule)[] = [
    "screenBegin",
    "touch",
    "screenPixels",
    "screenRectangles",
    "screenEvents",
    "screenFrames",
    "screenScene",
    "screenScenes",
    "screenPlay",
    "screenAnimate",
    "cardFile",
  ];
  const methods = module as unknown as Record<string, unknown>;
  return functions.every((name) => typeof methods[name] === "function");
}

// the files a scene reads from the simulated card, put there when the scene is picked
const SCENE_FILES: Record<string, CardFile> = {
  "boot-film": { path: "/video/intro.rgb", url: sources.introRgb },
};

// The games' previews in the game choice, each a strip of the boot film in the place of a game's
// preview of 220 × 64 pixels (games-view.h: PREVIEW_WIDTH and PREVIEW_HEIGHT)
const PREVIEW = { width: 220, height: 64 };
const PREVIEW_FILES: CardFile[] = [
  { game: "classic", x: 50, y: 88 },
  { game: "space-run", x: 50, y: 150 },
].map(({ game, x, y }) => ({
  path: `/games/${game}/video/preview.rgb`,
  url: sources.introRgb,
  make: (film: Uint8Array) => cutFrames(film, SCREEN_WIDTH, SCREEN_HEIGHT, { x, y, ...PREVIEW }),
}));

// Shows a scene once the files it reads lie on the card, unless another scene was picked meanwhile.
async function showScene(module: ScreenModule, key: string): Promise<void> {
  const file = SCENE_FILES[key];
  if (file) await putOnCard(module, file);
  if (scene.value === key) module.screenScene(key);
}

// the scene in which the firmware's host runs one of the firmware's games
const HOST_SCENE = "host";

function sceneFromPress(key: string, state: ScreenState): void {
  scene.value = key;
  // the firmware's host leads its game's screens itself, so the game stays picked
  if (key === HOST_SCENE) return;
  const found = scenes.value.find((s) => s.key === key);
  if (found?.inGame) {
    if (screenSelection.value === "host") {
      const game = state.selectedGame.value ?? state.games.value[0]?.key;
      if (game) {
        screenSelection.value = game;
        state.selectedGame.value = game;
      }
    }
  } else {
    screenSelection.value = "host";
  }
}

function pickScreenGroup(module: ScreenModule, state: ScreenState, group: string): void {
  screenSelection.value = group;
  if (group !== "host") state.selectedGame.value = group;
  // a game the firmware carries runs in the firmware's host, with its screens as the machine shows them
  const firmware = state.games.value.find((g) => g.key === group && g.source === "firmware");
  if (firmware) {
    scene.value = HOST_SCENE;
    module.screenPlay(firmware.id);
    return;
  }
  const target =
    group === "host"
      ? (scenes.value.find((s) => s.key === "games" && !s.inGame) ?? scenes.value.find((s) => !s.inGame))
      : scenes.value.find((s) => s.key === scene.value && s.inGame) ??
        scenes.value.find((s) => s.key === "game-runs" && s.inGame) ??
        scenes.value.find((s) => s.inGame);
  if (target && target.key !== scene.value) {
    scene.value = target.key;
    void showScene(module, target.key);
  }
}

const LABELS: Record<ScreenEvent["type"], string> = {
  touchDown: "Touch down",
  touchMoved: "Touch moved",
  touchHeld: "Touch held",
  touchUp: "Touch up",
  screenTapped: "Screen tapped",
  screenHeld: "Screen held",
  buttonClicked: "Button clicked",
  edgeTouched: "Edge touched",
  swipeStarted: "Swipe started",
  swipeLetGo: "Swipe let go",
  menuOpened: "Menu opened",
  menuClosed: "Menu closed",
  sound: "Menu: Sound",
  lights: "Menu: Lights",
  status: "Menu: Status",
  mute: "Menu: Mute",
  endGame: "Menu: End game",
  close: "Menu: Close",
  control: "Control",
  scene: "Scene",
};
// the events that carry no point, and those that carry the finger's x alone
const POINTLESS = new Set<ScreenEvent["type"]>([
  "buttonClicked",
  "menuOpened",
  "menuClosed",
  "sound",
  "lights",
  "status",
  "mute",
  "endGame",
  "close",
  "control",
  "scene",
]);
const X_ONLY = new Set<ScreenEvent["type"]>(["edgeTouched", "swipeStarted", "swipeLetGo"]);

// Copies the display's pixels into the canvas.
export function drawScreen(ctx: CanvasRenderingContext2D, m: ScreenModule): void {
  const image = ctx.createImageData(SCREEN_WIDTH, SCREEN_HEIGHT);
  rgb565ToRgba(m.screenPixels(), image.data);
  ctx.putImageData(image, 0, 0);
}

export function ScreenPanel({ module, state }: { module: ScreenModule | null; state: ScreenState }) {
  const canvas = useRef<HTMLCanvasElement>(null);
  const input = useRef<TouchInput | null>(null);
  const [begun, setBegun] = useState<boolean | null>(null);
  const [events, setEvents] = useState<ScreenEvent[]>([]);
  const [budget, setBudget] = useState<Budget | null>(null);

  useEffect(() => {
    if (!hasScreen(module)) return;
    setBegun(module.screenBegin());
    scenes.value = module.screenScenes();
    // The previews reach the card while the game choice shows, and a card that turns to its game
    // after they have landed plays one.
    for (const file of PREVIEW_FILES) void putOnCard(module, file);
    void showScene(module, scene.value);
    input.current = new TouchInput(module);
    const ctx = canvas.current?.getContext("2d") ?? null;
    let shown = -1;
    let frame = 0;
    let frames: Frame[] = [];
    let weighed = 0;
    const tick = () => {
      const rectangles = module.screenRectangles();
      if (rectangles !== shown && ctx) {
        shown = rectangles;
        drawScreen(ctx, module);
      }
      const fresh = module.screenEvents();
      // a press that led to another view moves the picker along
      for (const e of fresh) if (e.type === "scene" && e.name) sceneFromPress(e.name, state);
      if (fresh.length) setEvents((old) => [...fresh.reverse(), ...old].slice(0, EVENTS_SHOWN));
      // the frames of the last second weighed against the Teensy's budget, four times a second
      const sent = module.screenFrames();
      const now = sent.length ? sent[sent.length - 1].ms : (frames[frames.length - 1]?.ms ?? 0);
      frames = [...frames, ...sent].filter((f) => f.ms > now - WINDOW_MS);
      if (performance.now() - weighed >= BUDGET_EVERY_MS) {
        weighed = performance.now();
        setBudget(budgetOf(frames, now));
      }
      frame = requestAnimationFrame(tick);
    };
    frame = requestAnimationFrame(tick);
    return () => {
      cancelAnimationFrame(frame);
      // a finger still down when the studio leaves the screen lifts
      input.current?.release();
    };
  }, [module, state]);

  const at = (e: PointerEvent) => screenPoint(e.clientX, e.clientY, (e.currentTarget as HTMLCanvasElement).getBoundingClientRect());
  const s = scale.value;

  if (!hasScreen(module)) {
    return (
      <div class="stage screen-stage">
        <p class="screen-failed">The firmware's screen is not built: npm run wasm</p>
      </div>
    );
  }

  return (
    <div class="stage screen-stage">
      <div class="screen-bar">
        <div class="seg">
          {SCALES.map((k) => (
            <button key={k} class={k === s ? "on" : ""} onClick={() => (scale.value = k)}>
              {k}×
            </button>
          ))}
        </div>
        <span class="screen-size">
          {SCREEN_WIDTH} × {SCREEN_HEIGHT}
        </span>
        {budget && (
          <span class={`screen-budget${budget.over ? " over" : ""}`} data-testid="screen-budget">
            Frame {budget.worstMs.toFixed(1)} / {budget.budgetMs} ms · CPU {Math.round(budget.cpuPercent)} %
          </span>
        )}
      </div>
      <div class="screen-frame">
        <canvas
          ref={canvas}
          class="screen-canvas"
          width={SCREEN_WIDTH}
          height={SCREEN_HEIGHT}
          style={{ width: `${SCREEN_WIDTH * s}px`, height: `${SCREEN_HEIGHT * s}px` }}
          onPointerDown={(e) => {
            if (!input.current?.down(e.pointerId, at(e))) return;
            (e.currentTarget as HTMLCanvasElement).setPointerCapture?.(e.pointerId);
            e.preventDefault();
          }}
          onPointerMove={(e) => input.current?.move(e.pointerId, at(e))}
          onPointerUp={(e) => input.current?.up(e.pointerId)}
          onPointerCancel={(e) => input.current?.up(e.pointerId)}
          onLostPointerCapture={(e) => input.current?.up(e.pointerId)}
        />
      </div>
      {begun === false && <p class="screen-failed">The touch driver did not begin</p>}
      <ol class="screen-events">
        {events.map((e, i) => (
          <li key={`${e.ms}-${i}-${e.type}`} class={e.type}>
            <span class="time">{(e.ms / 1000).toFixed(2)} s</span>
            <span>
              {LABELS[e.type] ?? e.type}
              {e.name ? `: ${e.name}` : ""}
              {e.name === "slider" ? ` ${e.x} %` : ""}
            </span>
            {!POINTLESS.has(e.type) && (
              <span class="where">
                {X_ONLY.has(e.type) ? `x ${e.x}` : `${e.x}, ${e.y}`}
              </span>
            )}
          </li>
        ))}
      </ol>
    </div>
  );
}

export function ScreenScenes({ module, state }: { module: ScreenModule | null; state: ScreenState }) {
  if (!hasScreen(module)) {
    return (
      <section class="card screen-scenes">
        <h2>Screens</h2>
        <p class="screen-failed">The firmware's screen is not built: npm run wasm</p>
      </section>
    );
  }

  const hostScenes = scenes.value.filter((s) => !s.inGame);
  const gameScenes = scenes.value.filter((s) => s.inGame);
  const firmwarePicked = state.games.value.some((g) => g.key === screenSelection.value && g.source === "firmware");
  const shownScenes = screenSelection.value === "host" ? hostScenes : firmwarePicked ? [] : gameScenes;
  return (
    <section class="card screen-scenes">
      <h2>Screens</h2>
      <div class="screen-groups" aria-label="Choose Host or a game">
        <button
          class={screenSelection.value === "host" ? "active" : ""}
          data-screen-group="host"
          aria-pressed={screenSelection.value === "host"}
          onClick={() => pickScreenGroup(module, state, "host")}
        >
          Host
        </button>
        {state.games.value.map((game) => (
          <button
            key={game.key}
            class={screenSelection.value === game.key ? "active" : ""}
            data-screen-group={game.key}
            aria-pressed={screenSelection.value === game.key}
            onClick={() => pickScreenGroup(module, state, game.key)}
          >
            {game.title}
          </button>
        ))}
      </div>
      <div class="screen-scene-list" aria-label="Screens">
        {shownScenes.map((item) => (
          <button
            key={item.key}
            class={`screen-scene${scene.value === item.key ? " active" : ""}`}
            data-screen-scene={item.key}
            aria-pressed={scene.value === item.key}
            onClick={() => {
              scene.value = item.key;
              void showScene(module, item.key);
            }}
          >
            {item.label}
          </button>
        ))}
        {firmwarePicked && <p class="muted">The firmware's host runs this game, as on the machine</p>}
        {shownScenes.length === 0 && !firmwarePicked && <p class="muted">No screens found</p>}
      </div>
    </section>
  );
}
