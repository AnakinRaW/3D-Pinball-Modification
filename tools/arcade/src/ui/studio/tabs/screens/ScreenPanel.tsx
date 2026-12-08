// The machine's display in the studio: the pixels the firmware's screen component sends to the
// simulated display, at the panel's 320 × 240 pixels or scaled up. In the Play tab the mouse or a
// finger on the canvas is the touch panel's finger, and the touch events and gestures the firmware
// made of it are listed. In the Screens tab the canvas shows the open layout file in one of the
// scenes that build from it: a press picks the widget under it, a drag moves it, and an edge or a
// corner of the picked widget sizes it.
import { signal } from "@preact/signals";
import { useEffect, useLayoutEffect, useRef, useState } from "preact/hooks";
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
import { LAYOUT_SCENES } from "../../../../sim/layouts";
import { boxes, codeScene, commitLayout, hasLayouts, layoutName, layoutTexts, loadLayouts, picked, playTransition, previewLayout, showLayout, showsLayout, transitionsOf, type EditorModule } from "./layouts";
import { scene, scenes } from "./screen-state";

const EVENTS_SHOWN = 14;
const BUDGET_EVERY_MS = 250; // how often the budget readout follows the frames
const scale = signal<Scale>(2);
// The layout file's text in the Screens tab, open at first. It stands on a side of the screen's
// pane and takes a share of the stage, which the separator between the two panes sets.
export const textShown = signal(true);
export type TextPlace = "below" | "above" | "right" | "left";
export const PLACES: TextPlace[] = ["below", "above", "right", "left"];
export const textPlace = signal<TextPlace>("below");
export const textShare = signal(0.45);
const PLACE_LABELS: Record<TextPlace, string> = { below: "▁", above: "▔", right: "▕", left: "▏" };

// The editor's zoom of the screen: it opens at 100 %, a zoom sets the scale, and Fit fills the
// screen's pane.
export const editScale = signal(1);
export const editFit = signal(false);
const EDIT_MIN = 0.5;
const EDIT_MAX = 8;
const EDIT_STEP = 1.25; // a zoom button
const EDIT_WHEEL = 1.1; // a notch of the wheel with Ctrl
const PANE_PAD_PX = 16; // .screen-pane's padding
const FRAME_PAD_PX = 10; // .screen-frame's padding

export const editScaled = (s: number) => Math.min(EDIT_MAX, Math.max(EDIT_MIN, s));

// Gets the scale at which the screen fills a pane of the size given.
export function fitIn(widthPx: number, heightPx: number): number {
  const across = (widthPx - 2 * PANE_PAD_PX - 2 * FRAME_PAD_PX) / SCREEN_WIDTH;
  const down = (heightPx - 2 * PANE_PAD_PX - 2 * FRAME_PAD_PX) / SCREEN_HEIGHT;
  return editScaled(Math.min(across, down));
}

const zoomEdit = (from: number, by: number) => {
  editFit.value = false;
  editScale.value = editScaled(from * by);
};
const SHARE_MIN = 0.15;
const SHARE_MAX = 0.85;
const SPLIT_PX = 6; // the separator's thickness

// Gets the grid that places the screen's pane, the separator and the text on the stage.
export function splitGrid(place: TextPlace, share: number): Record<string, string> {
  const screen = `minmax(0, ${1 - share}fr)`;
  const text = `minmax(0, ${share}fr)`;
  const across = place === "right" || place === "left";
  const first = place === "left" || place === "above";
  const tracks = first ? `${text} ${SPLIT_PX}px ${screen}` : `${screen} ${SPLIT_PX}px ${text}`;
  const areas = first ? ["text", "split", "screen"] : ["screen", "split", "text"];
  return across
    ? { gridTemplateColumns: tracks, gridTemplateRows: "minmax(0, 1fr)", gridTemplateAreas: `"${areas.join(" ")}"` }
    : { gridTemplateRows: tracks, gridTemplateColumns: "minmax(0, 1fr)", gridTemplateAreas: areas.map((a) => `"${a}"`).join(" ") };
}

// Gets the text's share of the stage for the separator at a point.
export function shareAt(place: TextPlace, stage: { left: number; top: number; width: number; height: number }, x: number, y: number): number {
  const along =
    place === "right"
      ? (stage.left + stage.width - x) / stage.width
      : place === "left"
        ? (x - stage.left) / stage.width
        : place === "below"
          ? (stage.top + stage.height - y) / stage.height
          : (y - stage.top) / stage.height;
  return Math.min(SHARE_MAX, Math.max(SHARE_MIN, along));
}

// The line between the screen's pane and the text, which a drag moves.
function TextSplit({ hidden }: { hidden: boolean }) {
  const across = textPlace.value === "right" || textPlace.value === "left";
  const press = (e: MouseEvent) => {
    e.preventDefault();
    const stage = (e.currentTarget as HTMLElement).parentElement!.getBoundingClientRect();
    const onMove = (m: MouseEvent) => (textShare.value = shareAt(textPlace.value, stage, m.clientX, m.clientY));
    const onUp = () => {
      window.removeEventListener("mousemove", onMove);
      window.removeEventListener("mouseup", onUp);
    };
    window.addEventListener("mousemove", onMove);
    window.addEventListener("mouseup", onUp);
  };
  return (
    <div
      class={`screen-split ${across ? "across" : "down"}`}
      role="separator"
      aria-orientation={across ? "vertical" : "horizontal"}
      data-testid="text-split"
      hidden={hidden}
      onMouseDown={press}
    />
  );
}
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

const GRIP_PX = 5; // how far inside a picked widget's edge a press sizes it, in the screen's pixels
const HANDLE_PX = 4; // the squares on the picked widget's corners and edges, in the screen's pixels

// Gets the widget under a point: the smallest box that holds it.
export function boxAt(list: LayoutBox[], x: number, y: number): LayoutBox | undefined {
  return list
    .filter((b) => x >= b.x && x < b.x + b.width && y >= b.y && y < b.y + b.height)
    .sort((a, b) => a.width * a.height - b.width * b.height || b.index - a.index)[0];
}

// The edges of the picked widget a press takes hold of. None of them moves the widget.
export interface Grip {
  left: boolean;
  right: boolean;
  top: boolean;
  bottom: boolean;
}

// Gets the edges of a widget's box under a point, null where the point lies outside the box. A
// small box keeps its middle third for moving.
export function gripAt(b: LayoutBox, x: number, y: number): Grip | null {
  if (!boxAt([b], x, y)) return null;
  const across = Math.min(GRIP_PX, Math.max(1, Math.floor(b.width / 3)));
  const down = Math.min(GRIP_PX, Math.max(1, Math.floor(b.height / 3)));
  const left = x < b.x + across;
  const top = y < b.y + down;
  return { left, right: !left && x >= b.x + b.width - across, top, bottom: !top && y >= b.y + b.height - down };
}

// Gets the box of the picked widget under a point with the edges a press there takes hold of. A
// widget built for each item of a list has a box for every item, and the press finds the one under
// it.
export function gripOn(list: LayoutBox[], index: number | null, x: number, y: number): { box: LayoutBox; grip: Grip } | null {
  for (const box of list) {
    if (box.index !== index) continue;
    const grip = gripAt(box, x, y);
    if (grip) return { box, grip };
  }
  return null;
}

// the squares on the picked widget, as fractions of its width and height
const HANDLES = [0, 0.5, 1].flatMap((x) => [0, 0.5, 1].filter((y) => x !== 0.5 || y !== 0.5).map((y) => [x, y] as const));

const sizes = (g: Grip | null) => !!g && (g.left || g.right || g.top || g.bottom);

// Gets the mouse pointer that shows what a press does at a grip.
export function cursorOf(g: Grip | null): string {
  if (!g) return "crosshair";
  if ((g.left && g.top) || (g.right && g.bottom)) return "nwse-resize";
  if ((g.right && g.top) || (g.left && g.bottom)) return "nesw-resize";
  if (g.left || g.right) return "ew-resize";
  if (g.top || g.bottom) return "ns-resize";
  return "move";
}

// A widget moved or sized by the mouse: what it held when the press began, where the press began.
interface Drag {
  index: number;
  grip: Grip | null; // the edges that size it, null where the drag moves it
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

// Picks the widget under a press and starts moving it, or sizing it from an edge or a corner.
function startDrag(module: EditorModule, p: { x: number; y: number }): Drag | null {
  const text = layoutTexts.value[layoutName.value] ?? "";
  // the scene may have changed since the last edit, so the boxes are read afresh
  boxes.value = module.layoutBoxes(layoutName.value);
  const held = gripOn(boxes.value, picked.value, p.x, p.y);
  const grip = held?.grip ?? null;
  const sizing = sizes(grip);
  const box = sizing ? held?.box : boxAt(boxes.value, p.x, p.y);
  if (!box) {
    picked.value = null;
    return null;
  }
  picked.value = box.index;
  return {
    index: box.index,
    grip: sizing ? grip : null,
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
  const g = d.grip;
  if (!g) {
    setKeys(module, d, { x: d.start.x + dx, y: d.start.y + dy });
    return;
  }
  // a left or top edge moves the widget by what it takes from its width or height
  const v: Record<string, number> = {};
  if (g.right) v.width = Math.max(1, d.start.width + dx);
  if (g.left) {
    v.width = Math.max(1, d.start.width - dx);
    v.x = d.start.x + d.start.width - v.width;
  }
  if (g.bottom) v.height = Math.max(1, d.start.height + dy);
  if (g.top) {
    v.height = Math.max(1, d.start.height - dy);
    v.y = d.start.y + d.start.height - v.height;
  }
  setKeys(module, d, v);
}

// Copies the display's pixels into the canvas.
export function drawScreen(ctx: CanvasRenderingContext2D, m: ScreenModule): void {
  const image = ctx.createImageData(SCREEN_WIDTH, SCREEN_HEIGHT);
  rgb565ToRgba(m.screenPixels(), image.data);
  ctx.putImageData(image, 0, 0);
}

// The scenes the open layout file builds, each a button that shows the file filled with the content
// the host gives it in that scene. The file holds the form and none of the content.
function PreviewStates({ module }: { module: EditorModule }) {
  const keys = codeScene.value === null ? (LAYOUT_SCENES[layoutName.value] ?? []) : [codeScene.value];
  return (
    <div class="screen-preview-row">
      <span>Sample content</span>
      <div class="screen-preview seg" aria-label="Sample content">
      {keys.map((key) => (
        <button
          key={key}
          class={scene.value === key ? "on" : ""}
          data-preview={key}
          aria-pressed={scene.value === key}
          onClick={() => {
            scene.value = key;
            module.screenScene(key);
            boxes.value = module.layoutBoxes(layoutName.value);
          }}
        >
          {scenes.value.find((s) => s.key === key)?.label ?? key}
        </button>
      ))}
      </div>
    </div>
  );
}

// A button for each transition of the open layout file, which plays it on the screen.
function Transitions({ module }: { module: EditorModule }) {
  // the text read into the module, which the transitions follow
  void layoutTexts.value[layoutName.value];
  if (codeScene.value !== null) return null;
  const names = transitionsOf(module, layoutName.value);
  if (names.length === 0) return null;
  return (
    <div class="screen-preview-row">
      <span>Transitions</span>
      <div class="screen-preview seg" aria-label="Transitions">
        {names.map((t) => (
          <button key={t} data-transition={t} title={`Play ${t}`} onClick={() => playTransition(module, t)}>
            ▶ {t}
          </button>
        ))}
      </div>
    </div>
  );
}

export function ScreenPanel({ module, state, mode = "play" }: { module: ScreenModule | null; state: ScreenState; mode?: "play" | "edit" }) {
  const canvas = useRef<HTMLCanvasElement>(null);
  const input = useRef<TouchInput | null>(null);
  const drag = useRef<Drag | null>(null);
  const [begun, setBegun] = useState<boolean | null>(null);
  const [events, setEvents] = useState<ScreenEvent[]>([]);
  const [budget, setBudget] = useState<Budget | null>(null);
  const [cursor, setCursor] = useState("crosshair");
  const pane = useRef<HTMLDivElement>(null);
  const [paneSize, setPaneSize] = useState({ width: 0, height: 0 });
  // The pane's size, which the zoom that fills it follows. A change of size lands in the next frame,
  // so the layout it causes is not observed in the same one.
  useLayoutEffect(() => {
    const el = pane.current;
    if (!el) return;
    const measure = () =>
      setPaneSize({ width: el.clientWidth, height: el.clientHeight });
    measure();
    if (typeof ResizeObserver === "undefined") return;
    let frame = 0;
    const watch = new ResizeObserver(() => {
      cancelAnimationFrame(frame);
      frame = requestAnimationFrame(measure);
    });
    watch.observe(el);
    return () => {
      cancelAnimationFrame(frame);
      watch.disconnect();
    };
  }, [mode, module]);

  useEffect(() => {
    if (!hasScreen(module)) return;
    setBegun(module.screenBegin());
    scenes.value = module.screenScenes();
    // The previews reach the card while the game choice shows, and a card that turns to its game
    // after they have landed plays one.
    for (const file of PREVIEW_FILES) void putOnCard(module, file);
    // the screen draws the views from the layout files as the repository or the editor holds them
    if (hasLayouts(module)) loadLayouts(module);
    // The editor shows the open file in a scene that builds from it, or the scene drawn without a
    // file where the screen still shows that one.
    if (codeScene.value !== null && scene.value !== codeScene.value) codeScene.value = null;
    if (mode === "edit" && hasLayouts(module) && codeScene.value === null) showLayout(module, layoutName.value, false);
    void showScene(module, scene.value);
    input.current = new TouchInput(module);
    const ctx = canvas.current?.getContext("2d") ?? null;
    const editing = mode === "edit" && hasLayouts(module);
    let shown = -1;
    let frame = 0;
    let frames: Frame[] = [];
    let weighed = 0;
    const tick = () => {
      const rectangles = module.screenRectangles();
      if (rectangles !== shown && ctx) {
        shown = rectangles;
        drawScreen(ctx, module);
        // A view builds its widgets and lays them out over several frames, so the places of the
        // widgets follow every frame drawn.
        if (editing) {
          const fresh = (module as EditorModule).layoutBoxes(layoutName.value);
          if (JSON.stringify(fresh) !== JSON.stringify(boxes.value)) boxes.value = fresh;
        }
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
  }, [module, state, mode]);

  const at = (e: PointerEvent) => screenPoint(e.clientX, e.clientY, (e.currentTarget as HTMLCanvasElement).getBoundingClientRect());
  const layouts = hasLayouts(module);
  const edit = mode === "edit" && layouts;
  const fitted = editFit.value && paneSize.width > 0 ? fitIn(paneSize.width, paneSize.height) : editScale.value;
  const s = edit ? fitted : scale.value;
  // the mouse moves and sizes widgets where the screen shows a view of the open layout file
  const editable = edit && showsLayout(layoutName.value);
  // a widget built for each item of a list is marked on every item
  const pickedBoxes = boxes.value.filter((b) => b.index === picked.value);

  if (!hasScreen(module)) {
    return (
      <div class="stage screen-stage">
        <p class="screen-failed">The firmware's screen is not built: npm run wasm</p>
      </div>
    );
  }

  const split = edit && textShown.value && codeScene.value === null;
  return (
    <div class={`stage screen-stage${edit ? " editing" : ""}`}>
      {/* The editor's bar keeps every control in place: the samples on the left, the zoom and the
          text on the right, the text's places shown while the text is closed as well. */}
      {edit && (
        <div class="screen-toolbar">
        <PreviewStates module={module as EditorModule} />
        <Transitions module={module as EditorModule} />
        <div class="screen-tools">
          <div class="seg" aria-label="Zoom">
            <button data-action="screen-zoom-out" title="Zoom out" disabled={s <= EDIT_MIN} onClick={() => zoomEdit(s, 1 / EDIT_STEP)}>
              −
            </button>
            <span class="screen-zoom" data-testid="screen-zoom">
              {Math.round(s * 100)} %
            </span>
            <button data-action="screen-zoom-in" title="Zoom in" disabled={s >= EDIT_MAX} onClick={() => zoomEdit(s, EDIT_STEP)}>
              +
            </button>
          </div>
          <button class={editFit.value ? "on" : ""} data-action="screen-fit" aria-pressed={editFit.value} title="Fit the screen into the pane" onClick={() => (editFit.value = true)}>
            Fit
          </button>
          <button
            class={!editFit.value && editScale.value === 1 ? "on" : ""}
            data-action="screen-actual"
            aria-pressed={!editFit.value && editScale.value === 1}
            title="One pixel of the display for each pixel of the page"
            onClick={() => zoomEdit(1, 1)}
          >
            100 %
          </button>
          <button
            class={textShown.value ? "on" : ""}
            data-action="layout-text"
            aria-pressed={textShown.value}
            disabled={codeScene.value !== null}
            onClick={() => (textShown.value = !textShown.value)}
          >
            Text
          </button>
          <div class="seg" aria-label="Place of the text">
            {PLACES.map((place) => (
              <button
                key={place}
                class={textPlace.value === place ? "on" : ""}
                data-text-at={place}
                disabled={!textShown.value}
                aria-pressed={textPlace.value === place}
                title={`The text ${place === "right" || place === "left" ? `on the ${place}` : place}`}
                onClick={() => (textPlace.value = place)}
              >
                {PLACE_LABELS[place]}
              </button>
            ))}
          </div>
        </div>
        </div>
      )}
      <div class="screen-area" style={split ? splitGrid(textPlace.value, textShare.value) : undefined}>
      <div
        // a fitted screen shows no scroll bars, whose coming and going would change the fit again
        class={`screen-pane${edit && editFit.value ? " fit" : ""}`}
        ref={pane}
        onWheel={(e) => {
          // Ctrl and the wheel zoom the screen in the editor in place of the page
          if (!edit || !(e.ctrlKey || e.metaKey) || e.deltaY === 0) return;
          e.preventDefault();
          zoomEdit(s, e.deltaY < 0 ? EDIT_WHEEL : 1 / EDIT_WHEEL);
        }}
      >
      {!edit && (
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
        {!edit && budget && (
          <span class={`screen-budget${budget.over ? " over" : ""}`} data-testid="screen-budget">
            Frame {budget.worstMs.toFixed(1)} / {budget.budgetMs} ms · CPU {Math.round(budget.cpuPercent)} %
          </span>
        )}
      </div>
      )}
      <div class="screen-work">
      <div class="screen-frame">
        <canvas
          ref={canvas}
          class="screen-canvas"
          width={SCREEN_WIDTH}
          height={SCREEN_HEIGHT}
          style={{ width: `${SCREEN_WIDTH * s}px`, height: `${SCREEN_HEIGHT * s}px`, cursor: edit ? cursor : undefined }}
          onPointerDown={(e) => {
            if (edit) {
              if (!editable) return;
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
            if (!edit) input.current?.move(e.pointerId, at(e));
            else if (drag.current) moveDrag(module as EditorModule, drag.current, at(e));
            else {
              const p = at(e);
              setCursor(cursorOf(gripOn(boxes.value, picked.value, p.x, p.y)?.grip ?? null));
            }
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
        {edit && pickedBoxes.map((pickedBox, k) => (
          <div
            key={k}
            class="screen-pick"
            data-testid="screen-pick"
            style={{ left: `${pickedBox.x * s}px`, top: `${pickedBox.y * s}px`, width: `${pickedBox.width * s}px`, height: `${pickedBox.height * s}px` }}
          >
            {HANDLES.map(([x, y]) => (
              <span
                key={`${x}${y}`}
                class="screen-handle"
                style={{ left: `${x * 100}%`, top: `${y * 100}%`, width: `${HANDLE_PX * s}px`, height: `${HANDLE_PX * s}px` }}
              />
            ))}
          </div>
        ))}
      </div>
      </div>
      {begun === false && <p class="screen-failed">The touch driver did not begin</p>}
      {!edit && <ol class="screen-events">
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
      </ol>}
      </div>
      {/* the text stays built while it is closed, so Undo and Redo keep its history */}
      {edit && <TextSplit hidden={!split} />}
      {edit && (
        <div class="text-pane" hidden={!split}>
          <LayoutText module={module as EditorModule} />
        </div>
      )}
      </div>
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
  // The scenes stand under the parts of the host they belong to, in the order the host shows them.
  const groups = [...new Set(shownScenes.map((s) => s.group ?? ""))].map((group) => ({
    group,
    items: shownScenes.filter((s) => (s.group ?? "") === group),
  }));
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
        {groups.map((g) => [
          g.group && groups.length > 1 && (
            <p key={`group:${g.group}`} class="screen-scene-group" data-screen-scene-group={g.group}>
              {g.group}
            </p>
          ),
          ...g.items.map((item) => (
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
          )),
        ])}
        {firmwarePicked && <p class="muted">The firmware's host runs this game, as on the machine</p>}
        {shownScenes.length === 0 && !firmwarePicked && <p class="muted">No screens found</p>}
      </div>
    </section>
  );
}
