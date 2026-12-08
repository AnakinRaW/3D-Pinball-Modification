// What the studio's tabs share: the tab in view, and the mode in focus. A mode picked in Rules is the
// focus, and Screens, Lights and Sounds then show what lies on its layer.
import { signal } from "@preact/signals";

export type TabKey = "rules" | "screens" | "lights" | "sounds" | "simulate";

export const tab = signal<TabKey>("lights");
// the mode in focus, by its key in the game's files, or null for the whole game
export const focus = signal<string | null>(null);
