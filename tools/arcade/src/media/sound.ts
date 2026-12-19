// The Studio's sound files, as assets/media.md gives them: a WAV file with 16-bit samples at
// 44.1 kHz, in mono. The browser decodes what it can play, mixes its channels into one and takes
// the rate from the context that decodes it.

export const SOUND_RATE = 44100;
const WAV_HEADER_BYTES = 44;
const PCM = 1;
const SAMPLE_BYTES = 2;
const FULL_SCALE = 32768;

// Mixes the channels into one by their mean.
export function mixDown(channels: Float32Array[]): Float32Array {
  if (channels.length === 1) return channels[0]!;
  const out = new Float32Array(channels[0]?.length ?? 0);
  for (const c of channels) for (let i = 0; i < out.length; i++) out[i] = out[i]! + c[i]! / channels.length;
  return out;
}

// Gets the WAV file of samples between -1 and 1, 16-bit and in mono. A sample is rounded and held
// inside the 16 bits, as ffmpeg's conversion does.
export function wavOf(samples: Float32Array, rate = SOUND_RATE): Uint8Array {
  const data = samples.length * SAMPLE_BYTES;
  const out = new Uint8Array(WAV_HEADER_BYTES + data);
  const v = new DataView(out.buffer);
  const text = (at: number, s: string) => [...s].forEach((c, i) => v.setUint8(at + i, c.charCodeAt(0)));
  text(0, "RIFF");
  v.setUint32(4, 36 + data, true);
  text(8, "WAVE");
  text(12, "fmt ");
  v.setUint32(16, 16, true);
  v.setUint16(20, PCM, true);
  v.setUint16(22, 1, true);
  v.setUint32(24, rate, true);
  v.setUint32(28, rate * SAMPLE_BYTES, true);
  v.setUint16(32, SAMPLE_BYTES, true);
  v.setUint16(34, SAMPLE_BYTES * 8, true);
  text(36, "data");
  v.setUint32(40, data, true);
  for (let i = 0; i < samples.length; i++) {
    const s = Math.round(samples[i]! * FULL_SCALE);
    v.setInt16(WAV_HEADER_BYTES + i * SAMPLE_BYTES, Math.max(-FULL_SCALE, Math.min(FULL_SCALE - 1, s)), true);
  }
  return out;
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

// Reads the layout of a whole WAV file, or null where the bytes hold no PCM WAV of 8 or 16 bits.
export function wavFormat(bytes: Uint8Array): WavFormat | null {
  try {
    return parseWav(bytes);
  } catch {
    return null;
  }
}

// Gets how many samples each channel of a WAV file holds.
export const samplesIn = (f: WavFormat): number => Math.floor(f.dataBytes / (f.channels * (f.bits / 8)));

// Whether a WAV file is in the machine's format already.
export const isMachineWav = (f: WavFormat | null): boolean => f !== null && f.rate === SOUND_RATE && f.channels === 1 && f.bits === 16;

// Decodes a sound file the browser can play into the machine's WAV. A file the browser cannot
// decode throws.
export async function soundFromBytes(bytes: ArrayBuffer): Promise<Uint8Array> {
  const format = wavFormat(new Uint8Array(bytes));
  if (isMachineWav(format)) return new Uint8Array(bytes);
  const context = new OfflineAudioContext(1, 1, SOUND_RATE);
  const decoded = await context.decodeAudioData(bytes.slice(0));
  const channels = Array.from({ length: decoded.numberOfChannels }, (_, i) => decoded.getChannelData(i));
  return wavOf(mixDown(channels));
}

// Gets the loudest sample below and above zero in each of a number of equal stretches of a 16-bit
// WAV's first channel, between -1 and 1, for drawing its wave.
export function wavPeaks(bytes: Uint8Array, columns: number): [number, number][] {
  const f = wavFormat(bytes);
  if (!f || f.bits !== 16 || samplesIn(f) === 0) return [];
  const v = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const samples = samplesIn(f);
  const out: [number, number][] = [];
  for (let c = 0; c < columns; c++) {
    const from = Math.floor((c * samples) / columns);
    const to = Math.max(from + 1, Math.floor(((c + 1) * samples) / columns));
    let lo = 0;
    let hi = 0;
    for (let i = from; i < to && i < samples; i++) {
      const s = v.getInt16(f.dataAt + i * f.channels * 2, true) / FULL_SCALE;
      if (s < lo) lo = s;
      if (s > hi) hi = s;
    }
    out.push([lo, hi]);
  }
  return out;
}
