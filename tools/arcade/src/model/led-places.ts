// Where the perimeter strips' LEDs lie on the machine in 3D, as tools/arcade/config/led-places.json
// holds it. The drawing places a strip's LEDs along its route, and the model the Blender scripts build
// from the drawing differs from it by a few millimeters wherever a wall or a cover came out another
// way. A strip's places are anchors, each an LED's index and its point in the drawing's millimeters,
// and the LEDs between two anchors lie evenly on the line between them. The stretches a strip hides
// are runs of LEDs, each its first LED and how many follow.
import type { Point, Strip } from "./playfield";

export type Anchor = [led: number, x: number, y: number];
export type Run = [first: number, count: number];

export interface StripPlaces {
  anchors: Anchor[];
  hidden: Run[];
}

// the strips' places, by the drawing's strip id
export type Places = Record<string, StripPlaces>;

// an LED of a strip where the places put it
export interface PlacedLed {
  point: Point;
  hidden: boolean;
}

// the strips whose places the file holds: the ceiling's LEDs light the backbox, not the playfield
export const PLACED_STRIPS = ["lights-perimeter-left", "lights-perimeter-right"];

// the farthest (mm) an LED of the drawing's places lies from the drawing's point
export const DRAWING_TOLERANCE = 0.3;
const MM = 10; // the anchors' points are kept to a tenth of a millimeter

const round = (v: number) => Math.round(v * MM) / MM;

// The places the drawing gives a strip, and the stretches it hides. The anchors are its first and last
// LED and as few between as keep every LED within DRAWING_TOLERANCE of the drawing's point: from each
// anchor, the next is the farthest LED for which the LEDs between still lie on the line.
export function drawingPlaces(strip: Strip): StripPlaces {
  const leds = strip.leds;
  const anchors: Anchor[] = [];
  const keep = (i: number) => anchors.push([i, round(leds[i].point[0]), round(leds[i].point[1])]);
  const straight = (from: number, to: number) => {
    const [a, b] = [leds[from].point, leds[to].point];
    for (let k = from + 1; k < to; k++) {
      const t = (k - from) / (to - from);
      const p = leds[k].point;
      if (Math.hypot(a[0] + (b[0] - a[0]) * t - p[0], a[1] + (b[1] - a[1]) * t - p[1]) > DRAWING_TOLERANCE) return false;
    }
    return true;
  };
  for (let i = 0; i < leds.length; ) {
    keep(i);
    let j = i + 1;
    while (j + 1 < leds.length && straight(i, j + 1)) j++;
    if (i + 1 >= leds.length) break;
    i = j;
  }
  const hidden: Run[] = [];
  leds.forEach((led, i) => {
    if (!led.hidden) return;
    const last = hidden[hidden.length - 1];
    if (last && last[0] + last[1] === i) last[1]++;
    else hidden.push([i, 1]);
  });
  return { anchors, hidden };
}

// Every LED of a strip of count LEDs where the places put it. An LED before the first anchor or after
// the last lies on that anchor.
export function placeLeds(count: number, places: StripPlaces): PlacedLed[] {
  const anchors = [...places.anchors].sort((a, b) => a[0] - b[0]);
  return Array.from({ length: count }, (_, i) => {
    const hidden = places.hidden.some(([first, n]) => i >= first && i < first + n);
    if (!anchors.length) return { point: [0, 0] as Point, hidden };
    const next = anchors.findIndex((a) => a[0] >= i);
    const [a, b] = next < 0 ? [anchors[anchors.length - 1], anchors[anchors.length - 1]] : next === 0 ? [anchors[0], anchors[0]] : [anchors[next - 1], anchors[next]];
    const t = b[0] === a[0] ? 0 : (i - a[0]) / (b[0] - a[0]);
    return { point: [a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t] as Point, hidden };
  });
}

// The places of every placed strip: the file's where it holds the strip, the drawing's otherwise.
export function loadPlaces(text: string | undefined, strips: Strip[]): Places {
  let file: Places = {};
  try {
    file = text ? (JSON.parse(text) as Places) : {};
  } catch {
    file = {};
  }
  const out: Places = {};
  for (const s of strips) {
    if (!PLACED_STRIPS.includes(s.id)) continue;
    const held = file[s.id];
    out[s.id] = held && Array.isArray(held.anchors) && Array.isArray(held.hidden) ? held : drawingPlaces(s);
  }
  return out;
}

// The file's text: each strip with one anchor and one run to a line, so a change shows as the lines it
// touches.
export function placesText(places: Places): string {
  const strips = Object.entries(places).map(([id, p]) => {
    const anchors = [...p.anchors].sort((a, b) => a[0] - b[0]).map((a) => `      [${a[0]}, ${round(a[1])}, ${round(a[2])}]`);
    const hidden = p.hidden.map((r) => `      [${r[0]}, ${r[1]}]`);
    return `  "${id}": {\n    "anchors": [\n${anchors.join(",\n")}\n    ],\n    "hidden": [${hidden.length ? `\n${hidden.join(",\n")}\n    ` : ""}]\n  }`;
  });
  return `{\n${strips.join(",\n")}\n}\n`;
}
