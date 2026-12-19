// A sound or a video, of the card while its file still arrives or of a game's folder whole. Playback
// starts by itself once the link brings the rest before the playhead needs it. A video plays with its
// sound, as the machine pairs them, and takes its frame size from the two fields beside it. A whole
// sound shows its wave. Mute silences the sound and holds for every file opened after it.
import { signal } from "@preact/signals";
import { useEffect, useRef, useState } from "preact/hooks";
import { wavPeaks } from "../../media/sound";
import { VIDEO_FPS } from "../../media/video";
import { rgb565ToRgba } from "../../sim/screen";
import {
  FrameTrack,
  PlayClock,
  SoundTrack,
  formatTime,
  guessFrameSize,
  parseWav,
  startsNow,
  webAudioOut,
} from "./player";

// how often the player looks at the clock, the length of a frame
const TICK_MS = 1000 / VIDEO_FPS;

// a sound or a video as it arrives: its bytes so far and how fast the rest comes
export interface MediaFile {
  path: string;
  kind: string; // "audio" or "video"
  bytes: number; // the file's size
  buffer: Uint8Array | null; // the file, filled as it arrives; null before its size came
  arrived: number; // the bytes of it received
  rate: number; // the bytes a second the link brings
  sound: Uint8Array | null; // the whole sound of a video, null for none
}

// whether the sound plays silent
export const muted = signal(false);

interface Playback {
  clock: PlayClock;
  sound: SoundTrack | null;
  soundWhole: boolean; // the sound arrived before the playback, as a video's does
  frames: FrameTrack | null;
  ctx: AudioContext | null;
  gain: GainNode | null; // the volume every block of the sound plays through
  started: boolean;
  shown: number; // the frame on the canvas, -1 for none
}

// Gets the sound of a file: the file itself for a sound, the paired file for a video.
function soundBytes(file: MediaFile): Uint8Array | null {
  return file.kind === "audio" ? file.buffer : file.sound;
}

// `latest` gives the file as it stands now, while its bytes still arrive. `frameSize` is a video's
// size where the caller knows it better than the file's length tells.
export function MediaView({
  file,
  latest = () => file,
  frameSize,
}: {
  file: MediaFile;
  latest?: () => MediaFile | null;
  frameSize?: { width: number; height: number } | null;
}) {
  const canvas = useRef<HTMLCanvasElement>(null);
  const playback = useRef<Playback | null>(null);
  const [size, setSize] = useState(() => frameSize ?? guessFrameSize(file.bytes));
  const [error, setError] = useState("");
  const [, redraw] = useState(0);
  const video = file.kind === "video";
  const buffer = file.buffer;

  useEffect(() => {
    if (!buffer) return;
    const sound = soundBytes(file);
    let ctx: AudioContext | null = null;
    const p: Playback = {
      clock: new PlayClock(() => performance.now() / 1000),
      sound: null,
      soundWhole: video,
      frames: video ? new FrameTrack(buffer, size.width, size.height) : null,
      ctx: null,
      gain: null,
      started: false,
      shown: -1,
    };
    playback.current = p;
    const tick = () => {
      const f = latest();
      if (!f || f.path !== file.path) return;
      try {
        if (sound && !p.sound) {
          const format = parseWav(sound, video ? sound.length : f.arrived);
          if (format) {
            ctx ??= new AudioContext();
            p.ctx = ctx;
            const audio = ctx;
            p.gain = ctx.createGain();
            p.gain.gain.value = muted.peek() ? 0 : 1;
            p.gain.connect(ctx.destination);
            p.sound = new SoundTrack(sound, format, webAudioOut(ctx, p.gain));
            p.clock = new PlayClock(() => audio.currentTime);
          }
        }
      } catch (e) {
        setError((e as Error).message);
        return;
      }
      if (!p.frames && !p.sound) return;
      const have = f.arrived;
      const soundHave = video ? (sound?.length ?? 0) : have;
      const duration = p.frames ? p.frames.duration() : p.sound!.duration();
      const arrived = Math.min(
        p.frames ? p.frames.arrived(have) : Infinity,
        p.sound && !p.soundWhole ? p.sound.arrived(soundHave) : Infinity,
      );
      if (!p.started) {
        const playBytesPerS = p.frames
          ? p.frames.frameBytes * VIDEO_FPS
          : p.sound!.format.rate * p.sound!.format.channels * (p.sound!.format.bits / 8);
        if (startsNow(have, f.buffer?.length ?? 0, f.rate, playBytesPerS)) {
          p.started = true;
          void p.ctx?.resume();
          p.clock.play();
        }
      }
      if (p.clock.follow(arrived, duration)) p.sound?.stop();
      p.sound?.handOver(p.clock, soundHave);
      if (p.frames && canvas.current) draw(p, canvas.current, f.arrived);
      redraw((n) => n + 1);
    };
    const timer = setInterval(tick, TICK_MS);
    tick();
    return () => {
      clearInterval(timer);
      p.sound?.stop();
      void ctx?.close();
      playback.current = null;
    };
  }, [buffer, file.sound, size.width, size.height]);

  const p = playback.current;
  const duration = p?.frames ? p.frames.duration() : (p?.sound?.duration() ?? 0);
  const position = p ? Math.min(p.clock.position(), duration) : 0;
  const total = buffer?.length ?? file.bytes;
  const share = total > 0 ? file.arrived / total : 0;
  const toggle = () => {
    if (!p) return;
    p.started = true;
    if (p.clock.playing || p.clock.stalled) {
      p.clock.pause();
      p.sound?.stop();
    } else {
      if (position >= duration) p.clock.seek(0);
      void p.ctx?.resume();
      p.clock.play();
    }
    redraw((n) => n + 1);
  };
  const seek = (seconds: number) => {
    if (!p) return;
    p.clock.seek(seconds);
    p.sound?.stop();
    p.shown = -1;
    redraw((n) => n + 1);
  };
  const mute = () => {
    muted.value = !muted.value;
    if (p?.gain) p.gain.gain.value = muted.value ? 0 : 1;
  };
  const sizeField = (key: "width" | "height", label: string) => (
    <label class="file-size-field">
      {label}
      <input
        type="number"
        min={1}
        max={key === "width" ? 320 : 240}
        value={size[key]}
        data-field={key}
        onChange={(e) => {
          const v = Number((e.target as HTMLInputElement).value);
          if (v > 0) setSize({ ...size, [key]: v });
        }}
      />
    </label>
  );
  if (error)
    return (
      <p class="file-failed" data-failed>
        {error}
      </p>
    );
  return (
    <div class={`file-media${video ? " video" : ""}`} data-view={file.kind}>
      {video && <canvas ref={canvas} width={size.width} height={size.height} style={{ width: `${size.width * 2}px` }} />}
      {!video && buffer && file.arrived >= buffer.length && <Wave bytes={buffer} />}
      <div class="file-transport">
        <button class="small" data-action="play" disabled={!p} onClick={toggle}>
          {p && (p.clock.playing || p.clock.stalled) ? "Pause" : "Play"}
        </button>
        <input
          type="range"
          class="file-seek"
          data-field="position"
          min={0}
          max={duration || 1}
          step={1 / VIDEO_FPS}
          value={position}
          style={{ "--arrived": `${(share * 100).toFixed(1)}%` }}
          onInput={(e) => seek(Number((e.target as HTMLInputElement).value))}
        />
        <span class="file-time" data-figure="time">
          {formatTime(position)} / {formatTime(duration)}
        </span>
        {p?.clock.stalled && <span class="spinner" data-figure="waiting" aria-hidden="true" />}
        {p?.sound && (
          <button class={`small${muted.value ? " on" : ""}`} data-action="mute" aria-pressed={muted.value} onClick={mute}>
            {muted.value ? "Unmute" : "Mute"}
          </button>
        )}
      </div>
      {video && (
        <div class="file-tools">
          {sizeField("width", "W")}
          {sizeField("height", "H")}
          <span class="file-figure" data-figure="frames">
            {p?.frames?.frames() ?? 0} frames
          </span>
          {file.sound && (
            <span class="file-figure" data-figure="sound">
              + sound
            </span>
          )}
        </div>
      )}
      {p?.sound && (
        <div class="file-tools">
          <span class="file-figure" data-figure="format">
            {p.sound.format.rate} Hz · {p.sound.format.bits} bit ·{" "}
            {p.sound.format.channels === 1 ? "mono" : `${p.sound.format.channels} ch`}
          </span>
        </div>
      )}
    </div>
  );
}

// Draws the frame due on the clock where it has arrived and differs from the one shown.
function draw(p: Playback, c: HTMLCanvasElement, arrived: number) {
  const frames = p.frames!;
  const index = frames.frameAt(p.clock.position());
  if (index === p.shown || (index + 1) * frames.frameBytes > arrived) return;
  const g = c.getContext("2d");
  if (!g) return;
  const image = g.createImageData(frames.width, frames.height);
  rgb565ToRgba(frames.frame(index), image.data);
  g.putImageData(image, 0, 0);
  p.shown = index;
}

// A whole sound's wave: the loudest sample below and above zero in each column.
function Wave({ bytes }: { bytes: Uint8Array }) {
  const ref = useRef<HTMLCanvasElement>(null);
  useEffect(() => {
    const c = ref.current;
    const g = c?.getContext("2d");
    if (!c || !g) return;
    const peaks = wavPeaks(bytes, c.width);
    g.clearRect(0, 0, c.width, c.height);
    g.fillStyle = getComputedStyle(c).color;
    const mid = c.height / 2;
    peaks.forEach(([lo, hi], x) => g.fillRect(x, mid - hi * mid, 1, Math.max(1, (hi - lo) * mid)));
  }, [bytes]);
  return <canvas ref={ref} class="file-wave" data-view="wave" width={640} height={120} />;
}
