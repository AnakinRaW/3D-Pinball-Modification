// The lines of the firmware's operator test, as host/operator-test.h writes them: after "TEST WATCH"
// the values of the page that shows, "TEST END" while no page of the test shows, and "TEST FAIL"
// with the reason for a command that did nothing.

export type TestLine =
  | { kind: "values"; layout: string; values: Record<string, string> }
  | { kind: "end" }
  | { kind: "fail"; why: string };

const START = "TEST ";
const FAIL = "TEST FAIL ";
const END = "TEST END";
const SEPARATOR = "\t";

// Reads a line of the test, nothing for a line of anything else.
export function readTestLine(text: string): TestLine | undefined {
  if (!text.startsWith(START)) return undefined;
  if (text === END) return { kind: "end" };
  if (text.startsWith(FAIL)) return { kind: "fail", why: text.slice(FAIL.length) };
  const [layout, ...parts] = text.slice(START.length).split(SEPARATOR);
  const values: Record<string, string> = {};
  for (const part of parts) {
    const at = part.indexOf("=");
    if (at > 0) values[part.slice(0, at)] = part.slice(at + 1);
  }
  return { kind: "values", layout, values };
}

// The commands that run a station, as the firmware takes them.
export const testCommands = {
  watch: "TEST WATCH",
  stop: "TEST STOP",
  open: (device: string) => `TEST OPEN ${device}`,
  press: (action: string, item?: number) => (item === undefined ? `TEST PRESS ${action}` : `TEST PRESS ${action} ${item}`),
  close: "TEST CLOSE",
};

// The layout of a device's station, as "solenoids-test-view" for "bumpers".
export const stationLayout = (device: string) => `${device}-test-view`;

// What a controls::Light holds, in the order of firmware/src/components/controls.h.
export const LIGHTS = ["lit", "unlit", "works", "warning", "failed", "unconfirmed"] as const;
export type Light = (typeof LIGHTS)[number];
export const lightOf = (value: string | undefined): Light => LIGHTS[Number(value ?? 1)] ?? "unlit";
