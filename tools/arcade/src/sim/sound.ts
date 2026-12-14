// The machine's sound in the browser. The firmware's sounds run in the WebAssembly module on the
// simulator's audio driver, which keeps a command for every start, stop, end and change of volume on
// its four channels. This player takes those commands each frame and plays the same WAV files from
// the module's card through Web Audio, one gain for each channel. The firmware's clock and the
// browser's audio clock run apart: the module loses time on a long frame, while the audio runs on. A
// sound therefore starts where the firmware's clock has it by then and follows that clock while it
// plays, as the machine's screen does.

export interface SoundCommand {
  type: "play" | "stop" | "end" | "volume";
  channel: number;
  number: number; // the sound's number, which an end names
  path: string; // the file on the card, for play
  loop: boolean;
  fromSamples: number; // the samples of the sound that have played already, for play
  level: number; // the channel's volume, 0 to 1
  ms: number; // the module's clock at the command
}

// the module's sound functions, as firmware/sim/video-simulator.cpp binds them
export interface SoundModule {
  soundCommands(): SoundCommand[];
  cardBytes(path: string): Uint8Array | null;
  nowMs(): number;
}

// the parts of Web Audio the player uses, so a test hands it a fake
export interface SoundGain {
  gain: { value: number; setTargetAtTime(target: number, startTime: number, timeConstant: number): void };
  connect(to: unknown): void;
  disconnect(): void;
}
export interface SoundSource {
  buffer: { duration: number } | null;
  loop: boolean;
  playbackRate: { value: number };
  onended: (() => void) | null;
  connect(to: unknown): void;
  disconnect(): void;
  start(when?: number, offset?: number): void;
  stop(when?: number): void;
}
export interface SoundContext {
  readonly currentTime: number;
  readonly state: string;
  readonly destination: unknown;
  createGain(): SoundGain;
  createBufferSource(): SoundSource;
  decodeAudioData(data: ArrayBuffer): Promise<{ duration: number }>;
  resume(): Promise<void>;
  suspend(): Promise<void>;
}

export const CHANNELS = 4; // the audio driver's channels
export const RATE_HZ = 44100; // audio.md: the files' sample rate
const GLIDE_S = 0.003; // a change of volume glides across about one block of the firmware, 128 samples
// How a playing sound follows the module's clock. Within still of it the sound plays at the clock's
// pace. Up to jump off, its pace bends by gain per second it is off, by at most bend, which the ear
// takes for no change of pitch. Further off, it starts again where the clock has it.
export const FOLLOW = { still: 0.01, gain: 1, bend: 0.02, jump: 0.1 };

// What a channel plays: the firmware's sound and, once its file is decoded, the source playing it,
// with where in the sound it plays by the audio clock, counted on across loops.
interface Playing {
  number: number;
  command: SoundCommand;
  source: SoundSource | null;
  buffer: { duration: number } | null;
  at: number; // s into the sound by the audio clock
  audioAt: number; // the audio clock's time at which at held
}

export class SoundPlayer {
  private ctx: SoundContext | null = null;
  private gains: SoundGain[] = [];
  private playing: (Playing | null)[] = new Array(CHANNELS).fill(null);
  private levels: number[] = new Array(CHANNELS).fill(1);
  private decoded = new Map<string, Promise<{ duration: number } | null>>();
  private module: SoundModule | null = null;
  private rate = 1;
  private paused = false;

  // makeContext gives the audio context once the first sound needs it, null where the browser has none
  constructor(private readonly makeContext: () => SoundContext | null = browserContext) {}

  // Follows the machine each frame: drains the module's commands and plays them, holds every sound
  // while paused and plays at the clock's pace. A different module, or none, ends what played.
  follow(m: SoundModule | null, paused: boolean, speed: number): void {
    if (m !== this.module) {
      this.stopAll();
      this.decoded.clear();
      this.levels.fill(1);
      this.module = m;
    }
    if (!m || typeof m.soundCommands !== "function") return;
    // the audio clock takes a moment to run after its context is made, which the machine's first sound
    // should not wait for
    this.context();
    const commands = m.soundCommands();
    if (speed !== this.rate) {
      this.rate = speed;
      for (const p of this.playing) if (p?.source) p.source.playbackRate.value = speed;
    }
    this.hold(paused);
    const now = m.nowMs();
    if (!paused) this.track(now);
    // a start that a later start or stop on its channel replaces in the same frame plays nothing
    const last = new Map<number, number>();
    commands.forEach((c, i) => {
      if (c.type === "play" || c.type === "stop") last.set(c.channel, i);
    });
    commands.forEach((c, i) => {
      if (c.channel < 0 || c.channel >= CHANNELS) return;
      if (c.type === "volume") this.volume(c.channel, c.level);
      else if (c.type === "stop") this.cut(c.channel);
      else if (c.type === "end") {
        if (this.playing[c.channel]?.number === c.number) this.cut(c.channel);
      } else if (last.get(c.channel) === i) {
        this.volume(c.channel, c.level);
        this.start(m, c, now);
      }
    });
  }

  // Resumes the audio context after a gesture of the player, which the browser waits for before any
  // sound, unless the machine is paused.
  wake(): void {
    if (this.ctx && !this.paused && this.ctx.state === "suspended") void this.ctx.resume();
  }

  // Ends every sound.
  stopAll(): void {
    for (let c = 0; c < CHANNELS; c++) this.cut(c);
  }

  // whether a channel plays a sound now, for the tests
  sounding(channel: number): boolean {
    return !!this.playing[channel]?.source;
  }

  // Holds every playing sound to the module's clock at nowMs, while the audio clock runs.
  private track(nowMs: number): void {
    const ctx = this.ctx;
    if (!ctx || ctx.state !== "running") return;
    for (const p of this.playing) {
      // an audio clock that stands since the last frame plays nothing yet
      if (!p?.source || !p.buffer || ctx.currentTime === p.audioAt) continue;
      p.at += (ctx.currentTime - p.audioAt) * p.source.playbackRate.value;
      p.audioAt = ctx.currentTime;
      const ahead = p.at - wanted(p.command, nowMs);
      if (Math.abs(ahead) > FOLLOW.jump) this.begin(p, wanted(p.command, nowMs));
      else {
        const bend = Math.abs(ahead) < FOLLOW.still ? 0 : Math.max(-FOLLOW.bend, Math.min(FOLLOW.bend, ahead * FOLLOW.gain));
        p.source.playbackRate.value = this.rate * (1 - bend);
      }
    }
  }

  // Plays a channel's decoded sound from at seconds into it, in place of what the channel played.
  private begin(p: Playing, at: number): void {
    const ctx = this.ctx!;
    const buffer = p.buffer!;
    const channel = p.command.channel;
    if (p.source) {
      p.source.onended = null;
      p.source.stop();
      p.source.disconnect();
      p.source = null;
    }
    if (!p.command.loop && at >= buffer.duration) {
      if (this.playing[channel] === p) this.playing[channel] = null;
      return;
    }
    const source = ctx.createBufferSource();
    source.buffer = buffer;
    source.loop = p.command.loop;
    source.playbackRate.value = this.rate;
    source.connect(this.gains[channel]);
    source.onended = () => {
      if (this.playing[channel] === p) this.playing[channel] = null;
    };
    source.start(0, p.command.loop ? at % buffer.duration : at);
    p.source = source;
    p.at = at;
    p.audioAt = ctx.currentTime;
  }

  private context(): SoundContext | null {
    if (this.ctx) return this.ctx;
    const ctx = this.makeContext();
    if (!ctx) return null;
    this.ctx = ctx;
    this.gains = Array.from({ length: CHANNELS }, (_, c) => {
      const g = ctx.createGain();
      g.gain.value = this.levels[c];
      g.connect(ctx.destination);
      return g;
    });
    return ctx;
  }

  private hold(paused: boolean): void {
    if (paused === this.paused) return;
    this.paused = paused;
    const ctx = this.ctx;
    if (!ctx) return;
    if (paused && ctx.state === "running") void ctx.suspend();
    else if (!paused && ctx.state === "suspended") void ctx.resume();
  }

  private volume(channel: number, level: number): void {
    this.levels[channel] = level;
    const ctx = this.ctx;
    if (ctx) this.gains[channel].gain.setTargetAtTime(level, ctx.currentTime, GLIDE_S);
  }

  private cut(channel: number): void {
    const p = this.playing[channel];
    this.playing[channel] = null;
    if (!p?.source) return;
    p.source.onended = null;
    p.source.stop();
    p.source.disconnect();
  }

  private decode(m: SoundModule, path: string): Promise<{ duration: number } | null> {
    const known = this.decoded.get(path);
    if (known) return known;
    const bytes = m.cardBytes(path);
    const ctx = this.ctx;
    // decodeAudioData takes the buffer it decodes, so it gets a copy of the card's bytes
    const made = bytes && ctx ? ctx.decodeAudioData(bytes.slice().buffer).catch(() => null) : Promise.resolve(null);
    this.decoded.set(path, made);
    return made;
  }

  // Starts a sound where the firmware's clock has it: from its played samples, plus the module's time
  // since the command, plus the audio clock's time the file took to decode.
  private start(m: SoundModule, c: SoundCommand, nowMs: number): void {
    this.cut(c.channel);
    const ctx = this.context();
    if (!ctx) return;
    const entry: Playing = { number: c.number, command: c, source: null, buffer: null, at: 0, audioAt: 0 };
    this.playing[c.channel] = entry;
    const at = wanted(c, nowMs);
    const asked = ctx.currentTime;
    void this.decode(m, c.path).then((buffer) => {
      if (!buffer || this.playing[c.channel] !== entry || this.module !== m) return;
      entry.buffer = buffer;
      this.begin(entry, at + (ctx.currentTime - asked) * this.rate);
    });
  }
}

// where in a sound the module's clock has it at nowMs, s, counted on across loops
function wanted(c: SoundCommand, nowMs: number): number {
  return c.fromSamples / RATE_HZ + Math.max(0, nowMs - c.ms) / 1000;
}

function browserContext(): SoundContext | null {
  return typeof AudioContext === "undefined" ? null : (new AudioContext() as unknown as SoundContext);
}

// the player of the Simulate tab and the play view, which share one machine
export const machineSound = new SoundPlayer();

// The browser lets an audio context sound only after a gesture of the player, so every press and key
// wakes the player's context.
if (typeof window !== "undefined") {
  const wake = () => machineSound.wake();
  window.addEventListener("pointerdown", wake, true);
  window.addEventListener("keydown", wake, true);
}
