// The repository files the app reads, bundled as text by Vite.
import playfieldSvg from "../../../assets/playfield/playfield.svg?raw";
import playfieldJson from "../../../assets/playfield/playfield.json?raw";
import featuresMd from "../../../docs/features.md?raw";
import readmeMd from "../../../README.md?raw";
import configYml from "../../../firmware/src/resources/config.yml?raw";
import arcadeYml from "../config/config.yml?raw";
import machineYml from "../config/machine.yml?raw";

// every game of the repository, games/<id>/game.yml, by its path
const repoGames = import.meta.glob<string>("../../../games/*/game.yml", { query: "?raw", import: "default", eager: true });

// their thumbnails, by path, as the URLs the page loads them from
const repoThumbnails = import.meta.glob<string>("../../../games/*/thumbnail.{png,jpg,jpeg,webp}", {
  query: "?url",
  import: "default",
  eager: true,
});

// every file of the repository's games, as the URLs the page fetches them from, by their paths
const repoGameFiles = import.meta.glob<string>("../../../games/*/**", { query: "?url", import: "default", eager: true });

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

export const sources = { playfieldSvg, playfieldJson, featuresMd, readmeMd, configYml, arcadeYml, machineYml, repoGames, repoThumbnails, repoGameFiles, hostLayouts, ledPlacesJson, machineGlb, introRgb };
export type Sources = typeof sources;
