// What a file of the card opens as: text in the editor, a picture of the screen, a sound or a video.

export type FileKind = "text" | "picture" | "audio" | "video" | "other";

// the endings of the files that open in the editor
const TEXT = new Set([
  "yml",
  "yaml",
  "json",
  "txt",
  "log",
  "md",
  "csv",
  "ini",
  "cfg",
  "conf",
  "xml",
  "html",
  "css",
  "js",
  "ts",
  "py",
  "h",
  "c",
  "cpp",
]);

// An unknown file up to this size is read whole and opens in the editor where it reads as text.
export const SNIFF_BYTES = 1024 * 1024;

// The endings a copy adds to a file, which open as the file they came from.
const COPY_ENDINGS = /\.(part|bak)$/;

// Gets what a file opens as from its name. "config.yml.bak" opens as the YAML it came from.
export function fileKind(name: string): FileKind {
  const base = name.toLowerCase().replace(COPY_ENDINGS, "");
  const dot = base.lastIndexOf(".");
  const ending = dot < 0 ? "" : base.slice(dot + 1);
  if (TEXT.has(ending)) return "text";
  if (ending === "img") return "picture";
  if (ending === "wav") return "audio";
  if (ending === "rgb") return "video";
  return "other";
}

// Tells whether bytes read as text: UTF-8 without a zero byte.
export function readsAsText(bytes: Uint8Array): boolean {
  if (bytes.includes(0)) return false;
  try {
    new TextDecoder("utf-8", { fatal: true }).decode(bytes);
    return true;
  } catch {
    return false;
  }
}

// Gets the sound that plays with a video, as the firmware's video player pairs them:
// "/games/a/video/clip.rgb" plays with "/games/a/audio/clip.wav". A video outside a video directory
// has none.
export function videoSound(path: string): string | null {
  const m = /^(.*\/)video\/([^/]+)\.rgb$/i.exec(path);
  return m ? `${m[1]}audio/${m[2]}.wav` : null;
}

// Tells whether the editor paints a file as YAML.
export const isYaml = (name: string): boolean => /\.ya?ml$/i.test(name.replace(COPY_ENDINGS, ""));
