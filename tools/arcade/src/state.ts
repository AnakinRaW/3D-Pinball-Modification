// The app's data, read once from the repository files, and its state as signals.
import { computed, signal } from "@preact/signals";
import { loadHardware, type Hardware } from "./model/config";
import { schemaProblems } from "./model/config-schema";
import { loadFeatures, type Feature, type Features } from "./model/features";
import { FIRMWARE_GAMES, gamesFromFiles, type GameEntry } from "./model/games";
import { folderGames } from "./model/folder-games";
import { planHighlight, type Highlight } from "./model/highlight";
import { loadPlaces, type Places } from "./model/led-places";
import { loadPlayfield, type Item, type Playfield, type Point } from "./model/playfield";
import type { Rgb } from "./sim/lights";
import type { Sources } from "./sources";

export interface Model {
  pf: Playfield;
  hw: Hardware;
  features: Features;
  all: Feature[];
  svg: string;
  machineGlb: string | undefined; // the URL of the machine in 3D
  places: Places; // where the perimeter strips' LEDs lie on the machine in 3D, as the file holds them
  repoGames: GameEntry[];
  testGames: GameEntry[]; // the loader test's games, but none that a game of the firmware shares its id with
}

export function loadModel(s: Sources): Model {
  const problems = schemaProblems(s.configYml);
  if (problems.length > 0) console.warn("The machine config does not match the firmware schema:", problems);
  const pf = loadPlayfield(s.playfieldJson);
  const features = loadFeatures(pf, s.featuresMd, s.readmeMd);
  return {
    pf,
    hw: loadHardware(s.configYml, s.machineYml, s.arcadeYml),
    features,
    all: [...features.placed, ...features.unplaced],
    svg: s.playfieldSvg,
    machineGlb: s.machineGlb,
    places: loadPlaces(s.ledPlacesJson, pf.strips),
    repoGames: gamesFromFiles("repo", s.repoGames, s.repoThumbnails),
    testGames: gamesFromFiles("test", s.testGames).filter((g) => !FIRMWARE_GAMES.some((f) => f.id === g.id)),
  };
}

// the app's views: the top bar's, the studio and the play view the Games view opens
export type AppView = "features" | "games" | "replays" | "machine" | "studio" | "play";

// Gets whether a view runs the simulated machine for the player to watch: the play view and the
// Replays view. Such a view shows the firmware's lamps and takes no click on the machine.
export const watchesMachine = (view: AppView) => view === "play" || view === "replays";

export function createState(model: Model) {
  // the feature the view shows, none at first
  const selected = signal<string>("");
  const inspected = signal<string | null>(null); // the part whose card shows instead of the feature's
  const feature = computed(() => model.all.find((f) => f.key === selected.value));
  const highlight = computed<Highlight>(() => planHighlight(model.pf, feature.value?.targets ?? [], model.hw.map.covers, model.hw.map.reveals));
  const view = signal<AppView>("features");
  // the colors the firmware's lamps show, by the drawing's lamp and LED ids, null outside the studio
  const glow = signal<Map<string, Rgb> | null>(null);
  // the part a click in the studio picked as the effect's target
  const picked = signal<Item | null>(null);
  // the ramps the studio hides
  const hiddenRamps = signal<string[]>([]);
  // whether the Features view and the studio show the machine in 3D instead of the drawing: at first
  // wherever the model is in the checkout and the browser draws WebGL 2, as three.js needs
  const threeD = signal(!!model.machineGlb && typeof WebGL2RenderingContext !== "undefined");
  // where the perimeter strips' LEDs lie in 3D, as the place editor moves them
  const places = signal<Places>(model.places);
  // the place editor's marks on the machine in 3D, none while it is closed
  const placeMarks = signal<{ leds: Point[]; anchors: Point[]; picked: number } | null>(null);
  // the drawing's point under the last click on the machine in 3D in the studio, a new array each click
  const pointed = signal<Point | null>(null);
  // the games of a memory card the browser opened, and every game of the sources, those of the
  // folders the browser opened from folder-games.ts
  const cardGames = signal<GameEntry[]>([]);
  // the games the studio made since the page loaded, which the repository's list holds from the next load on
  const madeGames = signal<GameEntry[]>([]);
  const games = computed(() => [
    ...model.repoGames,
    ...madeGames.value.filter((g) => !model.repoGames.some((r) => r.key === g.key)),
    ...folderGames.value,
    ...model.testGames,
    ...FIRMWARE_GAMES,
    ...cardGames.value,
  ]);
  // the game the explorer and the studio show, by its key
  const selectedGame = signal<string | null>(null);
  const game = computed(() => games.value.find((g) => g.key === selectedGame.value) ?? null);
  return { selected, inspected, feature, highlight, view, glow, picked, hiddenRamps, threeD, places, placeMarks, pointed, cardGames, madeGames, games, selectedGame, game };
}

export type State = ReturnType<typeof createState>;
