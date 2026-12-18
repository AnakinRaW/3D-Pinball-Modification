// Turns a file dropped into the Studio into the files a game holds on the card, by its kind: a
// picture into pictures/<name>.img, or thumbnail.img for the game's cover, a sound into
// audio/<name>.wav and a video into video/<name>.rgb with audio/<name>.wav. A PNG stays beside its
// picture file, as tools/picture.py leaves it.
import { encodePicture, fitInto } from "./picture";
import { soundFromBytes } from "./sound";
import { videoFromFile } from "./video";

export type MediaKind = "picture" | "sound" | "video";

export interface MediaFile {
  path: string;
  bytes: Uint8Array;
  size?: { width: number; height: number }; // a video's, which its file does not hold
}

const PICTURE = /\.(?:png|jpe?g|webp|gif|bmp)$/i;
const SOUND = /\.(?:wav|mp3|ogg|oga|flac|m4a|aac|opus)$/i;
const VIDEO = /\.(?:mp4|m4v|webm|mov|mkv|ogv)$/i;

// Gets the kind of a dropped file by its type or its name, or null for a file the Studio does not
// turn into a game's file.
export function kindOf(file: { name: string; type?: string }): MediaKind | null {
  const type = file.type ?? "";
  if (type.startsWith("image/") || PICTURE.test(file.name)) return "picture";
  if (type.startsWith("video/") || VIDEO.test(file.name)) return "video";
  if (type.startsWith("audio/") || SOUND.test(file.name)) return "sound";
  return null;
}

// Gets the name a dropped file takes in the game: lower case, its extension dropped, and every
// character a game's file may not hold turned into an underscore.
export function baseName(file: string): string {
  const stem = file.replace(/^.*[\\/]/, "").replace(/\.[^.]*$/, "");
  return stem.toLowerCase().replace(/[^a-z0-9_-]+/g, "_").replace(/^_+|_+$/g, "") || "file";
}

// Gets the paths a dropped file becomes in the game.
export function pathsOf(kind: MediaKind, name: string, png: boolean): string[] {
  if (kind === "picture") {
    const at = name === "thumbnail" ? "thumbnail" : `pictures/${name}`;
    return png ? [`${at}.img`, `${at}.png`] : [`${at}.img`];
  }
  if (kind === "sound") return [`audio/${name}.wav`];
  return name === "preview" ? ["video/preview.rgb"] : [`video/${name}.rgb`, `audio/${name}.wav`];
}

// Decodes a picture the browser can show into its pixels at the size it takes on the screen.
async function pictureFromFile(file: Blob): Promise<{ rgba: Uint8ClampedArray; width: number; height: number; scaled: boolean }> {
  const bitmap = await createImageBitmap(file, { premultiplyAlpha: "none", colorSpaceConversion: "none" }).catch(() => {
    throw new Error("the browser cannot decode this picture");
  });
  const { width, height } = fitInto(bitmap.width, bitmap.height);
  const canvas = document.createElement("canvas");
  canvas.width = width;
  canvas.height = height;
  const g = canvas.getContext("2d", { willReadFrequently: true })!;
  g.imageSmoothingQuality = "high";
  g.drawImage(bitmap, 0, 0, width, height);
  bitmap.close();
  return { rgba: g.getImageData(0, 0, width, height).data, width, height, scaled: width !== bitmap.width || height !== bitmap.height };
}

// Turns a dropped file into the game's files. Throws where the browser cannot decode it.
export async function convertMedia(file: File, progress: (done: number) => void = () => {}): Promise<MediaFile[]> {
  const kind = kindOf(file);
  if (!kind) throw new Error("no picture, sound or video");
  const name = baseName(file.name);
  if (kind === "picture") {
    const p = await pictureFromFile(file);
    const png = /\.png$/i.test(file.name) && !p.scaled;
    const [img, source] = pathsOf(kind, name, png);
    const out: MediaFile[] = [{ path: img!, bytes: encodePicture(p.rgba, p.width, p.height) }];
    if (source) out.push({ path: source, bytes: new Uint8Array(await file.arrayBuffer()) });
    return out;
  }
  if (kind === "sound") {
    const bytes = await soundFromBytes(await file.arrayBuffer()).catch(() => {
      throw new Error("the browser cannot decode this sound");
    });
    return [{ path: pathsOf(kind, name, false)[0]!, bytes }];
  }
  const [rgb, wav] = pathsOf(kind, name, false);
  const v = await videoFromFile(file, name === "preview", progress);
  const out: MediaFile[] = [{ path: rgb!, bytes: v.frames, size: { width: v.width, height: v.height } }];
  if (wav && v.sound) out.push({ path: wav, bytes: v.sound });
  return out;
}
