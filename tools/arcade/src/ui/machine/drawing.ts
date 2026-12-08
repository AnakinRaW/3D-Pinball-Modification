// The machine's drawing and its lamps for the Machine view's pages, handed over by the app.
import { signal } from "@preact/signals";
import type { Model } from "../../state";

export const machineModel = signal<Model | null>(null);
