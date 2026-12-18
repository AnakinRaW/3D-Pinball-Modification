import { createHash } from "node:crypto";
import { describe, expect, it } from "vitest";
import { decodeLvglImage } from "../src/media/lvgl-image";
import { encodePicture, fitInto, roundHalfEven } from "../src/media/picture";
import { isMachineWav, mixDown, wavFormat, wavOf } from "../src/media/sound";
import { frameBytes, frameCount, rgb565Frame, sizeOfVideo, videoSize } from "../src/media/video";
import { rgb565ToRgba } from "../src/sim/screen";
import { baseName, kindOf, pathsOf } from "../src/media/media";

// the pictures tools/picture.py turned into picture files, given as the formulas of their pixels,
// with the SHA-256 of the file picture.py wrote
const W = 37;
const H = 23;
const opaque = (x: number, y: number) => [(x * 7 + y * 3) % 256, (x * x + y * 11) % 256, (y * 13 + x) % 256, 255];
const clear = (x: number, y: number) => [(x * 5 + 40) % 256, (y * 9 + x * 3) % 256, (x * y) % 256, (x + y) % 5 === 0 ? 0 : x % 3 ? 255 : (x * 37 + y) % 256];
const pixels = (f: (x: number, y: number) => number[]) => {
  const out: number[] = [];
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) out.push(...f(x, y));
  return out;
};
const sha = (b: Uint8Array) => createHash("sha256").update(b).digest("hex");

describe("pictures", () => {
  it("rounds half to even, as Python does", () => {
    expect([0.5, 1.5, 2.5, -0.5, -1.5, 2.4, 2.6].map(roundHalfEven)).toEqual([0, 2, 2, -0, -2, 2, 3]);
  });

  it("writes the bytes tools/picture.py writes, opaque and with opacity", () => {
    expect(sha(encodePicture(pixels(opaque), W, H))).toBe("b2716cfd96b1baced9474fa54351a323afc723ccc6aaba38c39412a142a43b9e");
    expect(sha(encodePicture(pixels(clear), W, H))).toBe("03e054cfca971ae120b901209236051050d8ae1272e76f39880c803705d2baf2");
  });

  it("writes a picture the viewer reads back as the screen shows it", () => {
    const p = decodeLvglImage(encodePicture(pixels(clear), W, H));
    expect([p.width, p.height, p.format]).toEqual([W, H, "RGB565A8"]);
    expect(p.rgba[3]).toBe(0);
    const o = decodeLvglImage(encodePicture([255, 255, 255, 255, 0, 0, 0, 255], 2, 1));
    expect([o.format, ...o.rgba]).toEqual(["RGB565_SWAPPED", 255, 255, 255, 255, 0, 0, 0, 255]);
  });

  it("refuses a picture larger than the screen and scales one down into it", () => {
    expect(() => encodePicture([], 321, 1)).toThrow();
    expect(fitInto(640, 480)).toEqual({ width: 320, height: 240 });
    expect(fitInto(1920, 1080)).toEqual({ width: 320, height: 180 });
    expect(fitInto(100, 50)).toEqual({ width: 100, height: 50 });
  });
});

describe("sounds", () => {
  it("writes 16-bit mono WAV at 44.1 kHz, held inside 16 bits", () => {
    const wav = wavOf(Float32Array.from([0, 0.5, -1, 2, -2]));
    expect(wavFormat(wav)).toEqual({ rate: 44100, channels: 1, bits: 16, dataAt: 44, dataBytes: 10 });
    expect(isMachineWav(wavFormat(wav))).toBe(true);
    const v = new DataView(wav.buffer);
    expect([0, 1, 2, 3, 4].map((i) => v.getInt16(44 + i * 2, true))).toEqual([0, 16384, -32768, 32767, -32768]);
  });

  it("mixes channels by their mean and tells a WAV in another format", () => {
    expect([...mixDown([Float32Array.from([1, 0]), Float32Array.from([0, 0])])]).toEqual([0.5, 0]);
    const stereo = wavOf(new Float32Array(4), 48000);
    new DataView(stereo.buffer).setUint16(22, 2, true);
    expect(isMachineWav(wavFormat(stereo))).toBe(false);
    expect(wavFormat(new Uint8Array(10))).toBeNull();
  });
});

describe("videos", () => {
  it("fits a video into the screen, or the preview into its box, and never enlarges it", () => {
    expect(videoSize(1920, 1080)).toEqual({ width: 320, height: 180 });
    expect(videoSize(160, 120)).toEqual({ width: 160, height: 120 });
    expect(videoSize(1920, 1080, true)).toEqual({ width: 114, height: 64 });
    expect(frameCount(2.02)).toBe(51);
  });

  it("packs frames high byte first and reads them back", () => {
    const f = new Uint8Array(frameBytes(2, 1));
    rgb565Frame([255, 0, 0, 255, 0, 0, 255, 255], 2, 1, f);
    expect([...f]).toEqual([0xf8, 0x00, 0x00, 0x1f]);
    const rgba = new Uint8ClampedArray(8);
    rgb565ToRgba(f, rgba);
    expect([...rgba]).toEqual([255, 0, 0, 255, 0, 0, 255, 255]);
  });

  it("takes a video's size from its slide, else from its length", () => {
    expect(sizeOfVideo("video/clip.rgb", frameBytes(100, 50) * 3, ["- {type: video, file: clip.rgb, width: 100, height: 50}"])).toEqual({ width: 100, height: 50 });
    expect(sizeOfVideo("video/clip.rgb", frameBytes(320, 240) * 2)).toEqual({ width: 320, height: 240 });
    expect(sizeOfVideo("video/preview.rgb", frameBytes(220, 64))).toEqual({ width: 220, height: 64 });
    expect(sizeOfVideo("video/clip.rgb", frameBytes(320, 180) * 7)).toEqual({ width: 320, height: 180 });
    expect(sizeOfVideo("video/clip.rgb", frameBytes(100, 61), [], { width: 100, height: 61 })).toEqual({ width: 100, height: 61 });
    expect(sizeOfVideo("video/clip.rgb", 7)).toBeNull();
  });
});

describe("dropped files", () => {
  it("names a file's kind and the game's files it becomes", () => {
    expect(kindOf({ name: "Comet Burst.PNG" })).toBe("picture");
    expect(kindOf({ name: "x", type: "video/mp4" })).toBe("video");
    expect(kindOf({ name: "theme.mp3" })).toBe("sound");
    expect(kindOf({ name: "notes.txt" })).toBeNull();
    expect(baseName("C:\\x\\Comet Burst!.PNG")).toBe("comet_burst");
    expect(pathsOf("picture", "comet", true)).toEqual(["pictures/comet.img", "pictures/comet.png"]);
    expect(pathsOf("picture", "thumbnail", false)).toEqual(["thumbnail.img"]);
    expect(pathsOf("sound", "hit", false)).toEqual(["audio/hit.wav"]);
    expect(pathsOf("video", "intro", false)).toEqual(["video/intro.rgb", "audio/intro.wav"]);
    expect(pathsOf("video", "preview", false)).toEqual(["video/preview.rgb"]);
  });
});
