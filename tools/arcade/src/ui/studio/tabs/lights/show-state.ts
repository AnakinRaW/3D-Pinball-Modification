// The light shows the Lights tab edits: the text of each .lights file of tools/arcade/lights, its
// history for Undo and Redo, the step picked, and the show on the firmware's show player at the
// playhead's time. Every change to the open file's text reads it into the player again, so its
// mistakes show at once and the machine follows. Save writes a file back through the dev server.
import { signal } from "@preact/signals";
import type { ShowInfo } from "../../../../sim/shows";
import { advance, FRAME_MS, lights, running } from "./lights-state";
import { applyChange, type Change } from "./show-edit";

export const SHOW_KEY = 200; // the layer of a light show, above the keys of the effects started by hand
export const SHOW_PRIORITY = 10;
// the path the dev server writes a show's file under, followed by the file's name
export const LIGHTS_PATH = "/lights/";
// typing within this time after the last keystroke joins the same step of Undo
const TYPING_MS = 1000;

// the .lights files of the Arcade by their names, with line feeds alone, as the editor keeps them
export const repoShows = (): Record<string, string> =>
  Object.fromEntries(
    Object.entries(import.meta.glob<string>("../../../../../lights/*.lights", { query: "?raw", import: "default", eager: true })).map(([path, text]) => [
      path.split("/").pop()!.replace(/\.lights$/, ""),
      text.replace(/\r\n?/g, "\n"),
    ]),
  );

export const showTexts = signal<Record<string, string>>(repoShows());
// the texts as the repository last held them, which tell an edited file from a written one
export const savedShows = signal<Record<string, string>>(repoShows());
export const openShow = signal<string | null>(null); // null for the playground
export const selectedStep = signal<number | null>(null);
export const selectedTrack = signal(0);
export const playhead = signal(0); // ms from the show's start
export const looping = signal(true);
export const showInfo = signal<ShowInfo | null>(null);
export const textShown = signal(false);
export const zoom = signal(0.1); // px per ms of the timeline, as a zoom set it
export const zoomFit = signal(true); // the show fills the timeline's width, until a zoom sets the scale
export const shownPx = signal(0.1); // px per ms the timeline shows
export const spreadTracks = signal<number[]>([]); // the tracks whose overlapping steps take a row each
export const foldedTracks = signal<number[]>([]); // the tracks whose steps the left panel folds away
export const showHeight = signal(260); // px of the show under the machine
export const textWidth = signal(420); // px of the show's text beside the timeline

// the millis() value the show began at, so the playhead is the module's time less it
let origin = 0;
// whether the open show is off the lamps while another tab shows, so the clock runs without it
let parked = false;

interface History {
  past: string[];
  future: string[];
  typedAt: number;
}
const histories = new Map<string, History>();
const historyOf = (name: string) => {
  let h = histories.get(name);
  if (!h) {
    h = { past: [], future: [], typedAt: -Infinity };
    histories.set(name, h);
  }
  return h;
};
// the history's length, which the panel reads so Undo and Redo follow it
export const historyMark = signal(0);

export const openText = () => (openShow.value === null ? "" : (showTexts.value[openShow.value] ?? ""));

// How a text enters a file: an edit is one step of Undo, typing joins the step of the keystrokes
// just before, a preview of a drag and a step of Undo or Redo enter no history.
export type How = "edit" | "typed" | "preview" | "history";

export function setShowText(name: string, text: string, how: How): void {
  const before = showTexts.value[name] ?? "";
  if (text === before) return;
  const h = historyOf(name);
  const now = performance.now();
  if (how === "edit" || (how === "typed" && now - h.typedAt > TYPING_MS)) h.past.push(before);
  if (how === "edit" || how === "typed") h.future = [];
  h.typedAt = how === "typed" ? now : -Infinity;
  showTexts.value = { ...showTexts.value, [name]: text };
  historyMark.value++;
  if (name === openShow.value) reloadShow();
}

// Changes the open file as one step of Undo.
export function editShow(change: Change | null): void {
  const name = openShow.value;
  if (change && name !== null) setShowText(name, applyChange(openText(), change), "edit");
}

// Shows a change to `before`, the open file's text as a drag began, without a step of Undo.
export function previewShow(before: string, change: Change | null): void {
  const name = openShow.value;
  if (name !== null) setShowText(name, change ? applyChange(before, change) : before, "preview");
}

// Takes what the previews changed since the text was `before` as one step of Undo.
export function commitShow(before: string): void {
  const name = openShow.value;
  if (name === null || openText() === before) return;
  const h = historyOf(name);
  h.past.push(before);
  h.future = [];
  historyMark.value++;
}

export const canUndo = (name: string) => historyMark.value >= 0 && historyOf(name).past.length > 0;
export const canRedo = (name: string) => historyMark.value >= 0 && historyOf(name).future.length > 0;

export function undoShow(): void {
  const name = openShow.value;
  const h = name === null ? undefined : historyOf(name);
  if (!h?.past.length || name === null) return;
  h.future.push(openText());
  setShowText(name, h.past.pop()!, "history");
}

export function redoShow(): void {
  const name = openShow.value;
  const h = name === null ? undefined : historyOf(name);
  if (!h?.future.length || name === null) return;
  h.past.push(openText());
  setShowText(name, h.future.pop()!, "history");
}

// the last ms of a round the playhead can stand on
const lastMs = (info: ShowInfo | null) => Math.max(0, (info?.lengthMs ?? 0) - 1);

// Reads the open file into the show player and puts the show at the playhead's time. A file with
// a mistake leaves the player without a show, and its lamps go dark.
export function reloadShow(): void {
  const m = lights.value;
  const name = openShow.value;
  if (!m || name === null) return;
  const info = m.showLoad(openText(), `${name}.lights`);
  showInfo.value = info;
  if (info.ok) seekShow(playhead.value);
  else advance(m, FRAME_MS);
}

// Puts the show at ms from its start: the player starts it as though it had begun that long ago,
// and the clock runs one frame so the lamps show it.
export function seekShow(ms: number): void {
  const m = lights.value;
  const info = showInfo.value;
  const target = Math.min(Math.max(0, Math.round(ms)), lastMs(info));
  playhead.value = target;
  if (!m || !info?.ok) return;
  parked = false;
  const from = Math.max(0, target - FRAME_MS);
  m.showSeek(SHOW_KEY, SHOW_PRIORITY, from);
  origin = m.nowMs() - from;
  advance(m, target - from || FRAME_MS);
  playhead.value = m.nowMs() - origin;
}

// Runs the clock for ms. With a show open the playhead follows the clock: at the show's end the show
// starts again while Loop is on, and stops and pauses the clock otherwise.
export function runClock(ms: number): void {
  const m = lights.value;
  if (!m) return;
  const info = showInfo.value;
  if (openShow.value === null || parked || !info?.ok || info.lengthMs === 0) {
    advance(m, ms);
    return;
  }
  let left = ms;
  while (left > 0) {
    const room = lastMs(info) - (m.nowMs() - origin);
    if (room >= left) {
      advance(m, left);
      break;
    }
    if (room > 0) {
      advance(m, room);
      left -= room;
    }
    if (!looping.value) {
      running.value = false;
      playhead.value = info.lengthMs;
      return;
    }
    // the jump back to the start takes the round's last ms
    m.showSeek(SHOW_KEY, SHOW_PRIORITY, 0);
    origin = m.nowMs();
    left -= 1;
  }
  playhead.value = m.nowMs() - origin;
}

// Takes the open show off the lamps and runs the clock while another tab shows, since the other
// tabs run the same module. reloadShow() puts it back at the playhead.
export function parkShow(): void {
  const m = lights.value;
  if (!m || openShow.value === null) return;
  m.showStop();
  parked = true;
  running.value = true;
}

// Starts the clock, from the show's start where the playhead stands at its end.
export function playShow(): void {
  if (openShow.value !== null && showInfo.value?.ok && playhead.value >= lastMs(showInfo.value)) seekShow(0);
  running.value = true;
}

// Puts every show back as the repository holds it, without a history.
export function revertShows(): void {
  histories.clear();
  showTexts.value = repoShows();
  savedShows.value = repoShows();
  historyMark.value++;
}

// Writes a show's file into the repository through the dev server. Returns what the server said.
export async function saveShow(name: string): Promise<string> {
  const text = showTexts.value[name] ?? "";
  try {
    const answer = await fetch(`${LIGHTS_PATH}${name}`, { method: "POST", body: text });
    const said = await answer.text();
    if (answer.ok) savedShows.value = { ...savedShows.value, [name]: text };
    return said;
  } catch (error) {
    return `not written: ${error instanceof Error ? error.message : String(error)}`;
  }
}

// A hot update of this module would leave the studio's clock running on the old signals, so the page
// reloads.
if (import.meta.hot) import.meta.hot.accept(() => location.reload());
