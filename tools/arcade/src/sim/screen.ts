// The machine's display in the WebAssembly module: the firmware's screen component draws into a
// simulated display, and the firmware's touch driver reads a simulated touch controller. This file
// turns the display's RGB565 pixels into a canvas's colors and a pointer on the canvas into the
// finger the touch controller reports.

export const SCREEN_WIDTH = 320;
export const SCREEN_HEIGHT = 240;

export type ScreenEventType =
  | "touchDown"
  | "touchMoved"
  | "touchHeld"
  | "touchUp"
  | "screenTapped"
  | "screenHeld"
  | "buttonClicked"
  | "edgeTouched"
  | "swipeStarted"
  | "swipeLetGo"
  | "menuOpened"
  | "menuClosed"
  | "sound"
  | "lights"
  | "status"
  | "mute"
  | "endGame"
  | "close"
  | "control"
  | "scene";

export interface ScreenEvent {
  type: ScreenEventType;
  x: number;
  y: number;
  ms: number;
  name?: string; // the control or the view's action a press came from, or the scene that shows
}

// what the display shows: the page of every control of the host's screens, or a
// view of the host with made-up data, as the module lists them
export interface Scene {
  key: string;
  label: string;
  // the part of the host the scene belongs to, such as "service"; the list shows it as a heading
  group?: string;
  inGame?: boolean;
}

// the module's screen functions, as firmware/sim/screen-simulator.cpp binds them
export interface ScreenModule {
  screenBegin(): boolean;
  touch(down: boolean, x: number, y: number): void;
  // a press or a release of a flipper button, 0 the left one, for the host or the scene that shows
  flipper(button: number, down: boolean): boolean;
  screenPixels(): Uint8Array;
  screenRectangles(): number;
  screenEvents(): ScreenEvent[];
  screenFrames(): { ms: number; pixels: number }[]; // the passes that sent pixels since the last call
  screenScene(key: string): boolean;
  screenScenes(): Scene[];
  screenPlay(id: string): boolean; // runs the firmware's host and starts the firmware's game of that id
  screenAnimate(on: boolean): void; // lets the sunbursts turn or stand still
  cardFile(path: string, bytes: Uint8Array): void; // puts a file on the simulated card, such as "/video/intro.rgb"
}

// a file a scene reads from the simulated card: its path there, the URL the page fetches it from,
// and what the card holds of the fetched bytes, all of them without make
export interface CardFile {
  path: string;
  url: string | undefined;
  make?: (fetched: Uint8Array) => Uint8Array;
}

// the files each module's card holds or is fetching, by path
const carded = new WeakMap<ScreenModule, Map<string, Promise<boolean>>>();
// the files the page has fetched or is fetching, by URL
const fetched = new Map<string, Promise<Uint8Array>>();

// Fetches a URL once, and again after a failed fetch.
function fetchOnce(url: string): Promise<Uint8Array> {
  const known = fetched.get(url);
  if (known) return known;
  const bytes = fetch(url)
    .then((r) => (r.ok ? r.arrayBuffer() : Promise.reject(new Error(`${url}: ${r.status}`))))
    .then((b) => new Uint8Array(b));
  bytes.catch(() => fetched.delete(url));
  fetched.set(url, bytes);
  return bytes;
}

// Puts a file on the module's card once, fetching its URL once for every module. Resolves to false
// when the checkout lacks the file or the fetch fails, and a later call fetches it again.
export function putOnCard(m: ScreenModule, file: CardFile): Promise<boolean> {
  let files = carded.get(m);
  if (!files) carded.set(m, (files = new Map()));
  const known = files.get(file.path);
  if (known) return known;
  const url = file.url;
  if (!url) return Promise.resolve(false);
  const put = fetchOnce(url)
    .then((bytes) => {
      m.cardFile(file.path, file.make ? file.make(bytes) : bytes);
      return true;
    })
    .catch(() => {
      files.delete(file.path);
      return false;
    });
  files.set(file.path, put);
  return put;
}

// a rectangle of a video's frames, in pixels
export interface FrameArea {
  x: number;
  y: number;
  width: number;
  height: number;
}

// Cuts the same rectangle out of every frame of a video of raw RGB565 frames, two bytes a pixel, as
// a smaller video of the rectangle's size.
export function cutFrames(video: Uint8Array, frameWidth: number, frameHeight: number, area: FrameArea): Uint8Array {
  const frameBytes = frameWidth * frameHeight * 2;
  const frames = Math.floor(video.length / frameBytes);
  const rowBytes = area.width * 2;
  const out = new Uint8Array(frames * area.height * rowBytes);
  for (let f = 0; f < frames; f++) {
    for (let row = 0; row < area.height; row++) {
      const from = f * frameBytes + ((area.y + row) * frameWidth + area.x) * 2;
      out.set(video.subarray(from, from + rowBytes), (f * area.height + row) * rowBytes);
    }
  }
  return out;
}

// Turns the display's pixels, RGB565 with the high byte first, into opaque RGBA. A channel of 5 or 6
// bits spreads over 8 bits with its upper bits repeated below, so white stays 255.
export function rgb565ToRgba(pixels: Uint8Array, out: Uint8ClampedArray): void {
  for (let i = 0, o = 0; i + 1 < pixels.length; i += 2, o += 4) {
    const v = (pixels[i] << 8) | pixels[i + 1];
    const r = v >> 11;
    const g = (v >> 5) & 0x3f;
    const b = v & 0x1f;
    out[o] = (r << 3) | (r >> 2);
    out[o + 1] = (g << 2) | (g >> 4);
    out[o + 2] = (b << 3) | (b >> 2);
    out[o + 3] = 255;
  }
}

// The screen's pixel under a point of the page, held inside the screen. box is the canvas's place
// on the page, drawn at any size.
export function screenPoint(clientX: number, clientY: number, box: { left: number; top: number; width: number; height: number }): { x: number; y: number } {
  const clamp = (v: number, max: number) => Math.min(max, Math.max(0, Math.floor(v)));
  return {
    x: clamp(((clientX - box.left) * SCREEN_WIDTH) / box.width, SCREEN_WIDTH - 1),
    y: clamp(((clientY - box.top) * SCREEN_HEIGHT) / box.height, SCREEN_HEIGHT - 1),
  };
}

// Follows one pointer on the screen, a mouse button or a finger, and reports it to the module as the
// touch controller's finger. A second pointer is ignored while the first is down, as the firmware
// reads one touch point.
export class TouchInput {
  private pointer: number | null = null;
  private last = { x: 0, y: 0 };

  constructor(private readonly module: Pick<ScreenModule, "touch">) {}

  down(pointerId: number, at: { x: number; y: number }): boolean {
    if (this.pointer !== null) return false;
    this.pointer = pointerId;
    this.last = at;
    this.module.touch(true, at.x, at.y);
    return true;
  }

  move(pointerId: number, at: { x: number; y: number }): void {
    if (pointerId !== this.pointer) return;
    this.last = at;
    this.module.touch(true, at.x, at.y);
  }

  // A pointer let go, cancelled or lost lifts the finger where it was last.
  up(pointerId: number): void {
    if (pointerId !== this.pointer) return;
    this.pointer = null;
    this.module.touch(false, this.last.x, this.last.y);
  }

  // Lifts a finger that is down, whichever pointer holds it.
  release(): void {
    if (this.pointer !== null) this.up(this.pointer);
  }

  get touching(): boolean {
    return this.pointer !== null;
  }
}
