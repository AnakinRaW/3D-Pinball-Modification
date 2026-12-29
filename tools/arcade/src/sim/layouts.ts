// The host views' layout files in the WebAssembly module: the firmware's slide reader reads an edited
// file in place of the one the firmware carries, so the Screens tab draws it at once, and its tables
// give the JSON Schema the editor completes a file with.

// what a layout file holds: a host's layout, a game's slide or a template
export type LayoutFormat = "host" | "slide" | "template";

// a mistake the slide reader or the YAML tree found, with its place in the file
export interface LayoutProblem {
  file: string;
  line: number;
  column: number;
  text: string;
}

// the place of a built widget on the screen, by its place in the layout's order
export interface LayoutBox {
  index: number;
  x: number;
  y: number;
  width: number;
  height: number;
}

// the module's layout functions, as firmware/sim/layout-simulator.cpp binds them
export interface LayoutModule {
  layoutNames(): string[]; // the layouts the firmware carries, such as "notice-view"
  layoutText(name: string): string; // the file the firmware carries
  layoutValues(name: string): string[]; // the values the layout shows in braces, such as "score"
  layoutLoad(name: string, yaml: string): { ok: boolean; problems: LayoutProblem[] };
  layoutSchema(format: LayoutFormat): object; // the schema of a file of that format
  layoutColors(): Record<string, string>; // the palette's colors by name, each as "#rrggbb"
  layoutBoxes(name: string): LayoutBox[]; // the widgets of the file's view the scene shows, none where it shows none
  layoutTransitions(name: string): string[]; // the transitions the file holds, such as "close", each once
  layoutPlay(name: string, transition: string): boolean; // false where the scene shows no view of the file
}

// the scenes of the gallery that show a view or a game's slide built from a layout file, by the
// file's name
export const LAYOUT_SCENES: Record<string, string[]> = {
  "templates/players-turn": [],
  "templates/players": ["free-play", "free-play-four"],
  "adapter-dialog": ["adapter-dialog"],
  "ball-sensors-test-view": ["test-ball-sensors"],
  "balls-view": ["balls"],
  "calibrate-touch-view": ["calibrate-touch"],
  "card-test-view": ["test-card"],
  "choose-name-view": ["choose-name", "choose-name-second"],
  "curtain-view": ["curtain-closed"],
  "drain-beam-test-view": ["test-drain-beam"],
  "edge-menu-view": ["menu"],
  "extras-view": ["extras"],
  "game-card": ["games", "broken-game"],
  "game-list-view": ["game-list"],
  "game-over-view": ["game-over", "game-over-best", "game-over-single", "game-over-single-best", "game-over-single-missed", "game-over-times", "game-over-no-list"],
  "game-settings-view": ["game-settings", "game-stats", "reset-stats", "game-stats-reset"],
  "games-view": ["games", "broken-game"],
  "high-scores-view": ["high-scores", "high-scores-champions"],
  "launch-card-view": ["launch-card"],
  "levels-view": ["sound", "lights"],
  "lights-test-view": ["test-lights"],
  "name-view": ["name"],
  "notice-view": ["start-report", "restarted", "no-card", "end-game", "failed-device", "reset-stats"],
  "record-sensor-view": ["record-sensor"],
  "rule-card-view": ["rules", "rules-in-game"],
  "score-lists-view": ["score-lists"],
  "sea-lion-test-view": ["test-sea-lion"],
  "sensors-view": ["ball-sensors"],
  "separator-test-view": ["test-separator"],
  "service-view": ["service", "adapter-dialog"],
  "settings-view": ["settings"],
  "setup-view": ["setup"],
  "shake-view": ["shake"],
  "solenoids-test-view": ["test-solenoids"],
  "status-view": ["game-runs", "balls", "shake", "device-fails", "device-works"],
  "test-menu-view": ["test-menu"],
  "toast-view": ["device-fails", "device-works"],
  "toggle-test-view": ["test-toggle"],
  "warning-lights-view": ["warning-lights", "failed-device"],
  "warnings-view": ["warnings"],
  "free-play/play": ["free-play", "free-play-four"],
};

// the scenes of the gallery that the firmware draws from its code alone, without a layout file
export const CODE_SCENES = ["loading"];

// Gets the name of a layout file from its path: "notice-view" from ".../views/notice-view.yml",
// "free-play/play" from a game's slide ".../games/free-play/slides/play.yml", "templates/players"
// from a template ".../resources/templates/players.yml", and "free-play/templates/players" from a
// game's template ".../games/free-play/templates/players.yml".
export function layoutNameOf(path: string): string {
  const slide = /\/games\/([^/]+)\/slides\/([^/]+)\.yml$/.exec(path);
  if (slide) return `${slide[1]}/${slide[2]}`;
  const gameTemplate = /\/games\/([^/]+)\/templates\/([^/]+)\.yml$/.exec(path);
  if (gameTemplate) return `${gameTemplate[1]}/templates/${gameTemplate[2]}`;
  const template = /\/resources\/templates\/([^/]+)\.yml$/.exec(path);
  return template ? `templates/${template[1]}` : path.replace(/^.*\//, "").replace(/\.yml$/, "");
}

// Gets the folder of a host view's layout file below the views' folder, "in-game" from
// ".../resources/views/in-game/toast-view.yml", "" for a file in the views' folder itself and for a
// game's slide.
export function viewFolderOf(path: string): string {
  return /\/resources\/views\/(.+)\/[^/]+\.yml$/.exec(path)?.[1] ?? "";
}

// Gets the game a layout file belongs to, "free-play" from "free-play/play" and from
// "free-play/templates/players", null for a host's view and for a template of the firmware.
export const gameOfLayout = (name: string): string | null =>
  name.includes("/") && !name.startsWith("templates/") ? name.slice(0, name.indexOf("/")) : null;

// Writes a problem as an editor and a log show it: "notice-view.yml:12:5: wobble: unknown key".
export const layoutProblemLine = (p: LayoutProblem) => `${p.file}:${p.line}:${p.column}: ${p.text}`;
