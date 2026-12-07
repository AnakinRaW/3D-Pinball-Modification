// Light shows on the firmware's show player in the WebAssembly module. The module reads a .lights
// file, reports each mistake with its line and column, and plays the show on the lamps of one
// layer in every pass of its clock. firmware/src/components/show-player.h gives the format.

// a mistake in a show's file
export interface ShowProblem {
  line: number;
  column: number;
  text: string;
}

// what the module read from a show's file
export interface ShowInfo {
  ok: boolean;
  problems: ShowProblem[];
  name: string;
  lengthMs: number;
  effects: number;
  tracks: number;
}

// the module's show functions, as firmware/sim/simulator.cpp binds them
export interface ShowModule {
  showLoad(yaml: string, file: string): ShowInfo;
  showStart(key: number, priority: number): void;
  // starts the loaded show on the layer as though it had begun ms ago, so the lamps show it at ms
  showSeek(key: number, priority: number, ms: number): void;
  showStop(): void;
  showPlaying(): boolean;
}

// Writes a mistake as file:line:column: text.
export const problemLine = (file: string, p: ShowProblem) => `${file}:${p.line}:${p.column}: ${p.text}`;
