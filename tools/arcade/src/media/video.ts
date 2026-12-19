// The Studio's video files, as assets/media.md gives them: raw frames at 25 a second in RGB565,
// high byte first, with no header, beside the sound of the same name in audio/. A video larger than
// the screen is scaled down into it with its proportions kept, and a smaller one keeps its size. The
// game's preview, video/preview.rgb, fills 220 x 64 pixels and has no sound.
import { SCREEN_HEIGHT, SCREEN_WIDTH } from "../sim/screen";
import { fitInto } from "./picture";
import { mixDown, wavOf, SOUND_RATE } from "./sound";

export const VIDEO_FPS = 25;
export const PREVIEW_WIDTH = 220;
export const PREVIEW_HEIGHT = 64;
const PIXEL_BYTES = 2;

export interface Video {
  width: number;
  height: number;
  frames: Uint8Array; // every frame, row by row
  sound: Uint8Array | null; // its WAV, or null for a silent video
}

// Gets the size a video takes on the machine: inside the screen, or inside the preview's box for the
// preview.
export function videoSize(width: number, height: number, preview = false): { width: number; height: number } {
  return preview ? fitInto(width, height, PREVIEW_WIDTH, PREVIEW_HEIGHT) : fitInto(width, height, SCREEN_WIDTH, SCREEN_HEIGHT);
}

// The number of frames a video of this length holds at 25 a second.
export const frameCount = (seconds: number): number => Math.max(1, Math.round(seconds * VIDEO_FPS));

// The bytes of one frame.
export const frameBytes = (width: number, height: number): number => width * height * PIXEL_BYTES;

// Writes pixels of four bytes into a frame of RGB565, high byte first.
export function rgb565Frame(rgba: ArrayLike<number>, width: number, height: number, into: Uint8Array, at = 0): void {
  for (let i = 0; i < width * height; i++) {
    const v = ((rgba[i * 4]! >> 3) << 11) | ((rgba[i * 4 + 1]! >> 2) << 5) | (rgba[i * 4 + 2]! >> 3);
    into[at + i * 2] = v >> 8;
    into[at + i * 2 + 1] = v & 0xff;
  }
}

// the sizes a video made from a common picture takes: 4:3, 16:9, 16:10, 3:2 and square
const COMMON_SIZES = [
  [SCREEN_WIDTH, SCREEN_HEIGHT],
  [320, 180],
  [320, 200],
  [320, 213],
  [240, 240],
];

// Gets the size of a video file, which holds none: the size it was made at, else the size a slide
// gives the video's widget, else the preview's or a common size the file's length fits.
export function sizeOfVideo(path: string, length: number, slides: string[] = [], made?: { width: number; height: number } | null): { width: number; height: number } | null {
  if (made && length % frameBytes(made.width, made.height) === 0) return made;
  const name = path.split("/").pop()!;
  for (const text of slides) {
    for (const line of text.split("\n")) {
      if (!line.includes(name)) continue;
      const w = /\bwidth:\s*(\d+)/.exec(line);
      const h = /\bheight:\s*(\d+)/.exec(line);
      if (w && h && length % frameBytes(+w[1]!, +h[1]!) === 0) return { width: +w[1]!, height: +h[1]! };
    }
  }
  const sizes = name === "preview.rgb" ? [[PREVIEW_WIDTH, PREVIEW_HEIGHT]] : [...COMMON_SIZES, [PREVIEW_WIDTH, PREVIEW_HEIGHT]];
  const fits = sizes.find(([w, h]) => length > 0 && length % frameBytes(w!, h!) === 0);
  return fits ? { width: fits[0]!, height: fits[1]! } : null;
}

// Waits for an event of an element once.
const once = (target: EventTarget, ok: string, fail = "error") =>
  new Promise<void>((resolve, reject) => {
    const done = () => {
      target.removeEventListener(ok, done);
      target.removeEventListener(fail, failed);
      resolve();
    };
    const failed = () => {
      target.removeEventListener(ok, done);
      target.removeEventListener(fail, failed);
      reject(new Error("the browser cannot decode this video"));
    };
    target.addEventListener(ok, done);
    target.addEventListener(fail, failed);
  });

// Decodes a video file the browser can play into the machine's frames and, unless it is the preview
// or silent, its sound. The browser seeks to every frame's time and draws it at the machine's size.
// A file the browser cannot decode throws.
export async function videoFromFile(file: Blob, preview = false, progress: (done: number) => void = () => {}): Promise<Video> {
  const url = URL.createObjectURL(file);
  const video = document.createElement("video");
  video.muted = true;
  video.preload = "auto";
  try {
    video.src = url;
    await once(video, "loadedmetadata");
    // a recording written live, such as a WebM of MediaRecorder, names no length until the end is sought
    if (video.duration === Infinity) {
      video.currentTime = Number.MAX_SAFE_INTEGER;
      await once(video, "seeked");
    }
    if (!video.videoWidth || !Number.isFinite(video.duration)) throw new Error("the browser cannot decode this video");
    const { width, height } = videoSize(video.videoWidth, video.videoHeight, preview);
    const count = frameCount(video.duration);
    const canvas = document.createElement("canvas");
    canvas.width = width;
    canvas.height = height;
    const g = canvas.getContext("2d", { willReadFrequently: true })!;
    g.imageSmoothingQuality = "high";
    const frames = new Uint8Array(count * frameBytes(width, height));
    for (let i = 0; i < count; i++) {
      const at = Math.min(i / VIDEO_FPS, Math.max(0, video.duration - 0.001));
      if (video.currentTime !== at || i === 0) {
        video.currentTime = at;
        await once(video, "seeked");
      }
      g.drawImage(video, 0, 0, width, height);
      rgb565Frame(g.getImageData(0, 0, width, height).data, width, height, frames, i * frameBytes(width, height));
      progress((i + 1) / count);
    }
    let sound: Uint8Array | null = null;
    if (!preview) {
      try {
        const context = new OfflineAudioContext(1, 1, SOUND_RATE);
        const decoded = await context.decodeAudioData(await file.arrayBuffer());
        sound = wavOf(mixDown(Array.from({ length: decoded.numberOfChannels }, (_, c) => decoded.getChannelData(c))));
      } catch {
        sound = null;
      }
    }
    return { width, height, frames, sound };
  } finally {
    video.removeAttribute("src");
    URL.revokeObjectURL(url);
  }
}
