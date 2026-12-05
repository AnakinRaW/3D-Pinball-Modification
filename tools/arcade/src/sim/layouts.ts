// The host views' layout files in the WebAssembly module: the firmware's slide reader reads an edited
// file in place of the one the firmware carries, so the Screens tab draws it at once, and its tables
// give the JSON Schema the editor completes a file with.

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
  layoutLoad(name: string, yaml: string): { ok: boolean; problems: LayoutProblem[] };
  layoutSchema(host: boolean): string; // a host's layout, or a game's slide where host is false
  layoutBoxes(): LayoutBox[]; // the widgets of the notice the scene shows, none where it shows none
  screenReference(on: boolean): void; // the notices as the C++ reference builds them
}

// the scenes of the gallery that show a view built from a layout file, by the file's name
export const LAYOUT_SCENES: Record<string, string[]> = {
  "notice-view": ["start-report", "restarted", "no-card", "end-game", "failed-device"],
};

// Gets the name of a layout file from its path, "notice-view" from ".../views/notice-view.yml".
export const layoutNameOf = (path: string) => path.replace(/^.*\//, "").replace(/\.yml$/, "");

// Writes a problem as an editor and a log show it: "notice-view.yml:12:5: wobble: unknown key".
export const layoutProblemLine = (p: LayoutProblem) => `${p.file}:${p.line}:${p.column}: ${p.text}`;
