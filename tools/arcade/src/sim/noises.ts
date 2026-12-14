// The kit's own noises in the browser, beside the firmware's sounds of sound.ts: the steel ball rolling on
// the plywood, its knocks against wood, rubber and metal, the bell it strikes, a bumper's coil pulling in,
// and the flippers and the plunger. They come from the recordings of the kit in assets/sounds, cut as the
// trailer's soundtrack cuts them, and from a knock built as the intro's soundtrack builds the drain's. The
// roll follows the ball's speed: a faster ball rolls louder and a little higher, as roll.py lays the
// intro's roll out. Virtual play reports every noise; the roll is set each frame.
import { sources } from "../sources";

// what a noise is, for the part the ball met or the mechanics that moved
export type Noise = "wood" | "rubber" | "metal" | "bell" | "coil" | "flipUp" | "flipDown" | "plunger";

// Gets the noise of a hit on a part of the trailer's snapshot. The bell rings; the sea lion's ball and
// the steel parts clack as two balls knocked together do; a rubber thuds; everything else is the kit's
// wood or plastic and knocks.
export function noiseOf(part: string): Noise {
  if (part.startsWith("bell")) return "bell";
  if (/^sea-lion-(ball|pompom)|screw|rail|rod|kicker|^target|^deco-target|^scoop/.test(part)) return "metal";
  if (part.includes("rubber")) return "rubber";
  return "wood";
}

// The roll's level and pace at a speed, mm/s: the recording's steady rolling plays at full level at
// cruise, up to top times as loud for a faster ball, and its pace bends between the rates with the fourth
// root of the speed, as roll.py bends it. Cruise is the speed of a ball coming down the board from the
// top lanes, by ear; the rest are roll.py's.
export const ROLL = { cruise: 300, top: 2.5, rates: [0.8, 1.2] as [number, number], quiet: 15 };
export function rollVoice(speed: number): { gain: number; rate: number } {
  if (speed < ROLL.quiet) return { gain: 0, rate: 1 };
  const s = Math.min(ROLL.top, speed / ROLL.cruise);
  return { gain: s ** 1.2, rate: Math.min(ROLL.rates[1], Math.max(ROLL.rates[0], s ** 0.25)) };
}

// the recordings and where in them the trailer takes each hit, s: assets/videos/intro/blender/soundtrack.py
// FLIP_UP, FLIP_DOWN and BALLS, assets/videos/trailer/blender/soundtrack.py COIL_PULLS and BELL_HIT
export const TAKES = {
  flipUp: { file: "flipper", at: [1.523, 2.359], length: 0.13 },
  flipDown: { file: "flipper", at: [1.664, 2.514], length: 0.13 },
  metal: { file: "clack", at: [2.958], length: 0.35 },
  coil: { file: "coil", at: [1.699, 3.053, 3.764, 4.308], length: 0.16 },
  bell: { file: "bell", at: [2.52], length: 2.5 },
} as const;
export type KitFile = "roll" | "flipper" | "clack" | "coil" | "bell";

// How loud each noise plays, and the speed of a hit, mm/s, at which a hit plays at that level. A slower
// hit plays softer with its speed, and one slower than quiet plays nothing. By ear, as the trailer's mix.
const LEVEL: Record<Noise, number> = { wood: 0.7, rubber: 0.45, metal: 0.35, bell: 0.5, coil: 0.6, flipUp: 0.45, flipDown: 0.3, plunger: 0.4 };
const HARD = 600; // mm/s
const QUIET = 60; // mm/s
const AGAIN = 0.025; // s: a noise of a kind that came this short a time before plays nothing
const ROLL_LEVEL = 0.12; // the roll at cruise
const ROLL_GLIDE = 0.03; // s the roll's level and pace take to follow the ball
const ROLL_HOLD = 0.15; // s the roll keeps on after its last setting, before it fades out
const MASTER = 0.8;

// the parts of Web Audio the noises use, so a test hands them a fake
interface Param {
  value: number;
  setTargetAtTime(target: number, startTime: number, timeConstant: number): void;
  cancelScheduledValues(startTime: number): void;
}
interface Node {
  connect(to: unknown): void;
}
interface Buffer {
  readonly length: number;
  readonly sampleRate: number;
  readonly duration: number;
  getChannelData(channel: number): Float32Array;
}
interface Source extends Node {
  buffer: Buffer | null;
  loop: boolean;
  playbackRate: Param;
  start(when?: number, offset?: number): void;
}
export interface NoiseContext {
  readonly currentTime: number;
  readonly sampleRate: number;
  readonly state: string;
  readonly destination: unknown;
  createGain(): Node & { gain: Param };
  createBiquadFilter(): Node & { type: string; frequency: Param; Q: Param };
  createBufferSource(): Source;
  createBuffer(channels: number, length: number, rate: number): Buffer;
  decodeAudioData(data: ArrayBuffer): Promise<Buffer>;
  resume(): Promise<void>;
}

// Cuts one hit from a recording: from 3 ms before its onset, faded out over its last 15 ms, at full scale.
function take(ctx: NoiseContext, x: Buffer, at: number, length: number): Buffer {
  const from = x.getChannelData(0);
  const a = Math.max(0, Math.round((at - 0.003) * x.sampleRate));
  const n = Math.min(Math.round(length * x.sampleRate), from.length - a);
  const out = ctx.createBuffer(1, n, x.sampleRate);
  const y = out.getChannelData(0);
  y.set(from.subarray(a, a + n));
  const fade = Math.round(0.015 * x.sampleRate);
  for (let i = 0; i < fade && i < n; ++i) y[n - 1 - i] *= i / fade;
  scale(y, 1);
  return out;
}

// Scales samples so that their peak is peak.
function scale(y: Float32Array, peak: number): void {
  let top = 0;
  for (const v of y) top = Math.max(top, Math.abs(v));
  if (top > 0) for (let i = 0; i < y.length; ++i) y[i] *= peak / top;
}

// The longest run of steady rolling in the roll's recording, as roll.py's pool finds its runs, made into a
// loop whose end fades into its start. Its level is the run's RMS brought to one.
export function rollLoop(ctx: NoiseContext, x: Buffer): Buffer {
  const d = x.getChannelData(0);
  const sr = x.sampleRate;
  const w = Math.round(0.05 * sr);
  const db: number[] = [];
  for (let a = 0; a + w < d.length; a += w) {
    let e = 0;
    for (let i = a; i < a + w; ++i) e += d[i] * d[i];
    db.push(10 * Math.log10(e / w + 1e-18));
  }
  const sorted = [...db].sort((p, q) => p - q);
  const floor = sorted[Math.floor(0.8 * (sorted.length - 1))] - 6;
  let best: [number, number] = [0, d.length];
  let start: number | null = null;
  db.concat([-Infinity]).forEach((v, i) => {
    if (v > floor && start === null) start = i;
    else if (v <= floor && start !== null) {
      const [a, b] = [(start + 2) * w, (i - 2) * w];
      if (b - a > best[1] - best[0] || best[1] - best[0] === d.length) best = [a, b];
      start = null;
    }
  });
  const fade = Math.round(0.06 * sr);
  const n = best[1] - best[0] - fade;
  const out = ctx.createBuffer(1, n, sr);
  const y = out.getChannelData(0);
  for (let i = 0; i < n; ++i) {
    const v = d[best[0] + i];
    if (i >= fade) y[i] = v;
    else {
      const t = (i / fade) * (Math.PI / 2);
      y[i] = v * Math.sin(t) + d[best[0] + n + i] * Math.cos(t);
    }
  }
  let e = 0;
  for (const v of y) e += v * v;
  const rms = Math.sqrt(e / n);
  if (rms > 0) for (let i = 0; i < n; ++i) y[i] /= rms;
  return out;
}

// The ball knocking against wood: a short thump falling in pitch and a wooden knock, noise in a band
// round 520 Hz, the intro's knock() shortened to a 9 mm ball. Rubber gives the thump alone, lower.
function knock(ctx: NoiseContext, wood: boolean): Buffer {
  const sr = ctx.sampleRate;
  const n = Math.round((wood ? 0.18 : 0.12) * sr);
  const out = ctx.createBuffer(1, n, sr);
  const y = out.getChannelData(0);
  // a band-pass biquad, as soundtrack.py's biquad("band", 520, 2.5)
  const wq = (2 * Math.PI * 520) / sr;
  const al = Math.sin(wq) / (2 * 2.5);
  const [a0, a1, a2] = [1 + al, -2 * Math.cos(wq), 1 - al];
  const [b0, b2] = [al / a0, -al / a0];
  let seed = 11;
  const noise = () => ((seed = (seed * 16807) % 2147483647) / 2147483647) * 2 - 1;
  let [x1, x2, y1, y2, phase] = [0, 0, 0, 0, 0];
  for (let i = 0; i < n; ++i) {
    const t = i / sr;
    const f = (wood ? 140 : 90) + (wood ? 120 : 60) * Math.exp(-t / 0.012);
    phase += (2 * Math.PI * f) / sr;
    const thump = Math.sin(phase) * Math.exp(-t / (wood ? 0.03 : 0.04));
    const x0 = noise();
    const band = b0 * x0 + b2 * x2 - (a1 / a0) * y1 - (a2 / a0) * y2;
    [x2, x1, y2, y1] = [x1, x0, y1, band];
    y[i] = thump * (wood ? 0.6 : 1) + (wood ? band * Math.exp(-t / 0.015) * 2.4 : 0);
  }
  scale(y, 1);
  return out;
}

export class MachineNoises {
  private ctx: NoiseContext | null = null;
  private out: (Node & { gain: Param }) | null = null;
  private takes = new Map<Noise, Buffer[]>();
  private turn = new Map<Noise, number>();
  private last = new Map<Noise, number>();
  private roller: { source: Source; gain: Param } | null = null;
  private loading: Promise<void> | null = null;

  // urls gives the recordings of the kit, undefined for one the checkout lacks; makeContext gives the
  // audio context, null where the browser has none
  constructor(
    private readonly urls: Partial<Record<KitFile, string>>,
    private readonly makeContext: () => NoiseContext | null = browserContext,
    private readonly fetchBytes: (url: string) => Promise<ArrayBuffer> = (url) => fetch(url).then((r) => r.arrayBuffer()),
  ) {}

  // Makes the audio context and loads the recordings, once. Gets when they are ready.
  load(): Promise<void> {
    if (this.loading) return this.loading;
    const ctx = (this.ctx = this.makeContext());
    if (!ctx) return (this.loading = Promise.resolve());
    const out = (this.out = ctx.createGain());
    out.gain.value = MASTER;
    out.connect(ctx.destination);
    this.takes.set("wood", [knock(ctx, true)]);
    this.takes.set("rubber", [knock(ctx, false)]);
    const decode = async (file: KitFile) => {
      const url = this.urls[file];
      return url ? ctx.decodeAudioData(await this.fetchBytes(url)).catch(() => null) : null;
    };
    this.loading = (async () => {
      const files = new Map<KitFile, Buffer | null>();
      for (const file of ["roll", "flipper", "clack", "coil", "bell"] as KitFile[]) files.set(file, await decode(file).catch(() => null));
      for (const [noise, t] of Object.entries(TAKES) as [Noise, (typeof TAKES)[keyof typeof TAKES]][]) {
        const x = files.get(t.file);
        if (x) this.takes.set(noise, t.at.map((at) => take(ctx, x, at, t.length)));
      }
      const up = this.takes.get("flipUp");
      if (up) this.takes.set("plunger", up);
      const roll = files.get("roll");
      if (roll) {
        const source = ctx.createBufferSource();
        source.buffer = rollLoop(ctx, roll);
        source.loop = true;
        const gain = ctx.createGain();
        gain.gain.value = 0;
        source.connect(gain);
        gain.connect(out);
        source.start();
        this.roller = { source, gain: gain.gain };
      }
    })();
    return this.loading;
  }

  // Resumes the audio context after a gesture of the player, which the browser waits for before any sound.
  wake(): void {
    if (this.ctx && this.ctx.state === "suspended") void this.ctx.resume();
  }

  // Plays a noise, a hit at speed mm/s across the part it met.
  play(noise: Noise, speed = HARD): void {
    void this.load();
    const ctx = this.ctx;
    const takes = this.takes.get(noise);
    if (!ctx || !this.out || !takes || ctx.state !== "running") return;
    const hit = noise === "wood" || noise === "rubber" || noise === "metal" || noise === "bell";
    if (hit && speed < QUIET) return;
    const now = ctx.currentTime;
    if (now - (this.last.get(noise) ?? -1) < AGAIN) return;
    this.last.set(noise, now);
    const k = this.turn.get(noise) ?? 0;
    this.turn.set(noise, k + 1);
    const source = ctx.createBufferSource();
    source.buffer = takes[k % takes.length];
    // the same knock again and again sounds like a machine gun, so each plays a little off pitch
    source.playbackRate.value = hit ? 0.92 + 0.16 * ((k * 0.618) % 1) : 1;
    const gain = ctx.createGain();
    gain.gain.value = LEVEL[noise] * (hit ? Math.min(1, speed / HARD) : 1);
    let into: Node = gain;
    if (noise === "plunger") {
      // the plunger's spring is the flipper's snap, duller, as the trailer plays it
      const low = ctx.createBiquadFilter();
      low.type = "lowpass";
      low.frequency.value = 1500;
      low.connect(gain);
      into = low;
    }
    source.connect(into);
    gain.connect(this.out);
    source.start();
  }

  // Sets the roll to the ball's speed along the floor it rolls on, mm/s, 0 while it flies or lies still.
  // A roll the frames stop setting fades out after ROLL_HOLD.
  roll(speed: number): void {
    if (speed > 0) void this.load();
    const ctx = this.ctx;
    if (!ctx || !this.roller) return;
    const { gain, rate } = rollVoice(speed);
    const now = ctx.currentTime;
    const g = this.roller.gain;
    g.cancelScheduledValues(now);
    g.setTargetAtTime(gain * ROLL_LEVEL, now, ROLL_GLIDE);
    g.setTargetAtTime(0, now + ROLL_HOLD, ROLL_GLIDE);
    this.roller.source.playbackRate.cancelScheduledValues(now);
    this.roller.source.playbackRate.setTargetAtTime(rate, now, ROLL_GLIDE);
  }
}

function browserContext(): NoiseContext | null {
  return typeof AudioContext === "undefined" ? null : (new AudioContext() as unknown as NoiseContext);
}

// the noises of the Simulate tab and the play view, which share one ball
export const machineNoises = new MachineNoises(sources.kitSounds);

// The browser lets an audio context sound only after a gesture of the player, so every press and key
// wakes the noises' context.
if (typeof window !== "undefined") {
  const wake = () => machineNoises.wake();
  window.addEventListener("pointerdown", wake, true);
  window.addEventListener("keydown", wake, true);
}
