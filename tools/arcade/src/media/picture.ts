// The Studio's picture files, as tools/picture.py writes them: LVGL's image format with a header of
// 12 bytes, then the pixels row by row in RGB565, dithered after Floyd-Steinberg. An opaque picture
// holds each pixel high byte first, LVGL's RGB565_SWAPPED. A picture with transparent pixels is
// RGB565A8, its colors low byte first and then an alpha byte for each pixel. A picture larger than
// the screen is scaled down into it with its proportions kept.
import { SCREEN_HEIGHT, SCREEN_WIDTH } from "../sim/screen";
import { FORMATS, HEADER_BYTES, MAGIC } from "./lvgl-image";

// Floyd-Steinberg's shares of a pixel's error, in sixteenths, by the neighbor's offset
const SHARES: [number, number, number][] = [
  [1, 0, 7],
  [-1, 1, 3],
  [0, 1, 5],
  [1, 1, 1],
];

// Rounds half to even, as Python's round() does, so the dithering matches picture.py bit for bit.
export function roundHalfEven(v: number): number {
  const r = Math.round(v);
  return Math.abs(v % 1) === 0.5 && r % 2 !== 0 ? r - 1 : r;
}

// Gets the size a picture or a video takes inside a box, scaled down with its proportions kept and
// never scaled up.
export function fitInto(width: number, height: number, maxWidth = SCREEN_WIDTH, maxHeight = SCREEN_HEIGHT): { width: number; height: number } {
  const scale = Math.min(1, maxWidth / width, maxHeight / height);
  return { width: Math.max(1, Math.round(width * scale)), height: Math.max(1, Math.round(height * scale)) };
}

// The color an RGB565 value shows, back in 8 bits a channel.
export function expand565(v: number): [number, number, number] {
  const r = v >> 11;
  const g = (v >> 5) & 0x3f;
  const b = v & 0x1f;
  return [(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)];
}

// Gets the picture file of pixels given four bytes a pixel, at most the screen's size.
export function encodePicture(rgba: ArrayLike<number>, width: number, height: number): Uint8Array {
  if (!(width > 0 && width <= SCREEN_WIDTH && height > 0 && height <= SCREEN_HEIGHT)) {
    throw new Error(`a picture is at most ${SCREEN_WIDTH} x ${SCREEN_HEIGHT}, this one is ${width} x ${height}`);
  }
  const n = width * height;
  const work = Float64Array.from({ length: n * 4 }, (_, i) => rgba[i]!);
  const colors = new Uint16Array(n);
  const alphas = new Uint8Array(n);
  const clamp = (v: number) => Math.min(255, Math.max(0, roundHalfEven(v)));
  for (let y = 0; y < height; y++) {
    for (let x = 0; x < width; x++) {
      const i = y * width + x;
      const r = clamp(work[i * 4]!);
      const g = clamp(work[i * 4 + 1]!);
      const b = clamp(work[i * 4 + 2]!);
      const a = clamp(work[i * 4 + 3]!);
      const v = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
      colors[i] = v;
      alphas[i] = a;
      // a hidden pixel passes no error on
      if (a === 0) continue;
      const shown = expand565(v);
      const err = [r - shown[0], g - shown[1], b - shown[2]];
      for (const [dx, dy, part] of SHARES) {
        const nx = x + dx;
        const ny = y + dy;
        if (nx < 0 || nx >= width || ny >= height) continue;
        const j = (ny * width + nx) * 4;
        if (!(work[j + 3]! > 0)) continue;
        for (let k = 0; k < 3; k++) work[j + k] = work[j + k]! + (err[k]! * part) / 16;
      }
    }
  }
  const alpha = alphas.some((a) => a < 255);
  const out = new Uint8Array(HEADER_BYTES + n * (alpha ? 3 : 2));
  const view = new DataView(out.buffer);
  view.setUint8(0, MAGIC);
  view.setUint8(1, alpha ? FORMATS.RGB565A8 : FORMATS.RGB565_SWAPPED);
  view.setUint16(4, width, true);
  view.setUint16(6, height, true);
  view.setUint16(8, width * 2, true);
  for (let i = 0; i < n; i++) view.setUint16(HEADER_BYTES + i * 2, colors[i]!, alpha);
  if (alpha) out.set(alphas, HEADER_BYTES + n * 2);
  return out;
}
