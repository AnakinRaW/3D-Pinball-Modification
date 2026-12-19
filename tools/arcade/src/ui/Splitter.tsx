// The widths of the studio's side panels, which a drag on the bar between a panel and the drawing
// changes, and whether the stage and the right panel swap their places. This browser remembers them.
import { signal } from "@preact/signals";

export const PANEL_MIN_PX = 220;
// the width the middle column keeps while a side panel grows, and the two bars beside it
export const MIDDLE_MIN_PX = 320;
const BARS_PX = 12;
const KEY = "pinball-arcade-studio-panels";

interface Panels {
  left: number;
  right: number;
  swapped: boolean;
}

function stored(): Panels {
  try {
    const v = JSON.parse(localStorage.getItem(KEY) ?? "null");
    if (v && typeof v.left === "number" && typeof v.right === "number") return { left: v.left, right: v.right, swapped: v.swapped === true };
  } catch {
    // no storage, or nothing stored
  }
  return { left: 300, right: 380, swapped: false };
}

export const panels = signal<Panels>(stored());

function remember() {
  try {
    localStorage.setItem(KEY, JSON.stringify(panels.value));
  } catch {
    // a browser without storage keeps the widths until the page reloads
  }
}

// Gets the widest a side panel grows: what the window leaves beside the other panel and the middle.
export const panelMaxPx = (side: "left" | "right") =>
  Math.max(PANEL_MIN_PX, window.innerWidth - panels.value[side === "left" ? "right" : "left"] - MIDDLE_MIN_PX - BARS_PX);

// Sets a panel's width, held between PANEL_MIN_PX and panelMaxPx(), and remembers both widths.
export function setPanel(side: "left" | "right", px: number) {
  panels.value = { ...panels.value, [side]: Math.round(Math.min(panelMaxPx(side), Math.max(PANEL_MIN_PX, px))) };
  remember();
}

// Swaps the stage and the right panel, so the right panel's file takes the middle.
export function swapPanels() {
  panels.value = { ...panels.value, swapped: !panels.value.swapped };
  remember();
}

// The bar between a side panel and the drawing. A drag moves it, a double click restores the panel's
// first width.
export function Splitter({ side }: { side: "left" | "right" }) {
  const start = (e: MouseEvent) => {
    e.preventDefault();
    const x0 = e.clientX;
    const w0 = panels.value[side];
    const move = (m: MouseEvent) => setPanel(side, side === "left" ? w0 + m.clientX - x0 : w0 - (m.clientX - x0));
    const end = () => {
      window.removeEventListener("mousemove", move);
      window.removeEventListener("mouseup", end);
      document.body.classList.remove("dragging");
    };
    document.body.classList.add("dragging");
    window.addEventListener("mousemove", move);
    window.addEventListener("mouseup", end);
  };
  return (
    <div
      class="splitter"
      data-splitter={side}
      role="separator"
      aria-orientation="vertical"
      onMouseDown={start}
      onDblClick={() => setPanel(side, side === "left" ? 300 : 380)}
    />
  );
}
