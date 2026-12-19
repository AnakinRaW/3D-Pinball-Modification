// Decodes a picture of the screen, a file in LVGL's image format as tools/picture.py writes it: a
// header of 12 bytes, then the pixels row by row. The header holds the magic byte, the color format,
// the flags, the width, the height and the bytes of a row, each number little-endian.

export const HEADER_BYTES = 12;
export const MAGIC = 0x19; // LV_IMAGE_HEADER_MAGIC in LVGL's lv_image_dsc.h

// lv_color_format_t in LVGL's lv_color.h
export const FORMATS = {
  RGB888: 0x0f,
  ARGB8888: 0x10,
  XRGB8888: 0x11,
  RGB565: 0x12,
  RGB565A8: 0x14,
  RGB565_SWAPPED: 0x1b,
} as const;

export interface Picture {
  width: number;
  height: number;
  format: keyof typeof FORMATS;
  rgba: Uint8ClampedArray<ArrayBuffer>; // four bytes a pixel, row by row
}

// Spreads a channel of 5 or 6 bits over 8 bits with its upper bits repeated below, so white stays 255.
const five = (v: number) => (v << 3) | (v >> 2);
const six = (v: number) => (v << 2) | (v >> 4);

// Decodes a picture file. Fails for a file that is no picture, a format the screen does not use and
// a file shorter than its header says.
export function decodeLvglImage(bytes: Uint8Array): Picture {
  if (bytes.length < HEADER_BYTES || bytes[0] !== MAGIC) throw new Error("no LVGL image");
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const cf = bytes[1];
  const width = view.getUint16(4, true);
  const height = view.getUint16(6, true);
  const format = (Object.keys(FORMATS) as (keyof typeof FORMATS)[]).find((k) => FORMATS[k] === cf);
  if (!format) throw new Error(`color format 0x${cf.toString(16)}`);
  const perPixel = format === "RGB888" ? 3 : format === "ARGB8888" || format === "XRGB8888" ? 4 : 2;
  const stride = view.getUint16(8, true) || width * perPixel;
  const alphaBytes = format === "RGB565A8" ? width * height : 0;
  const alphaStart = HEADER_BYTES + stride * height;
  if (bytes.length < HEADER_BYTES + stride * (height - 1) + width * perPixel + alphaBytes)
    throw new Error("the picture is cut short");
  const rgba = new Uint8ClampedArray(width * height * 4);
  for (let y = 0; y < height; y++) {
    for (let x = 0; x < width; x++) {
      const i = HEADER_BYTES + y * stride + x * perPixel;
      const o = (y * width + x) * 4;
      if (perPixel === 2) {
        const v = format === "RGB565_SWAPPED" ? (bytes[i] << 8) | bytes[i + 1] : bytes[i] | (bytes[i + 1] << 8);
        rgba[o] = five(v >> 11);
        rgba[o + 1] = six((v >> 5) & 0x3f);
        rgba[o + 2] = five(v & 0x1f);
        // The alpha plane follows the colors, one byte a pixel and width bytes a row.
        rgba[o + 3] = format === "RGB565A8" ? bytes[alphaStart + y * width + x] : 255;
      } else {
        // LVGL keeps blue first.
        rgba[o] = bytes[i + 2];
        rgba[o + 1] = bytes[i + 1];
        rgba[o + 2] = bytes[i];
        rgba[o + 3] = format === "ARGB8888" ? bytes[i + 3] : 255;
      }
    }
  }
  return { width, height, format, rgba };
}
