// The layout files of the host's views and the built-in games' slides in the Screens tab: the text
// of each file as the editor holds it, the mistakes the firmware's slide reader finds in it, the
// widget picked, and the places of the widgets the screen shows. A text read into the module draws
// at once, and a file is written back into the repository through the dev server.
import { signal } from "@preact/signals";
import { sources } from "../../../../sources";
import { gameOfLayout, LAYOUT_SCENES, layoutNameOf, viewFolderOf, type LayoutBox, type LayoutModule, type LayoutProblem } from "../../../../sim/layouts";
import type { ScreenModule } from "../../../../sim/screen";
import { applyChange, changeBetween, type Change } from "./layout-edit";
import { scene } from "./screen-state";

export type EditorModule = LayoutModule & ScreenModule;

// the path the dev server writes a layout file under, followed by the file's name
export const LAYOUT_PATH = "/layouts/";

// the files of the repository, by name, with line feeds alone, as the editor keeps them
export const repoLayouts = (): Record<string, string> =>
  Object.fromEntries(Object.entries(sources.hostLayouts).map(([path, text]) => [layoutNameOf(path), text.replace(/\r\n?/g, "\n")]));

// the folder each host view's file stands in below the views' folder, "" for the folder itself
export const viewFolders: Record<string, string> = Object.fromEntries(
  Object.keys(sources.hostLayouts).map((path) => [layoutNameOf(path), viewFolderOf(path)]),
);

export const layoutTexts = signal<Record<string, string>>(repoLayouts());
// The editor opens on the first of the host's views.
export const layoutName = signal(Object.keys(layoutTexts.value).find((n) => gameOfLayout(n) === null) ?? "");
export const layoutProblems = signal<LayoutProblem[]>([]);
export const picked = signal<number | null>(null);
// the scene of CODE_SCENES the editor shows in place of a file, null while a file shows
export const codeScene = signal<string | null>(null);
export const boxes = signal<LayoutBox[]>([]);
// the texts as the repository last held them, which tell an edited file from a written one
export const saved = signal<Record<string, string>>(repoLayouts());

export function hasLayouts(module: unknown): module is EditorModule {
  const m = module as Record<string, unknown> | null;
  return !!m && ["layoutNames", "layoutLoad", "layoutSchema", "layoutBoxes"].every((name) => typeof m[name] === "function");
}

// Gets whether the screen shows a scene built from a layout file.
export const showsLayout = (name: string) => (LAYOUT_SCENES[name] ?? []).includes(scene.value);

// Reads a text in place of a layout file and draws the scene again where it shows the file. Returns
// the mistakes the reader found.
export function applyLayout(module: EditorModule, name: string, text: string): LayoutProblem[] {
  layoutTexts.value = { ...layoutTexts.value, [name]: text };
  const read = module.layoutLoad(name, text);
  if (name === layoutName.value) layoutProblems.value = read.problems;
  if (showsLayout(name)) module.screenScene(scene.value);
  boxes.value = module.layoutBoxes(layoutName.value);
  return read.problems;
}

// the text editor's way to take a change, so the change enters its history and Undo takes it back
let dispatch: ((change: Change) => void) | null = null;
export const takeChanges = (to: ((change: Change) => void) | null) => {
  dispatch = to;
};

const openText = () => layoutTexts.value[layoutName.value] ?? "";

// Changes the open layout file, in the text editor where it shows, as one step of Undo, and draws it.
export function editLayout(module: EditorModule, change: Change | null): void {
  if (!change) return;
  if (dispatch) dispatch(change);
  else applyLayout(module, layoutName.value, applyChange(openText(), change));
}

// Draws a change to the open layout file and leaves the text editor as it stands, as the moves of a
// drag do until commitLayout() takes them into the text.
export function previewLayout(module: EditorModule, change: Change | null): void {
  if (change) applyLayout(module, layoutName.value, applyChange(openText(), change));
}

// Takes what previewLayout() changed since the text editor held `before` into the text editor, as
// one step of Undo.
export function commitLayout(before: string): void {
  if (dispatch && openText() !== before) dispatch(changeBetween(before, openText()));
}

// Reads every layout file the editor holds into the module, as the Screens tab begins.
export function loadLayouts(module: EditorModule): void {
  for (const [name, text] of Object.entries(layoutTexts.value)) {
    if (module.layoutNames().includes(name)) applyLayout(module, name, text);
  }
}

// Gets the values a layout file shows in braces, such as "score", none for a module without them.
export const valuesOf = (module: EditorModule, name: string): string[] => module.layoutValues?.(name) ?? [];

// Gets the transitions a layout file holds, none for a module without them.
export const transitionsOf = (module: EditorModule, name: string): string[] => module.layoutTransitions?.(name) ?? [];

// Plays a transition of the open layout file on the screen, in its first scene where the screen
// shows none of the file's scenes.
export function playTransition(module: EditorModule, transition: string): void {
  const name = layoutName.value;
  const first = LAYOUT_SCENES[name]?.[0];
  if (!showsLayout(name) && first) {
    scene.value = first;
    module.screenScene(first);
  }
  module.layoutPlay(name, transition);
}

// Opens a layout file and shows its first scene where the screen shows none of its scenes. A file
// opened again keeps its picked widget where `unpick` is false.
export function showLayout(module: EditorModule, name: string, unpick = true): void {
  codeScene.value = null;
  if (unpick || name !== layoutName.value) picked.value = null;
  layoutName.value = name;
  layoutProblems.value = module.layoutLoad(name, layoutTexts.value[name] ?? "").problems;
  const first = LAYOUT_SCENES[name]?.[0];
  if (!showsLayout(name) && first) {
    scene.value = first;
    module.screenScene(first);
  }
  boxes.value = module.layoutBoxes(layoutName.value);
}

// Picks a widget of the open file. Where the sample shown leaves it out, the screen turns to the
// first sample of the file that builds it, so the screen can mark it.
export function pickWidget(module: EditorModule, index: number | null): void {
  picked.value = index;
  if (index === null || boxes.value.some((b) => b.index === index)) return;
  for (const key of LAYOUT_SCENES[layoutName.value] ?? []) {
    if (key === scene.value) continue;
    module.screenScene(key);
    const found = module.layoutBoxes(layoutName.value);
    if (found.some((b) => b.index === index)) {
      scene.value = key;
      boxes.value = found;
      return;
    }
  }
  module.screenScene(scene.value);
  boxes.value = module.layoutBoxes(layoutName.value);
}

// Writes a layout file into the repository through the dev server. Returns what the server said.
export async function saveLayout(name: string, text: string): Promise<string> {
  try {
    const answer = await fetch(`${LAYOUT_PATH}${name}`, { method: "POST", body: text });
    const said = await answer.text();
    if (answer.ok) saved.value = { ...saved.value, [name]: text };
    return said;
  } catch (error) {
    return `not written: ${error instanceof Error ? error.message : String(error)}`;
  }
}

// Shows a scene the firmware draws without a layout file. The open file stays open behind it, and
// picking a file shows that file again.
export function showCodeScene(module: EditorModule, key: string): void {
  codeScene.value = key;
  picked.value = null;
  scene.value = key;
  module.screenScene(key);
  boxes.value = [];
}
