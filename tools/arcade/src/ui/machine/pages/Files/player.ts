// Plays a sound or a video of the card while its file still arrives over the link. A clock runs the
// playback. It stops where the received bytes end and goes on once enough more have come. A WAV
// file's samples go to Web Audio in short blocks as they arrive, and a video's frames are raw
// RGB565 with the high byte first, 25 frames a second, as the firmware's video player reads them.

// the firmware's video rate, its FRAME_RATE_HZ
export const FRAME_RATE = 25;
// the screen's size, which a fullscreen video takes
export const SCREEN_WIDTH = 320;
export const SCREEN_HEIGHT = 240;
// the seconds of sound handed to Web Audio at once
export const BLOCK_S = 0.25;
// how far ahead of the playhead the sound is handed over
export const LEAD_S = 0.75;
// the seconds of playback that have to wait in the received bytes before a stopped clock goes on
export const RESUME_S = 1;
// the share by which the link may slow down before a started playback runs dry
export const RATE_MARGIN = 1.25;

// A playback position that runs from a time source while it plays.
export class PlayClock {
  private startAt = 0; // the source's time at position 0
  private heldAt = 0; // the position while the clock stands
  playing = false;
  // the clock waits for bytes, and goes on by itself once they came
  stalled = false;

  constructor(private readonly now: () => number) {}

  position(): number {
    return this.playing ? this.now() - this.startAt : this.heldAt;
  }

  play() {
    if (this.playing) return;
    this.startAt = this.now() - this.heldAt;
    this.playing = true;
    this.stalled = false;
  }

  pause() {
    if (!this.playing) {
      this.stalled = false;
      return;
    }
    this.heldAt = this.position();
    this.playing = false;
    this.stalled = false;
  }

  seek(seconds: number) {
    this.heldAt = Math.max(0, seconds);
    this.startAt = this.now() - this.heldAt;
  }

  // Keeps the clock inside what has arrived: it stops where the arrived seconds end, goes on once
  // RESUME_S more have come or the file is whole, and stops at the end. Gets true where the clock
  // stopped or went on, so the player hands its sound over anew.
  follow(arrived: number, duration: number): boolean {
    const whole = arrived >= duration;
    if (this.playing && this.position() >= duration) {
      this.heldAt = duration;
      this.playing = false;
      return true;
    }
    if (this.playing && !whole && this.position() >= arrived) {
      this.heldAt = arrived;
      this.playing = false;
      this.stalled = true;
      return true;
    }
    if (this.stalled && (whole || arrived >= this.heldAt + RESUME_S)) {
      this.play();
      return true;
    }
    return false;
  }
}

// Tells whether playback can start while the file still arrives: the file is whole, or the link
// brings the rest before the playhead reaches it, with RATE_MARGIN to spare. A link at the rate
// playback takes the bytes lets it start once RESUME_S has arrived.
export function startsNow(arrived: number, total: number, linkBytesPerS: number, playBytesPerS: number): boolean {
  if (arrived >= total) return true;
  if (linkBytesPerS <= 0 || arrived < playBytesPerS * RESUME_S) return false;
  // The playhead reaches byte b after b / playBytesPerS seconds, and the link brings it after
  // (b - arrived) / rate. The last byte is the latest to come where the link is the slower.
  const rate = linkBytesPerS / RATE_MARGIN;
  if (rate >= playBytesPerS) return true;
  return (total - arrived) / rate <= total / playBytesPerS;
}

// The rate at which a file arrives, from the bytes since the first chunk and the time they took.
export class ArrivalRate {
  private firstAt: number | null = null;
  private firstBytes = 0;

  constructor(private readonly now: () => number = () => performance.now()) {}

  // Takes the bytes received so far.
  note(bytes: number) {
    if (this.firstAt === null) {
      this.firstAt = this.now();
      this.firstBytes = bytes;
    }
  }

  // Gets the bytes a second, 0 before a second chunk.
  bytesPerS(bytes: number): number {
    if (this.firstAt === null) return 0;
    const s = (this.now() - this.firstAt) / 1000;
    return s > 0 ? (bytes - this.firstBytes) / s : 0;
  }
}

// The layout of a WAV file: its channels, its rate, its bits a sample and where its samples lie.
export interface WavFormat {
  channels: number;
  rate: number;
  bits: number;
  dataAt: number;
  dataBytes: number;
}

const ascii = (b: Uint8Array, at: number) => String.fromCharCode(b[at], b[at + 1], b[at + 2], b[at + 3]);

// Reads the layout of a WAV file from its first `have` bytes. Gets null while the header has not
// arrived whole, and fails for a file that is no PCM WAV of 8 or 16 bits.
export function parseWav(bytes: Uint8Array, have = bytes.length): WavFormat | null {
  if (have < 12) return null;
  if (ascii(bytes, 0) !== "RIFF" || ascii(bytes, 8) !== "WAVE") throw new Error("no WAV file");
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  let fmt: Omit<WavFormat, "dataAt" | "dataBytes"> | null = null;
  for (let at = 12; at + 8 <= have;) {
    const id = ascii(bytes, at);
    const size = view.getUint32(at + 4, true);
    if (id === "fmt ") {
      if (at + 8 + 16 > have) return null;
      const code = view.getUint16(at + 8, true);
      const bits = view.getUint16(at + 22, true);
      if (code !== 1 || (bits !== 8 && bits !== 16)) throw new Error(`WAV of format ${code} with ${bits} bits`);
      fmt = { channels: view.getUint16(at + 10, true), rate: view.getUint32(at + 12, true), bits };
    } else if (id === "data") {
      if (!fmt) throw new Error("WAV without its format");
      return { ...fmt, dataAt: at + 8, dataBytes: Math.min(size, bytes.length - at - 8) };
    }
    // A chunk of odd size carries a pad byte.
    at += 8 + size + (size & 1);
  }
  return null;
}

const frameBytesOf = (f: WavFormat) => f.channels * (f.bits / 8);

// Gets how many sample frames of a WAV file lie in its first `have` bytes.
export function framesIn(f: WavFormat, have: number): number {
  return Math.max(0, Math.floor((Math.min(have, f.dataAt + f.dataBytes) - f.dataAt) / frameBytesOf(f)));
}

// Gets the samples of frames `from` to `to` of a WAV file, one array of -1 to 1 for each channel.
export function samplesOf(bytes: Uint8Array, f: WavFormat, from: number, to: number): Float32Array[] {
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const step = frameBytesOf(f);
  const out = Array.from({ length: f.channels }, () => new Float32Array(to - from));
  for (let i = from; i < to; i++) {
    for (let c = 0; c < f.channels; c++) {
      const at = f.dataAt + i * step + c * (f.bits / 8);
      out[c][i - from] = f.bits === 16 ? view.getInt16(at, true) / 32768 : (bytes[at] - 128) / 128;
    }
  }
  return out;
}

// The block of sample frames the sound hands to Web Audio next: from where it has handed over up to
// BLOCK_S, never past what has arrived, and none once it is LEAD_S ahead of the playhead.
export function nextBlock(handed: number, arrived: number, playhead: number, rate: number): { from: number; to: number } | null {
  if (handed >= arrived || handed >= (playhead + LEAD_S) * rate) return null;
  return { from: handed, to: Math.min(arrived, handed + Math.round(BLOCK_S * rate)) };
}

// What the sound needs of Web Audio, so the tests hand in a fake.
export interface AudioOut {
  currentTime: number;
  sampleRate: number;
  createBuffer(channels: number, length: number, rate: number): { copyToChannel(data: Float32Array, channel: number): void };
  play(buffer: unknown, when: number, offset: number): { stop(): void };
}

// The sound of a WAV file, handed to Web Audio in blocks behind the clock's playhead.
export class SoundTrack {
  private handed = 0; // the sample frames handed over
  private playing: { stop(): void }[] = [];

  constructor(
    readonly bytes: Uint8Array,
    readonly format: WavFormat,
    private readonly out: AudioOut,
  ) {}

  duration(): number {
    return framesIn(this.format, this.format.dataAt + this.format.dataBytes) / this.format.rate;
  }

  // Gets the seconds of sound in the first `have` bytes.
  arrived(have: number): number {
    return framesIn(this.format, have) / this.format.rate;
  }

  // Stops every block handed over, so the next hand-over starts at the playhead.
  stop() {
    this.playing.forEach((p) => p.stop());
    this.playing = [];
    this.handed = -1;
  }

  // Hands the blocks due to Web Audio, each timed from the clock's position, so a block plays at its
  // place on the clock. The clock runs from out.currentTime, so the two stay together.
  handOver(clock: PlayClock, have: number) {
    if (!clock.playing) return;
    const rate = this.format.rate;
    const position = clock.position();
    if (this.handed < 0) this.handed = Math.floor(position * rate);
    const arrived = framesIn(this.format, have);
    for (
      let block = nextBlock(this.handed, arrived, position, rate);
      block;
      block = nextBlock(this.handed, arrived, position, rate)
    ) {
      const samples = samplesOf(this.bytes, this.format, block.from, block.to);
      const buffer = this.out.createBuffer(this.format.channels, block.to - block.from, rate);
      samples.forEach((s, c) => buffer.copyToChannel(s, c));
      const startsIn = block.from / rate - position;
      // A block whose start has passed plays from where the playhead stands.
      this.playing.push(this.out.play(buffer, this.out.currentTime + Math.max(0, startsIn), Math.max(0, -startsIn)));
      this.handed = block.to;
    }
    if (this.playing.length > 16) this.playing.splice(0, this.playing.length - 16);
  }
}

// The frames of a video of raw RGB565 frames.
export class FrameTrack {
  constructor(
    readonly bytes: Uint8Array,
    readonly width: number,
    readonly height: number,
  ) {}

  get frameBytes(): number {
    return this.width * this.height * 2;
  }

  // the whole frames the file holds
  frames(): number {
    return this.frameBytes > 0 ? Math.floor(this.bytes.length / this.frameBytes) : 0;
  }

  duration(): number {
    return this.frames() / FRAME_RATE;
  }

  // Gets the seconds of whole frames in the first `have` bytes.
  arrived(have: number): number {
    return Math.min(this.frames(), Math.floor(have / Math.max(1, this.frameBytes))) / FRAME_RATE;
  }

  // Gets the frame due at a position, held inside the video.
  frameAt(seconds: number): number {
    return Math.max(0, Math.min(this.frames() - 1, Math.floor(seconds * FRAME_RATE + 1e-6)));
  }

  frame(index: number): Uint8Array {
    return this.bytes.subarray(index * this.frameBytes, (index + 1) * this.frameBytes);
  }
}

// Gets a video's frame size: the screen's where the file holds whole frames of it, else the first
// size of the screen's width or height whose frames fill the file. Gets the screen's size where none
// fits.
export function guessFrameSize(bytes: number): { width: number; height: number } {
  const fits = (w: number, h: number) => bytes > 0 && bytes % (w * h * 2) === 0;
  if (fits(SCREEN_WIDTH, SCREEN_HEIGHT)) return { width: SCREEN_WIDTH, height: SCREEN_HEIGHT };
  for (let h = SCREEN_HEIGHT; h > 0; h--) if (fits(SCREEN_WIDTH, h)) return { width: SCREEN_WIDTH, height: h };
  for (let w = SCREEN_WIDTH; w > 0; w--) if (fits(w, SCREEN_HEIGHT)) return { width: w, height: SCREEN_HEIGHT };
  return { width: SCREEN_WIDTH, height: SCREEN_HEIGHT };
}

// Gets a time as minutes, seconds and tenths, such as "1:05.3".
export function formatTime(seconds: number): string {
  const tenths = Math.floor(Math.max(0, seconds) * 10 + 1e-6);
  const m = Math.floor(tenths / 600);
  const s = Math.floor((tenths % 600) / 10);
  return `${m}:${String(s).padStart(2, "0")}.${tenths % 10}`;
}

// Gets Web Audio as the sound needs it, every block played into `into`.
export function webAudioOut(ctx: AudioContext, into: AudioNode = ctx.destination): AudioOut {
  return {
    get currentTime() {
      return ctx.currentTime;
    },
    sampleRate: ctx.sampleRate,
    createBuffer: (channels, length, rate) => ctx.createBuffer(channels, length, rate),
    play(buffer, when, offset) {
      const source = ctx.createBufferSource();
      source.buffer = buffer as AudioBuffer;
      source.connect(into);
      source.start(when, offset);
      return { stop: () => source.stop() };
    },
  };
}
