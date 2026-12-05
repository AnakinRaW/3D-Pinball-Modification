// The machine's display in the studio: the pixels the firmware's screen component sends to the
// simulated display, at the panel's 320 × 240 pixels or scaled up, with the mouse or a finger on the
// canvas as the touch panel's finger, and the touch events and gestures the firmware made of it.
import { signal } from "@preact/signals";
import { useEffect, useRef, useState } from "preact/hooks";
import { budgetOf, WINDOW_MS, type Budget, type Frame } from "../../../../model/budget";
import type { State } from "../../../../state";
import { sources } from "../../../../sources";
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
  type ScreenEvent,
  type ScreenModule,
} from "../../../../sim/screen";
import type { LayoutBox } from "../../../../sim/layouts";
import { setKey, valueOf } from "./layout-edit";
import { LayoutText, revealPicked } from "./LayoutEditor";
import { boxes, commitLayout, hasLayouts, layoutName, layoutTexts, loadLayouts, picked, previewLayout, showsLayout, type EditorModule } from "./layouts";
import { scene, scenes } from "./screen-state";

const EVENTS_SHOWN = 14;
const BUDGET_EVERY_MS = 250; // how often the budget readout follows the frames
const scale = signal<Scale>(2);
const editing = signal(false);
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

const HANDLE_PX = 4; // the corner of a picked widget that sizes it, in the screen's pixels

// Gets the widget under a point: the smallest box that holds it.
export function boxAt(list: LayoutBox[], x: number, y: number): LayoutBox | undefined {
  return list
    .filter((b) => x >= b.x && x < b.x + b.width && y >= b.y && y < b.y + b.height)
    .sort((a, b) => a.width * a.height - b.width * b.height || b.index - a.index)[0];
}

// A widget moved or sized by the mouse: what it held when the press began, where the press began.
interface Drag {
  index: number;
  sizing: boolean;
  text: string; // the file as the press found it
  from: { x: number; y: number };
  start: { x: number; y: number; width: number; height: number };
}

const numberOf = (v: unknown, otherwise: number) => (typeof v === "number" ? v : otherwise);

const openText = () => layoutTexts.value[layoutName.value] ?? "";

// Sets keys of a widget one after another, each on the text the one before left. The screen
// follows at once, and the text takes the whole drag when it ends.
function setKeys(module: EditorModule, d: Drag, values: Record<string, number>): void {
  for (const [key, value] of Object.entries(values)) {
    if (valueOf(openText(), d.index, key) !== value) previewLayout(module, setKey(openText(), d.index, key, value));
  }
}

// Picks the widget under a press and starts moving it, or sizing it from its corner.
function startDrag(module: EditorModule, p: { x: number; y: number }): Drag | null {
  const text = layoutTexts.value[layoutName.value] ?? "";
  // the scene may have changed since the last edit, so the boxes are read afresh
  boxes.value = module.layoutBoxes();
  const shown = boxes.value.find((b) => b.index === picked.value);
  const corner = shown && p.x >= shown.x + shown.width - HANDLE_PX && p.y >= shown.y + shown.height - HANDLE_PX && boxAt([shown], p.x, p.y);
  const box = corner ? shown : boxAt(boxes.value, p.x, p.y);
  if (!box) {
    picked.value = null;
    return null;
  }
  picked.value = box.index;
  return {
    index: box.index,
    sizing: !!corner,
    text,
    from: p,
    start: {
      x: numberOf(valueOf(text, box.index, "x"), 0),
      y: numberOf(valueOf(text, box.index, "y"), 0),
      width: box.width,
      height: box.height,
    },
  };
}

function moveDrag(module: EditorModule, d: Drag, p: { x: number; y: number }): void {
  const dx = p.x - d.from.x;
  const dy = p.y - d.from.y;
  if (d.sizing) setKeys(module, d, { width: Math.max(1, d.start.width + dx), height: Math.max(1, d.start.height + dy) });
  else setKeys(module, d, { x: d.start.x + dx, y: d.start.y + dy });
}

// Copies the display's pixels into the canvas.
export function drawScreen(ctx: CanvasRenderingContext2D, m: ScreenModule): void {
  const image = ctx.createImageData(SCREEN_WIDTH, SCREEN_HEIGHT);
  rgb565ToRgba(m.screenPixels(), image.data);
  ctx.putImageData(image, 0, 0);
}

export function ScreenPanel({ module, state }: { module: ScreenModule | null; state: ScreenState }) {
  const canvas = useRef<HTMLCanvasElement>(null);
  const input = useRef<TouchInput | null>(null);
  const drag = useRef<Drag | null>(null);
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
    // the screen draws the views from the layout files as the repository or the editor holds them
    if (hasLayouts(module)) loadLayouts(module);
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
  const layouts = hasLayouts(module);
  // the mouse moves and sizes widgets where the screen shows a view of the open layout file
  const editable = layouts && editing.value && showsLayout(layoutName.value);
  const pickedBox = boxes.value.find((b) => b.index === picked.value);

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
        {layouts && (
          <button class={editing.value ? "on" : ""} data-action="edit-layout" aria-pressed={editing.value} onClick={() => (editing.value = !editing.value)}>
            Edit
          </button>
        )}
        <span class="screen-size">
          {SCREEN_WIDTH} × {SCREEN_HEIGHT}
        </span>
        {budget && (
          <span class={`screen-budget${budget.over ? " over" : ""}`} data-testid="screen-budget">
            Frame {budget.worstMs.toFixed(1)} / {budget.budgetMs} ms · CPU {Math.round(budget.cpuPercent)} %
          </span>
        )}
      </div>
      <div class="screen-work">
      <div class="screen-frame">
        <canvas
          ref={canvas}
          class="screen-canvas"
          width={SCREEN_WIDTH}
          height={SCREEN_HEIGHT}
          style={{ width: `${SCREEN_WIDTH * s}px`, height: `${SCREEN_HEIGHT * s}px` }}
          onPointerDown={(e) => {
            if (editable) {
              drag.current = startDrag(module as EditorModule, at(e));
              (e.currentTarget as HTMLCanvasElement).setPointerCapture?.(e.pointerId);
              e.preventDefault();
              return;
            }
            if (!input.current?.down(e.pointerId, at(e))) return;
            (e.currentTarget as HTMLCanvasElement).setPointerCapture?.(e.pointerId);
            e.preventDefault();
          }}
          onPointerMove={(e) => {
            if (!editable) input.current?.move(e.pointerId, at(e));
            else if (drag.current) moveDrag(module as EditorModule, drag.current, at(e));
          }}
          onPointerUp={(e) => {
            if (drag.current) {
              commitLayout(drag.current.text);
              // the text shows the picked widget once the mouse lets go, since scrolling it moves
              // the screen under the mouse
              revealPicked();
            }
            drag.current = null;
            input.current?.up(e.pointerId);
          }}
          onPointerCancel={(e) => {
            if (drag.current) commitLayout(drag.current.text);
            drag.current = null;
            input.current?.up(e.pointerId);
          }}
          onLostPointerCapture={(e) => {
            if (drag.current) commitLayout(drag.current.text);
            drag.current = null;
            input.current?.up(e.pointerId);
          }}
        />
        {editable && pickedBox && (
          <div
            class="screen-pick"
            data-testid="screen-pick"
            style={{ left: `${pickedBox.x * s}px`, top: `${pickedBox.y * s}px`, width: `${pickedBox.width * s}px`, height: `${pickedBox.height * s}px` }}
          >
            <span class="screen-handle" style={{ width: `${HANDLE_PX * s}px`, height: `${HANDLE_PX * s}px` }} />
          </div>
        )}
      </div>
      {layouts && <LayoutText module={module as EditorModule} />}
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
