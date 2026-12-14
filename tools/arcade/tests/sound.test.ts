// The machine's sound: the commands the simulator's audio driver in the module, built by "npm run
// wasm", keeps for the browser while the firmware's sounds play, and the player that drains them
// into Web Audio, here on a fake audio context. The tests of the module are skipped where it is not
// built.
import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { describe, expect, it } from "vitest";
import { lightsOptions, loadLights } from "../src/sim/lights";
import { FOLLOW, RATE_HZ, SoundPlayer, type SoundCommand, type SoundContext, type SoundModule } from "../src/sim/sound";
import { sources } from "../src/sources";
import type { SimulateModule } from "../src/ui/studio/tabs/simulate/simulate-state";

const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);
const probe = (await loadLights()) as unknown as Partial<SimulateModule> | null;
const built = probe !== null && typeof probe.soundCommands === "function";

const FRAME_BYTES = 320 * 240 * 2; // a frame of a film, RGB565
const FILM_FRAMES = 100;
const WAV_HEADER_BYTES = 44;
const BLOCK_MS = (128 / RATE_HZ) * 1000; // a block of the audio driver

// A WAV of 16-bit PCM at 44.1 kHz, mono, as the audio driver plays it, holding samples of a quiet tone.
function wav(samples: number): Uint8Array {
  const bytes = new Uint8Array(WAV_HEADER_BYTES + samples * 2);
  const v = new DataView(bytes.buffer);
  const text = (at: number, s: string) => [...s].forEach((ch, i) => v.setUint8(at + i, ch.charCodeAt(0)));
  text(0, "RIFF");
  v.setUint32(4, bytes.length - 8, true);
  text(8, "WAVE");
  text(12, "fmt ");
  v.setUint32(16, 16, true);
  v.setUint16(20, 1, true);
  v.setUint16(22, 1, true);
  v.setUint32(24, RATE_HZ, true);
  v.setUint32(28, RATE_HZ * 2, true);
  v.setUint16(32, 2, true);
  v.setUint16(34, 16, true);
  text(36, "data");
  v.setUint32(40, samples * 2, true);
  for (let i = 0; i < samples; i++) v.setInt16(WAV_HEADER_BYTES + i * 2, Math.round(1000 * Math.sin(i / 10)), true);
  return bytes;
}

describe.runIf(built)("the simulator's audio driver", () => {
  // Starts the host with the boot film and, unless null, its sound on the card.
  async function start(sound: Uint8Array | null): Promise<SimulateModule> {
    const m = (await loadLights()) as unknown as SimulateModule;
    expect(m.setUp(sources.configYml.replace(/boot_film: \w+/, "boot_film: true"))).toBe(true);
    expect(m.screenBegin()).toBe(true);
    m.cardFile("/video/intro.rgb", new Uint8Array(FRAME_BYTES * FILM_FRAMES));
    if (sound) m.cardFile("/audio/intro.wav", sound);
    m.screenScene("host");
    return m;
  }

  // Runs the machine a millisecond at a time until a command of a type comes, for at most ms.
  function runUntil(m: SimulateModule, type: SoundCommand["type"], ms: number): { command: SoundCommand; atMs: number; all: SoundCommand[] } | null {
    const all: SoundCommand[] = [];
    for (let t = 0; t < ms; t++) {
      m.step(1);
      for (const c of m.soundCommands()) {
        all.push(c);
        if (c.type === type) return { command: c, atMs: m.nowMs(), all };
      }
    }
    return null;
  }

  it("queues the boot film's sound on the music channel, after the channels' volumes", async () => {
    const m = await start(wav(RATE_HZ));
    const played = runUntil(m, "play", 5000);
    expect(played).not.toBeNull();
    const { command, all } = played!;
    expect(command).toMatchObject({ channel: 0, path: "/audio/intro.wav", loop: false, fromSamples: 0 });
    expect(command.number).toBeGreaterThan(0);
    expect(command.level).toBeGreaterThan(0);
    for (let c = 0; c < 4; c++) expect(all.some((x) => x.type === "volume" && x.channel === c)).toBe(true);
    expect(m.cardBytes("/audio/intro.wav")?.length).toBe(WAV_HEADER_BYTES + RATE_HZ * 2);
    expect(m.cardBytes("/audio/missing.wav")).toBeNull();
  });

  it("ends a sound at its file's length, with the firmware's SOUND_ENDED and an end for the browser", async () => {
    const samples = RATE_HZ / 2;
    const m = await start(wav(samples));
    const played = runUntil(m, "play", 5000)!;
    m.dispatched();
    const ended = runUntil(m, "end", 5000);
    expect(ended).not.toBeNull();
    expect(ended!.command).toMatchObject({ channel: 0, number: played.command.number });
    const lastingMs = ended!.command.ms - played.command.ms;
    // the channel reads the file's first piece from the card in its first blocks
    expect(lastingMs).toBeGreaterThanOrEqual((samples / RATE_HZ) * 1000);
    expect(lastingMs).toBeLessThan((samples / RATE_HZ) * 1000 + 4 * BLOCK_MS);
    m.step(2);
    const events = m.dispatched().events.filter((e) => e.type === "soundEnded");
    expect(events).toEqual([expect.objectContaining({ source: 0, payload: played.command.number })]);
  });

  it("ends a missing file at once", async () => {
    const m = await start(null);
    const played = runUntil(m, "play", 5000)!;
    const ended = runUntil(m, "end", 100);
    expect(ended).not.toBeNull();
    expect(ended!.command.number).toBe(played.command.number);
    expect(ended!.atMs - played.atMs).toBeLessThan(4 * BLOCK_MS);
  });
});

// A fake audio context that records the sources it starts and decodes every file to a set length.
function fakeContext(durationS: number) {
  const started: { offset: number; loop: boolean; rate: { value: number }; stopped: boolean; bytes: number }[] = [];
  const gains: { value: number }[] = [];
  const decoded: number[] = [];
  let pending = 0;
  const ctx = {
    currentTime: 0,
    state: "running",
    destination: {},
    createGain() {
      const gain = { value: 1, setTargetAtTime(target: number) { gain.value = target; } };
      gains.push(gain);
      return { gain, connect() {}, disconnect() {} };
    },
    createBufferSource() {
      const s = {
        buffer: null as { duration: number; bytes?: number } | null,
        loop: false,
        playbackRate: { value: 1 },
        onended: null as (() => void) | null,
        connect() {},
        disconnect() {},
        start(_when: number, offset: number) {
          started.push({ offset, loop: s.loop, rate: s.playbackRate, stopped: false, bytes: s.buffer?.bytes ?? 0 });
          record = started[started.length - 1];
        },
        stop() {
          if (record) record.stopped = true;
        },
      };
      let record: (typeof started)[number] | null = null;
      return s;
    },
    decodeAudioData(data: ArrayBuffer) {
      decoded.push(data.byteLength);
      pending++;
      return Promise.resolve({ duration: durationS, bytes: data.byteLength }).finally(() => pending--);
    },
    resume() {
      ctx.state = "running";
      return Promise.resolve();
    },
    suspend() {
      ctx.state = "suspended";
      return Promise.resolve();
    },
  };
  return { ctx, started, gains, decoded };
}

// A module that hands the player the commands a test queues.
function fakeModule(nowMs = 0) {
  const m = {
    queued: [] as SoundCommand[],
    nowMs: () => nowMs,
    at(ms: number) {
      nowMs = ms;
    },
    soundCommands() {
      const out = m.queued;
      m.queued = [];
      return out;
    },
    cardBytes: (path: string) => (path.startsWith("/audio/") ? new Uint8Array(path.length) : null),
  };
  return m;
}

const play = (channel: number, number: number, path: string, ms: number, extra: Partial<SoundCommand> = {}): SoundCommand => ({
  type: "play",
  channel,
  number,
  path,
  loop: false,
  fromSamples: 0,
  level: 0.5,
  ms,
  ...extra,
});
const settle = () => new Promise((r) => setTimeout(r, 0));

describe("the machine's sound in the browser", () => {
  it("plays a started sound from the card where the module's clock has it, at the channel's volume", async () => {
    const f = fakeContext(10);
    const player = new SoundPlayer(() => f.ctx as unknown as SoundContext);
    const m = fakeModule(1250);
    m.queued.push({ ...play(0, 0, "", 0), type: "volume", level: 0.25 }, play(0, 7, "/audio/intro.wav", 1000, { fromSamples: RATE_HZ, level: 0.25 }));
    player.follow(m as SoundModule, false, 1);
    await settle();
    expect(f.decoded).toEqual(["/audio/intro.wav".length]);
    expect(f.started).toHaveLength(1);
    // one second played before the command, and the module's clock ran 250 ms since
    expect(f.started[0].offset).toBeCloseTo(1.25);
    expect(f.gains[0].value).toBe(0.25);
    expect(player.sounding(0)).toBe(true);
  });

  it("decodes a file once and starts only the last of several starts on a channel in a frame", async () => {
    const f = fakeContext(10);
    const player = new SoundPlayer(() => f.ctx as unknown as SoundContext);
    const m = fakeModule(0);
    m.queued.push(play(1, 1, "/audio/bumper.wav", 0), play(1, 2, "/audio/bumper.wav", 0), play(2, 3, "/audio/bumper.wav", 0));
    player.follow(m as SoundModule, false, 1);
    await settle();
    expect(f.decoded).toHaveLength(1);
    expect(f.started).toHaveLength(2);
  });

  it("stops a channel on a stop, and on an end only of the sound that plays", async () => {
    const f = fakeContext(10);
    const player = new SoundPlayer(() => f.ctx as unknown as SoundContext);
    const m = fakeModule(0);
    m.queued.push(play(0, 4, "/audio/theme.wav", 0, { loop: true }), play(1, 5, "/audio/bumper.wav", 0));
    player.follow(m as SoundModule, false, 1);
    await settle();
    expect(f.started.map((s) => s.loop)).toEqual([true, false]);
    m.queued.push({ ...play(0, 3, "", 0), type: "end" }, { ...play(1, 0, "", 0), type: "stop" });
    player.follow(m as SoundModule, false, 1);
    expect(f.started.map((s) => s.stopped)).toEqual([false, true]);
    m.queued.push({ ...play(0, 4, "", 0), type: "end" });
    player.follow(m as SoundModule, false, 1);
    expect(f.started[0].stopped).toBe(true);
    expect(player.sounding(0)).toBe(false);
  });

  it("starts no sound that has ended by the time the browser takes it, and wraps one that loops", async () => {
    const f = fakeContext(2);
    const player = new SoundPlayer(() => f.ctx as unknown as SoundContext);
    const m = fakeModule(3000);
    m.queued.push(play(1, 1, "/audio/bumper.wav", 0), play(0, 2, "/audio/theme.wav", 0, { loop: true }));
    player.follow(m as SoundModule, false, 1);
    await settle();
    expect(f.started).toHaveLength(1);
    expect(f.started[0].loop).toBe(true);
    expect(f.started[0].offset).toBeCloseTo(1);
  });

  it("holds the sound while paused, follows the clock's pace and ends everything when the machine goes", async () => {
    const f = fakeContext(10);
    const player = new SoundPlayer(() => f.ctx as unknown as SoundContext);
    const m = fakeModule(0);
    m.queued.push(play(0, 1, "/audio/intro.wav", 0));
    player.follow(m as SoundModule, false, 1);
    await settle();
    player.follow(m as SoundModule, true, 1);
    expect(f.ctx.state).toBe("suspended");
    player.follow(m as SoundModule, false, 4);
    expect(f.ctx.state).toBe("running");
    expect(f.started[0].rate.value).toBe(4);
    player.follow(null, false, 4);
    expect(f.started[0].stopped).toBe(true);
    expect(player.sounding(0)).toBe(false);
  });

  it("drains the commands without a sound where the browser has no audio context", () => {
    const player = new SoundPlayer(() => null);
    const m = fakeModule(0);
    m.queued.push(play(0, 1, "/audio/intro.wav", 0));
    player.follow(m as SoundModule, false, 1);
    expect(m.queued).toEqual([]);
    expect(player.sounding(0)).toBe(false);
  });

  it("follows the module's clock while a sound plays: bends its pace a little when it drifts, and jumps back after a lost frame", async () => {
    const f = fakeContext(30);
    const player = new SoundPlayer(() => f.ctx as unknown as SoundContext);
    const m = fakeModule(1000);
    m.queued.push(play(0, 1, "/audio/intro.wav", 1000));
    player.follow(m as SoundModule, false, 1);
    await settle();
    expect(f.started).toHaveLength(1);
    // both clocks run 2 s together: the pace stays the clock's
    f.ctx.currentTime = 2;
    m.at(3000);
    player.follow(m as SoundModule, false, 1);
    expect(f.started[0].rate.value).toBe(1);
    // the module runs 40 ms behind the audio: the sound slows by the bend that 40 ms asks for
    f.ctx.currentTime = 3;
    m.at(3960);
    player.follow(m as SoundModule, false, 1);
    expect(f.started[0].rate.value).toBeCloseTo(1 - Math.min(FOLLOW.bend, 0.04 * FOLLOW.gain), 6);
    expect(f.started).toHaveLength(1);
    // a long frame costs the module 1.2 s: the sound starts again where the module's clock has it
    f.ctx.currentTime = 4.2;
    m.at(3960);
    player.follow(m as SoundModule, false, 1);
    expect(f.started).toHaveLength(2);
    expect(f.started[0].stopped).toBe(true);
    expect(f.started[1].offset).toBeCloseTo(2.96, 6);
  });

  it("leaves a sound alone while the browser holds the audio context before a gesture", async () => {
    const f = fakeContext(30);
    const player = new SoundPlayer(() => f.ctx as unknown as SoundContext);
    const m = fakeModule(0);
    m.queued.push(play(0, 1, "/audio/intro.wav", 0));
    player.follow(m as SoundModule, false, 1);
    await settle();
    f.ctx.state = "suspended";
    m.at(5000);
    player.follow(m as SoundModule, false, 1);
    expect(f.started).toHaveLength(1);
    // the gesture wakes it 5 s behind the module, and the sound jumps there once
    f.ctx.state = "running";
    f.ctx.currentTime = 0.01;
    player.follow(m as SoundModule, false, 1);
    expect(f.started).toHaveLength(2);
    expect(f.started[1].offset).toBeCloseTo(5, 6);
  });
});
