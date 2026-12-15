// The repository files the app reads, bundled as text by Vite.
import playfieldSvg from "../../../assets/playfield/playfield.svg?raw";
import playfieldJson from "../../../assets/playfield/playfield.json?raw";
import featuresMd from "../../../docs/features.md?raw";
import readmeMd from "../../../README.md?raw";
import configYml from "../../../firmware/src/resources/config.yml?raw";
import arcadeYml from "../config/config.yml?raw";
import machineYml from "../config/machine.yml?raw";
import cardResourcesJson from "../../../firmware/card-resources.json?raw";

// the text files of every game of the repository, games/<id>/game.yml with its modes, slides,
// templates and light shows, by their paths
const repoGames = import.meta.glob<string>(["../../../games/*/**/*.yml", "../../../games/*/**/*.lights"], {
  query: "?raw",
  import: "default",
  eager: true,
});

// their thumbnails, by path, as the URLs the page loads them from
const repoThumbnails = import.meta.glob<string>("../../../games/*/thumbnail.{png,jpg,jpeg,webp}", {
  query: "?url",
  import: "default",
  eager: true,
});

// every file of the repository's games, as the URLs the page fetches them from, by their paths
const repoGameFiles = import.meta.glob<string>("../../../games/*/**", { query: "?url", import: "default", eager: true });

// the games the firmware's loader test reads, firmware/tests/test_game-loader/<id>/game.yml with
// its modes and slides, by their paths, and every file of them as the URLs the page fetches them from
const testGames = import.meta.glob<string>(
  ["../../../firmware/tests/test_game-loader/*/**/*.yml", "../../../firmware/tests/test_game-loader/*/**/*.lights"],
  { query: "?raw", import: "default", eager: true },
);
const testGameFiles = import.meta.glob<string>("../../../firmware/tests/test_game-loader/*/**", {
  query: "?url",
  import: "default",
  eager: true,
});

// the layout files of the host's views, firmware/src/resources/views/<group>/<name>.yml, the
// slides of the built-in games, firmware/src/resources/games/<id>/slides/<name>.yml, and the
// templates of the games' controls, firmware/src/resources/templates/<name>.yml and
// firmware/src/resources/games/<id>/templates/<name>.yml, by their paths
const hostLayouts = import.meta.glob<string>(
  [
    "../../../firmware/src/resources/views/**/*.yml",
    "../../../firmware/src/resources/games/*/slides/*.yml",
    "../../../firmware/src/resources/templates/*.yml",
    "../../../firmware/src/resources/games/*/templates/*.yml",
  ],
  { query: "?raw", import: "default", eager: true },
);

// where the perimeter strips' LEDs lie on the machine in 3D; undefined before the place editor first
// saved them
const ledPlacesJson = Object.values(
  import.meta.glob<string>("../config/led-places.json", { query: "?raw", import: "default", eager: true }),
)[0] as string | undefined;

// the machine in 3D that the Blender scripts of assets/cgi/ export, as the URL the page loads it from;
// undefined in a checkout without the file
const machineGlb = Object.values(
  import.meta.glob<string>("../../../assets/cgi/machine.glb", { query: "?url", import: "default", eager: true }),
)[0] as string | undefined;

// the machine's boot film, which the screen's boot film scene plays from the simulated card, as the URL
// the page fetches it from once the scene is picked; undefined in a checkout without the file
const introRgb = Object.values(
  import.meta.glob<string>("../../../assets/videos/intro/intro.rgb", { query: "?url", import: "default", eager: true }),
)[0] as string | undefined;

// the surfaces the trailer's ball rolls on, which virtual play's ball rolls on too, as the URL the page
// fetches them from; undefined in a checkout without the file
const physicsSurfaces = Object.values(
  import.meta.glob<string>("../../../assets/videos/trailer/blender/physics-surfaces.json.gz", { query: "?url", import: "default", eager: true }),
)[0] as string | undefined;

// the machine's sounds, which firmware/card-resources.json puts into /audio/ on the card, as the URLs
// the page fetches them from by their paths on the card; undefined for a file the checkout lacks
const soundUrls = import.meta.glob<string>(["../../../assets/videos/intro/*.wav", "../../../assets/sounds/machine/*.wav"], { query: "?url", import: "default", eager: true });
const machineSounds = (JSON.parse(cardResourcesJson) as { resources: { card: string; source: string }[] }).resources
  .filter((r) => r.card.startsWith("/audio/"))
  .map((r) => ({ path: r.card, url: soundUrls[`../../../${r.source}`] as string | undefined }));

// the recordings of the kit that virtual play's noises are cut from, as the URLs the page fetches them
// from by their names: assets/sounds/<name>-recording.wav
const kitSounds = Object.fromEntries(
  Object.entries(import.meta.glob<string>("../../../assets/sounds/*-recording.wav", { query: "?url", import: "default", eager: true })).map(
    ([path, url]) => [/([a-z]+)-recording\.wav$/.exec(path)![1], url],
  ),
) as Partial<Record<"roll" | "flipper" | "clack" | "coil" | "bell", string>>;

export const sources = { playfieldSvg, playfieldJson, featuresMd, readmeMd, configYml, arcadeYml, machineYml, repoGames, repoThumbnails, repoGameFiles, testGames, testGameFiles, hostLayouts, ledPlacesJson, machineGlb, introRgb, machineSounds, physicsSurfaces, kitSounds };
export type Sources = typeof sources;
