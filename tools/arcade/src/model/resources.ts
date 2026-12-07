// The files the firmware takes from the memory card, as firmware/card-resources.json lists them,
// each with the URL the page fetches its source in the repository from.
import list from "../../../../firmware/card-resources.json?raw";

export interface Resource {
  card: string; // the path on the card
  source: string; // the path in the repository
  seed: boolean; // the card's copy belongs to the machine and is copied only where it is missing
  url: string | undefined; // where the page fetches the source, undefined where the checkout lacks it
}

// The sources by their path from the repository's root. Vite needs the paths written out, so a new
// resource adds its source here as well, and a test holds the two lists together.
const urls = import.meta.glob<string>(
  [
    "../../../../assets/videos/intro/intro.rgb",
    "../../../../assets/videos/intro/intro.wav",
    "../../../../assets/sounds/machine/theme.wav",
    "../../../../assets/sounds/machine/bumper.wav",
    "../../../../firmware/src/resources/config.yml",
  ],
  { query: "?url", import: "default", eager: true },
);

const fromRoot = (globPath: string) => globPath.replace(/^(\.\.\/){4}/, "");

export const RESOURCES: Resource[] = (JSON.parse(list).resources as { card: string; source: string; seed?: boolean }[]).map(
  (r) => ({
    card: r.card,
    source: r.source,
    seed: r.seed ?? false,
    url: Object.entries(urls).find(([p]) => fromRoot(p) === r.source)?.[1],
  }),
);

// A file Git LFS has not fetched starts with this line in place of its bytes.
const LFS_POINTER = "version https://git-lfs.github.com/spec/v1";

// Whether the bytes of a source are a pointer Git LFS left in place of the file.
export function lfsPointer(bytes: Uint8Array): boolean {
  return new TextDecoder().decode(bytes.subarray(0, LFS_POINTER.length)) === LFS_POINTER;
}
