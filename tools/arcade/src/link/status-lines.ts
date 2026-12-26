// The machine's state as the firmware's status lines carry it, as host/status-lines.h writes them:
// after "STATUS WATCH" a line "STATUS" with every value as "name=value", separated by tabs, each time
// a value changes.

const START = "STATUS\t";
const SEPARATOR = "\t";

// Reads a status line into its values, nothing for a line of anything else.
export function readStatusLine(text: string): Record<string, string> | undefined {
  if (!text.startsWith(START)) return undefined;
  const values: Record<string, string> = {};
  for (const part of text.slice(START.length).split(SEPARATOR)) {
    const at = part.indexOf("=");
    if (at > 0) values[part.slice(0, at)] = part.slice(at + 1);
  }
  return values;
}

// The commands that start and end the lines, as the firmware takes them.
export const statusCommands = {
  watch: "STATUS WATCH",
  stop: "STATUS STOP",
};

// The tiles of the warning lights in the firmware's order, as host/device-tiles.h numbers them.
export const TILES = [
  "Sea lion",
  "Drain beam",
  "Solenoids",
  "Ball sensors",
  "Targets & bells",
  "Separator",
  "Lights",
  "Speaker",
  "Memory card",
  "Toggle",
  "Screen",
] as const;
