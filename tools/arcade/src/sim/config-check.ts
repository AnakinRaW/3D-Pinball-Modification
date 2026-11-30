// The firmware's YAML tree as a WebAssembly module, which checks a machine config as the config
// component reads it at the start: the same parser, the same room for entries, and the same
// largest file.
import { loadSimulator } from "./lights";

// a problem the config component finds, counted from 1; a broken one leaves every setting at its
// default
export interface ConfigProblem {
  line: number;
  column: number;
  text: string;
  broken: boolean;
}

export interface ConfigCheckModule {
  checkConfig(yaml: string): ConfigProblem[];
}

// Loads the module, or gets null where "npm run wasm" has not built it.
export const loadConfigCheck = () => loadSimulator<ConfigCheckModule>();
