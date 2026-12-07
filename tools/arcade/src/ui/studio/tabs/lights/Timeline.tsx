// The open show as a timeline under the machine: a row for each track, the highest on top, and a bar
// for each step from its start to its end. A step without a length lasts until the round ends and
// draws lighter. A bar shows the effect, its targets, its colors and its length. Dragging a bar moves
// it, dragging its left end moves its start and keeps its end, dragging its right end changes its
// length. A press on the ruler or between the bars puts the playhead there and drags it along, as a
// drag of the playhead itself does. The show fills the timeline's width until a zoom sets the scale,
// and Fit fills it again. While the show plays, the timeline keeps the playhead in sight. Ctrl and
// the wheel zoom around the mouse, and the wheel
// alone runs along the time while every row fits. The head of a track names it and spreads it, which
// gives each of its steps that overlap another a row. The bar above holds Play, Pause, Loop, the
// speed, the zoom, Fit, Spread for every track and the Text button.
import { useEffect, useLayoutEffect, useRef, useState } from "preact/hooks";
import { running, speed } from "./lights-state";
import { SPEEDS } from "./Playground";
import { chain, moveStep, resizeStep, showOf, stepValue, type StepNode } from "./show-edit";
import {
  commitShow,
  looping,
  openText,
  playhead,
  playShow,
  previewShow,
  seekShow,
  selectedStep,
  selectedTrack,
  showInfo,
  spreadTracks,
  textShown,
  shownPx,
  zoom,
  zoomFit,
} from "./show-state";

const SNAP_MS = 10; // a drag moves a step by whole steps of this many ms
const MIN_BAR_PX = 6;
const ZOOM_MIN = 0.0125; // px per ms, 12.5 px for a second
const ZOOM_MAX = 3.2; // px per ms, 32 px for 10 ms
const ZOOM_STEP = 2; // a zoom button doubles or halves the scale
const WHEEL_STEP = 1.25; // a notch of the wheel
const TRACKS = 8; // ShowPlayer::TRACKS
const ROW_PX = 24; // the height of a row, as .lights-track draws it
const HEAD_PX = 92; // the width of the heads left of the tracks, as .lights-track-head draws it

const tracksUpTo = (count: number) => Array.from({ length: count }, (_, i) => i);
// Spreads a track, or folds its rows back into one.
const spreadTrack = (track: number, on: boolean) => {
  const rest = spreadTracks.value.filter((t) => t !== track);
  spreadTracks.value = on ? [...rest, track] : rest;
};

// Gets a scale of the timeline inside its limits.
export const zoomed = (pxPerMs: number, by: number) => Math.min(ZOOM_MAX, Math.max(ZOOM_MIN, pxPerMs * by));

const RIGHT_PX = 9; // the timeline's padding on the right and the line that closes the rows
const FOLLOW_PX = 24; // how far right of the heads a playhead that ran out of sight comes back

// Gets the scale at which a show of lengthMs fills a timeline widthPx wide beside the heads.
export const fitScale = (widthPx: number, lengthMs: number) => zoomed((widthPx - HEAD_PX - RIGHT_PX) / Math.max(lengthMs, 1000), 1);

// Sets the scale by a zoom, which ends the fit to the width.
const zoomBy = (by: number) => {
  zoomFit.value = false;
  zoom.value = zoomed(shownPx.value, by);
};

// Gives every step of a track a row, so steps that overlap in time take separate rows. A step goes
// into the first row that is free at its start. Returns the row of each step by its index and how
// many rows the track needs.
export function rowsOf(steps: StepNode[], lengthMs: number): { row: Map<number, number>; rows: number } {
  const row = new Map<number, number>();
  const ends: number[] = [];
  for (const s of [...steps].sort((a, b) => a.atMs - b.atMs || a.index - b.index)) {
    const end = s.forMs === null ? Math.max(lengthMs, s.atMs + 1) : s.atMs + s.forMs;
    let r = ends.findIndex((e) => e <= s.atMs);
    if (r < 0) r = ends.push(end) - 1;
    else ends[r] = end;
    row.set(s.index, r);
  }
  return { row, rows: Math.max(1, ends.length) };
}

const snap = (ms: number) => Math.round(ms / SNAP_MS) * SNAP_MS;
// a ruler mark every second, or more often where a second is wide
const tickMs = (pxPerMs: number) => (pxPerMs >= 0.4 ? 100 : pxPerMs >= 0.1 ? 500 : pxPerMs >= 0.025 ? 1000 : 5000);

export const stepLabel = (s: StepNode) => `${s.effect} ${[...s.lamps, ...(s.strip ? [s.strip] : [])].join(", ")}`;

// the colors a show names, as the show player paints them
const NAMED: Record<string, string> = { black: "#000000", white: "#ffffff", red: "#ff0000", green: "#00ff00", blue: "#0000ff", amber: "#ff7800" };

// Gets the color a step's paint shows on its bar, null where the paint is no color, as a palette.
export function paintColor(value: unknown): string | null {
  if (typeof value !== "string") return null;
  if (/^#[0-9a-f]{6}$/i.test(value)) return value;
  return NAMED[value.toLowerCase()] ?? null;
}

const seconds = (ms: number) => `${(ms / 1000).toFixed(ms % 1000 === 0 ? 0 : 2)} s`;

// Gets what a bar's tooltip says of its step: the effect and its targets, its paints and its times.
export function stepDetail(text: string, s: StepNode): string {
  const paints = ["a", "b"].map((k) => stepValue(text, s.index, k)).filter((v) => v !== undefined);
  const times = `at ${seconds(s.atMs)}, ${s.forMs === null ? "until the round ends" : `for ${seconds(s.forMs)}`}`;
  return [stepLabel(s), paints.length ? paints.join(" and ") : "", times].filter(Boolean).join(" · ");
}
// the tracks a show's timeline shows: every track a step uses, and the one above them for a new step
export const trackCount = (steps: StepNode[]) => Math.min(TRACKS, Math.max(1, ...steps.map((s) => s.track + 1)) + 1);

// Follows the mouse from a press until it lets go.
function follow(move: (dx: number) => void, done: () => void, x0: number) {
  const onMove = (e: MouseEvent) => move(e.clientX - x0);
  const onUp = () => {
    window.removeEventListener("mousemove", onMove);
    window.removeEventListener("mouseup", onUp);
    done();
  };
  window.addEventListener("mousemove", onMove);
  window.addEventListener("mouseup", onUp);
}

// What a drag on a bar takes hold of: the whole bar, its left end or its right end.
type Hold = "bar" | "start" | "end";

// Drags a bar by what it takes hold of. The left end moves the start and keeps the end, so an open
// step keeps lasting until the round ends. The moves show at once, and the text takes the whole drag
// as one step of Undo once the mouse lets go.
function dragBar(e: MouseEvent, s: StepNode, hold: Hold, lengthMs: number) {
  e.preventDefault();
  e.stopPropagation();
  selectedStep.value = s.index;
  selectedTrack.value = s.track;
  const before = openText();
  const pxPerMs = shownPx.value;
  const forMs = s.forMs ?? Math.max(SNAP_MS, lengthMs - s.atMs);
  follow(
    (dx) => {
      const dms = snap(dx / pxPerMs);
      if (hold === "end") previewShow(before, resizeStep(before, s.index, Math.max(SNAP_MS, forMs + dms)));
      else if (hold === "bar") previewShow(before, moveStep(before, s.index, Math.max(0, s.atMs + dms)));
      else {
        const endMs = s.atMs + forMs;
        const atMs = Math.min(endMs - SNAP_MS, Math.max(0, s.atMs + dms));
        previewShow(
          before,
          chain(before, [(t) => moveStep(t, s.index, atMs), (t) => (s.forMs === null ? null : resizeStep(t, s.index, endMs - atMs))]),
        );
      }
    },
    () => commitShow(before),
    e.clientX,
  );
}

export function ShowBar() {
  const info = showInfo.value;
  const tracks = trackCount(showOf(openText()).steps);
  const all = tracksUpTo(tracks).every((t) => spreadTracks.value.includes(t));
  return (
    <div class="lights-bar">
      <button class="primary" data-action="play" onClick={() => (running.value ? (running.value = false) : playShow())}>
        {running.value ? "Pause" : "Play"}
      </button>
      <button class={looping.value ? "on" : ""} data-action="loop" aria-pressed={looping.value} onClick={() => (looping.value = !looping.value)}>
        Loop
      </button>
      <div class="seg">
        {SPEEDS.map((s) => (
          <button key={s} class={s === speed.value ? "on" : ""} onClick={() => (speed.value = s)}>
            {s}×
          </button>
        ))}
      </div>
      <span class="lights-time" data-testid="playhead">
        {(playhead.value / 1000).toFixed(2)} / {((info?.lengthMs ?? 0) / 1000).toFixed(2)} s
      </span>
      <div class="seg">
        <button data-action="zoom-out" title="Zoom out" disabled={shownPx.value <= ZOOM_MIN} onClick={() => zoomBy(1 / ZOOM_STEP)}>
          −
        </button>
        <button data-action="zoom-in" title="Zoom in" disabled={shownPx.value >= ZOOM_MAX} onClick={() => zoomBy(ZOOM_STEP)}>
          +
        </button>
      </div>
      <button class={zoomFit.value ? "on" : ""} data-action="fit" aria-pressed={zoomFit.value} title="Fit the show into the width" onClick={() => (zoomFit.value = true)}>
        Fit
      </button>
      <button
        class={all ? "on" : ""}
        data-action="spread"
        aria-pressed={all}
        title="Spread every track"
        onClick={() => (spreadTracks.value = all ? [] : tracksUpTo(TRACKS))}
      >
        Spread
      </button>
      <button class={textShown.value ? "on" : ""} data-action="show-text" aria-pressed={textShown.value} onClick={() => (textShown.value = !textShown.value)}>
        Text
      </button>
    </div>
  );
}

export function Timeline() {
  const text = openText();
  const show = showOf(text);
  const info = showInfo.value;
  const lengthMs = info?.ok ? info.lengthMs : show.lengthMs;
  const box = useRef<HTMLDivElement>(null);
  const [boxPx, setBoxPx] = useState(0);
  // The timeline's width follows the stage, the separator beside the text and the text closing. A
  // change of size lands in the next frame, so the layout it causes is not observed in the same one.
  useLayoutEffect(() => {
    const el = box.current!;
    setBoxPx(el.clientWidth);
    if (typeof ResizeObserver === "undefined") return;
    let frame = 0;
    const watch = new ResizeObserver(() => {
      cancelAnimationFrame(frame);
      frame = requestAnimationFrame(() => setBoxPx(el.clientWidth));
    });
    watch.observe(el);
    return () => {
      cancelAnimationFrame(frame);
      watch.disconnect();
    };
  }, []);
  const pxPerMs = zoomFit.value && boxPx > 0 ? fitScale(boxPx, lengthMs) : zoom.value;
  useLayoutEffect(() => {
    shownPx.value = pxPerMs;
  }, [pxPerMs]);
  // A playing show keeps its playhead in sight.
  useEffect(() => {
    const el = box.current;
    if (!el || !running.value) return;
    const x = HEAD_PX + playhead.value * pxPerMs;
    if (x < el.scrollLeft + HEAD_PX || x > el.scrollLeft + el.clientWidth - RIGHT_PX) el.scrollLeft = Math.max(0, x - HEAD_PX - FOLLOW_PX);
  }, [playhead.value, running.value, pxPerMs]);
  const widthPx = Math.max(lengthMs, 1000) * pxPerMs;
  const tracks = trackCount(show.steps);
  const tick = tickMs(pxPerMs);
  const ticks = Array.from({ length: Math.floor(Math.max(lengthMs, 1000) / tick) + 1 }, (_, i) => i * tick);
  const seekAt = (e: MouseEvent) => {
    e.preventDefault();
    const x0 = e.clientX - (e.currentTarget as HTMLElement).getBoundingClientRect().left;
    seekShow(x0 / pxPerMs);
    follow((dx) => seekShow((x0 + dx) / pxPerMs), () => {}, e.clientX);
  };
  // Ctrl and the wheel zoom, and the time under the mouse stays under it. Where every row fits, the
  // wheel alone runs along the time.
  const wheel = (e: WheelEvent) => {
    const box = e.currentTarget as HTMLElement;
    if (!(e.ctrlKey || e.metaKey)) {
      if (e.deltaX !== 0 || e.shiftKey || box.scrollHeight > box.clientHeight) return;
      e.preventDefault();
      box.scrollLeft += e.deltaY;
      return;
    }
    if (e.deltaY === 0) return;
    e.preventDefault();
    const lanes = box.querySelector(".lights-lanes")!.getBoundingClientRect();
    const ms = (e.clientX - lanes.left - HEAD_PX) / pxPerMs;
    const next = zoomed(pxPerMs, e.deltaY < 0 ? WHEEL_STEP : 1 / WHEEL_STEP);
    const fromLeft = e.clientX - box.getBoundingClientRect().left;
    zoomFit.value = false;
    zoom.value = next;
    requestAnimationFrame(() => {
      box.scrollLeft = HEAD_PX + ms * next - fromLeft + (lanes.left - box.getBoundingClientRect().left + box.scrollLeft);
    });
  };
  return (
    <div class="lights-timeline" data-testid="timeline" ref={box} onWheel={wheel}>
      <div class="lights-lanes" style={{ width: `${HEAD_PX + widthPx + 1}px` }}>
        <div class="lights-ruler-row">
          <div class="lights-track-head" />
          <div class="lights-ruler" data-testid="ruler" style={{ width: `${widthPx + 1}px` }} onMouseDown={seekAt}>
            {ticks.map((t) => (
              <span key={t} class="lights-tick" style={{ left: `${t * pxPerMs}px` }}>
                {(t / 1000).toFixed(tick < 1000 ? 1 : 0)}
              </span>
            ))}
          </div>
        </div>
        {Array.from({ length: tracks }, (_, i) => tracks - 1 - i).map((track) => {
          const steps = show.steps.filter((s) => s.track === track);
          const spreadOut = spreadTracks.value.includes(track);
          const { row, rows } = spreadOut ? rowsOf(steps, lengthMs) : { row: new Map<number, number>(), rows: 1 };
          return (
          <div
            key={track}
            class={`lights-track${track === selectedTrack.value ? " on" : ""}`}
            data-track={track}
            style={{ height: `${rows * ROW_PX}px` }}
            onMouseDown={() => (selectedTrack.value = track)}
          >
            <div class="lights-track-head">
              <span>Track {track}</span>
              <button
                class={spreadOut ? "on" : ""}
                data-spread={track}
                aria-pressed={spreadOut}
                title={spreadOut ? "Fold the rows of the track" : "Spread the track"}
                onMouseDown={(e) => e.stopPropagation()}
                onClick={() => spreadTrack(track, !spreadOut)}
              >
                ⇕
              </button>
            </div>
            <div class="lights-lane" data-lane={track} style={{ width: `${widthPx + 1}px` }} onMouseDown={seekAt}>
            {steps.map((s) => {
                const open = s.forMs === null;
                const endMs = open ? Math.max(lengthMs, s.atMs) : s.atMs + s.forMs!;
                return (
                  <div
                    key={s.index}
                    class={`lights-bar-step${open ? " open" : ""}${s.index === selectedStep.value ? " on" : ""}`}
                    data-step={s.index}
                    title={stepDetail(text, s)}
                    style={{
                      left: `${s.atMs * pxPerMs}px`,
                      width: `${Math.max(MIN_BAR_PX, (endMs - s.atMs) * pxPerMs)}px`,
                      top: `${(row.get(s.index) ?? 0) * ROW_PX + 3}px`,
                    }}
                    onMouseDown={(e) => dragBar(e, s, "bar", lengthMs)}
                  >
                    <span class="lights-bar-start" data-start={s.index} onMouseDown={(e) => dragBar(e, s, "start", lengthMs)} />
                    <span class="lights-bar-label">
                      <b>{s.effect}</b> {[...s.lamps, ...(s.strip ? [s.strip] : [])].join(", ")}
                      {["a", "b"].map((k) => {
                        const c = paintColor(stepValue(text, s.index, k));
                        return c && <i key={k} class="lights-bar-paint" data-paint={k} style={{ background: c }} />;
                      })}
                      <span class="lights-bar-time">{open ? "until the end" : seconds(s.forMs!)}</span>
                    </span>
                    <span class="lights-bar-end" data-end={s.index} onMouseDown={(e) => dragBar(e, s, "end", lengthMs)} />
                  </div>
                );
              })}
            </div>
          </div>
          );
        })}
        <div
          class="lights-playhead"
          data-testid="playhead-line"
          style={{ left: `${HEAD_PX + playhead.value * pxPerMs}px` }}
          onMouseDown={(e) => {
            e.preventDefault();
            e.stopPropagation();
            const from = playhead.value;
            follow((dx) => seekShow(from + dx / pxPerMs), () => {}, e.clientX);
          }}
        >
          <i />
        </div>
      </div>
    </div>
  );
}
