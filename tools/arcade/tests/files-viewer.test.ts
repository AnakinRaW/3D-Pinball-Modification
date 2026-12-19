// The parts of the Files page's viewer that need no page: what a file opens as, the screen's
// pictures decoded, and the player that plays a sound or a video while its file arrives.
import { describe, expect, it } from "vitest";
import { fileKind, isYaml, readsAsText, videoSound } from "../src/ui/machine/pages/Files/kinds";
import { decodeLvglImage, FORMATS, HEADER_BYTES } from "../src/media/lvgl-image";
import { VIDEO_FPS } from "../src/media/video";
import {
  ArrivalRate,
  BLOCK_S,
  FrameTrack,
  LEAD_S,
  PlayClock,
  RESUME_S,
  SoundTrack,
  formatTime,
  framesIn,
  guessFrameSize,
  nextBlock,
  parseWav,
  samplesOf,
  startsNow,
  type AudioOut,
} from "../src/ui/viewer/player";

// Gets a picture file as tools/picture.py writes it, its pixels given row by row.
function picture(format: number, width: number, height: number, body: number[]): Uint8Array {
  const out = new Uint8Array(HEADER_BYTES + body.length);
  const view = new DataView(out.buffer);
  out[0] = 0x19;
  out[1] = format;
  view.setUint16(4, width, true);
  view.setUint16(6, height, true);
  view.setUint16(8, width * 2, true);
  out.set(body, HEADER_BYTES);
  return out;
}

// Gets a WAV file of 16-bit samples, mono unless given.
function wav(samples: number[], rate = 44100, channels = 1, bits = 16): Uint8Array {
  const dataBytes = samples.length * (bits / 8);
  const out = new Uint8Array(44 + dataBytes);
  const view = new DataView(out.buffer);
  const ascii = (at: number, s: string) => [...s].forEach((c, i) => (out[at + i] = c.charCodeAt(0)));
  ascii(0, "RIFF");
  view.setUint32(4, 36 + dataBytes, true);
  ascii(8, "WAVE");
  ascii(12, "fmt ");
  view.setUint32(16, 16, true);
  view.setUint16(20, 1, true);
  view.setUint16(22, channels, true);
  view.setUint32(24, rate, true);
  view.setUint32(28, rate * channels * (bits / 8), true);
  view.setUint16(32, channels * (bits / 8), true);
  view.setUint16(34, bits, true);
  ascii(36, "data");
  view.setUint32(40, dataBytes, true);
  samples.forEach((s, i) => (bits === 16 ? view.setInt16(44 + i * 2, s, true) : (out[44 + i] = s)));
  return out;
}

describe("what a file opens as", () => {
  it("opens text, pictures, sounds and videos by their endings, a copy as the file it came from", () => {
    expect(["config.yml", "names.YAML", "a.json", "log-a.txt", "config.yml.bak", "game.yml.part"].map(fileKind)).toEqual(
      Array(6).fill("text"),
    );
    expect(fileKind("lamp.img")).toBe("picture");
    expect(fileKind("theme.wav")).toBe("audio");
    expect(fileKind("intro.rgb")).toBe("video");
    expect(fileKind("firmware.hex")).toBe("other");
    expect(fileKind("README")).toBe("other");
  });

  it("reads UTF-8 without a zero byte as text", () => {
    expect(readsAsText(new TextEncoder().encode("größer: 1\n"))).toBe(true);
    expect(readsAsText(new Uint8Array([0x61, 0, 0x62]))).toBe(false);
    expect(readsAsText(new Uint8Array([0xff, 0xfe, 0x41]))).toBe(false);
  });

  it("pairs a video with the sound of its name, as the firmware does", () => {
    expect(videoSound("/games/a/video/clip.rgb")).toBe("/games/a/audio/clip.wav");
    expect(videoSound("/video/intro.rgb")).toBe("/audio/intro.wav");
    expect(videoSound("/tests/clip.rgb")).toBeNull();
  });

  it("paints YAML and its copies as YAML", () => {
    expect([isYaml("a.yml"), isYaml("a.yaml"), isYaml("config.yml.bak"), isYaml("a.json")]).toEqual([true, true, true, false]);
  });
});

describe("the screen's pictures", () => {
  it("decodes an opaque picture, high byte first, with white kept at 255", () => {
    // red, green, blue, white
    const p = decodeLvglImage(picture(FORMATS.RGB565_SWAPPED, 2, 2, [0xf8, 0x00, 0x07, 0xe0, 0x00, 0x1f, 0xff, 0xff]));
    expect([p.width, p.height, p.format]).toEqual([2, 2, "RGB565_SWAPPED"]);
    expect([...p.rgba]).toEqual([255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255]);
  });

  it("decodes a picture with opacity, its colors low byte first and its alpha plane behind them", () => {
    const p = decodeLvglImage(picture(FORMATS.RGB565A8, 2, 1, [0x00, 0xf8, 0x1f, 0x00, 0x80, 0x00]));
    expect(p.format).toBe("RGB565A8");
    expect([...p.rgba]).toEqual([255, 0, 0, 128, 0, 0, 255, 0]);
  });

  it("refuses a file that is no picture, an unknown format and a picture cut short", () => {
    expect(() => decodeLvglImage(new TextEncoder().encode("a: 1\nb: 2\nc: 3\n"))).toThrow("no LVGL image");
    expect(() => decodeLvglImage(picture(0x07, 1, 1, [0, 0]))).toThrow("color format 0x7");
    expect(() => decodeLvglImage(picture(FORMATS.RGB565_SWAPPED, 4, 4, [0, 0]))).toThrow("cut short");
  });
});

describe("WAV files", () => {
  it("reads the layout once the header has arrived, and nothing before", () => {
    const file = wav([0, 16384, -32768, 32767]);
    expect(parseWav(file, 30)).toBeNull();
    expect(parseWav(file, 44)).toEqual({ channels: 1, rate: 44100, bits: 16, dataAt: 44, dataBytes: 8 });
    expect(() => parseWav(new TextEncoder().encode("not a sound file"))).toThrow("no WAV file");
  });

  it("counts the whole frames that arrived and turns them into samples of -1 to 1", () => {
    const file = wav([0, 16384, -32768, 32767]);
    const f = parseWav(file)!;
    expect(framesIn(f, 44 + 5)).toBe(2);
    expect(framesIn(f, file.length + 10)).toBe(4);
    expect([...samplesOf(file, f, 1, 4)[0]]).toEqual([0.5, -1, 32767 / 32768]);
  });

  it("splits the channels of a stereo file and reads 8-bit samples around 128", () => {
    const stereo = wav([16384, -16384, 0, 32767], 22050, 2);
    expect(samplesOf(stereo, parseWav(stereo)!, 0, 2).map((c) => [...c])).toEqual([
      [0.5, 0],
      [-0.5, 32767 / 32768],
    ]);
    const eight = wav([128, 255, 0], 8000, 1, 8);
    expect([...samplesOf(eight, parseWav(eight)!, 0, 3)[0]]).toEqual([0, 127 / 128, -1]);
  });
});

describe("the clock", () => {
  it("runs while it plays and stands while paused, and seeks", () => {
    let now = 10;
    const clock = new PlayClock(() => now);
    clock.play();
    now = 12;
    expect(clock.position()).toBe(2);
    clock.pause();
    now = 20;
    expect(clock.position()).toBe(2);
    clock.seek(5);
    clock.play();
    now = 21;
    expect(clock.position()).toBe(6);
  });

  it("stops where the arrived seconds end and goes on once more have come", () => {
    let now = 0;
    const clock = new PlayClock(() => now);
    clock.play();
    now = 3;
    expect(clock.follow(2, 10)).toBe(true);
    expect([clock.playing, clock.stalled, clock.position()]).toEqual([false, true, 2]);
    expect(clock.follow(2 + RESUME_S / 2, 10)).toBe(false);
    expect(clock.follow(2 + RESUME_S, 10)).toBe(true);
    expect(clock.playing).toBe(true);
    now = 4;
    expect(clock.position()).toBe(3);
  });

  it("goes on from a stall once the file is whole, and stops at its end", () => {
    let now = 0;
    const clock = new PlayClock(() => now);
    clock.play();
    now = 9.8;
    clock.follow(9.7, 10);
    expect(clock.stalled).toBe(true);
    expect(clock.follow(10, 10)).toBe(true);
    now = 10.5;
    expect(clock.follow(10, 10)).toBe(true);
    expect([clock.playing, clock.position()]).toEqual([false, 10]);
  });
});

describe("the start while the file arrives", () => {
  const play = 100; // bytes a second playback takes

  it("starts once the file is whole, and never before RESUME_S has arrived", () => {
    expect(startsNow(1000, 1000, 0, play)).toBe(true);
    expect(startsNow(play * RESUME_S - 1, 1000, 10 * play, play)).toBe(false);
  });

  it("starts at once where the link is faster than playback with its margin", () => {
    expect(startsNow(play * RESUME_S, 100000, 2 * play, play)).toBe(true);
  });

  it("waits on a slower link until the rest comes before the playhead reaches its end", () => {
    // At half the playback's rate after the margin, the second half has to arrive first.
    const link = 0.5 * play * 1.25;
    expect(startsNow(4900, 10000, link, play)).toBe(false);
    expect(startsNow(5000, 10000, link, play)).toBe(true);
  });

  it("measures the rate from the bytes after the first chunk", () => {
    let now = 1000;
    const rate = new ArrivalRate(() => now);
    expect(rate.bytesPerS(4096)).toBe(0);
    rate.note(4096);
    now = 1500;
    expect(rate.bytesPerS(4096 + 50000)).toBe(100000);
  });
});

describe("the sound's hand-over", () => {
  it("hands blocks up to LEAD_S ahead of the playhead and never past what arrived", () => {
    expect(nextBlock(0, 1000, 0, 1000)).toEqual({ from: 0, to: BLOCK_S * 1000 });
    expect(nextBlock(0, 100, 0, 1000)).toEqual({ from: 0, to: 100 });
    expect(nextBlock(100, 100, 0, 1000)).toBeNull();
    expect(nextBlock(LEAD_S * 1000, 10000, 0, 1000)).toBeNull();
  });

  it("plays each block at its place on the clock and starts anew at the playhead after a stop", () => {
    const played: { length: number; when: number; offset: number }[] = [];
    let stopped = 0;
    const out: AudioOut = {
      currentTime: 50,
      sampleRate: 1000,
      createBuffer: (_c, length) => ({ length, copyToChannel() {} }) as never,
      play: (buffer, when, offset) => {
        played.push({ length: (buffer as { length: number }).length, when, offset });
        return { stop: () => stopped++ };
      },
    };
    const file = wav(Array(3000).fill(0), 1000);
    const sound = new SoundTrack(file, parseWav(file)!, out);
    expect(sound.duration()).toBe(3);
    const clock = new PlayClock(() => out.currentTime);
    clock.play();
    sound.handOver(clock, file.length);
    expect(played.map((p) => p.when - 50)).toEqual([0, 0.25, 0.5]);
    sound.stop();
    expect(stopped).toBe(3);
    clock.seek(2);
    played.length = 0;
    sound.handOver(clock, file.length);
    expect(played[0]).toEqual({ length: 250, when: 50, offset: 0 });
    // Only what arrived is handed over.
    sound.stop();
    clock.seek(0);
    played.length = 0;
    sound.handOver(clock, 44 + 2 * 100);
    expect(played.map((p) => p.length)).toEqual([100]);
  });
});

describe("the video's frames", () => {
  it("counts whole frames, their seconds that arrived, and the frame due", () => {
    const frames = new FrameTrack(new Uint8Array(4 * 2 * 2 * 3 + 5), 4, 2);
    expect([frames.frameBytes, frames.frames(), frames.duration()]).toEqual([16, 3, 3 / VIDEO_FPS]);
    expect(frames.arrived(16 * 2 + 3)).toBe(2 / VIDEO_FPS);
    expect(frames.frameAt(1.5 / VIDEO_FPS)).toBe(1);
    expect(frames.frameAt(99)).toBe(2);
    expect(frames.frame(1).length).toBe(16);
  });

  it("takes the screen's size where whole frames of it fill the file", () => {
    expect(guessFrameSize(320 * 240 * 2 * 260)).toEqual({ width: 320, height: 240 });
    expect(guessFrameSize(320 * 101 * 2 * 13)).toEqual({ width: 320, height: 101 });
    expect(guessFrameSize(13)).toEqual({ width: 320, height: 240 });
  });

  it("writes times as minutes, seconds and tenths", () => {
    expect([formatTime(0), formatTime(10.44), formatTime(94.8), formatTime(-1)]).toEqual(["0:00.0", "0:10.4", "1:34.8", "0:00.0"]);
  });
});
