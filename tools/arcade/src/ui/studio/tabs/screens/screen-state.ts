// What the Screens tab shows, shared between the screen, the scene picker and the layout editor.
import { signal } from "@preact/signals";
import type { Scene } from "../../../../sim/screen";

export const scene = signal("games");
export const scenes = signal<Scene[]>([]);
