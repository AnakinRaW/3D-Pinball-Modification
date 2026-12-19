// The moment of a simulated run that the Rules tab shows: the lines of the handler a step of the trace
// ran, lit in the text, with the values its actions left beside them.
import { signal } from "@preact/signals";

export interface Fired {
  path: string; // the mode's file
  lit: number[]; // the handler's lines, counted from 1
  values: Map<number, string>; // what each line left, by its line
}

export const fired = signal<Fired | null>(null);

// the state of the Flow at the moment shown: the modes running, the modes that ran and ended, and
// each count's figure, such as "2/3", by the step's id
export interface FlowMoment {
  running: Set<string>;
  ended: Set<string>;
  counts: Map<string, string>;
}

export const moment = signal<FlowMoment | null>(null);
