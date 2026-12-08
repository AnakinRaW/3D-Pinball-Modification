// A device's page runs the firmware's station of that device: it opens the station with
// "TEST OPEN", presses its buttons with "TEST PRESS" and reads its values from the lines "TEST
// WATCH" brings. The firmware keeps every rule of the test, so a press the station refuses comes
// back as the value "note". Leaving the last device's page closes the test. A page that follows
// another keeps the test running, and the firmware puts the next station in place of the last.
import { signal } from "@preact/signals";
import { useEffect } from "preact/hooks";
import { readTestLine, stationLayout, testCommands } from "../../../link/test-lines";
import { sendLine, watchLines } from "../connection";

export interface StationState {
  device: string | null; // the device whose page runs the station
  values: Record<string, string>; // the station's values, while its page shows on the machine
  waiting: boolean; // the machine shows no page of this station yet
  failed: string | null; // why the last command did nothing
}

export const station = signal<StationState>({ device: null, values: {}, waiting: false, failed: null });

let stopWatching: (() => void) | null = null;
let closing: ReturnType<typeof setTimeout> | null = null;

function take(text: string): void {
  const line = readTestLine(text);
  const s = station.value;
  if (!line || s.device === null) return;
  if (line.kind === "fail") station.value = { ...s, failed: line.why };
  else if (line.kind === "end") station.value = { ...s, values: {}, waiting: true };
  else if (line.layout === stationLayout(s.device)) station.value = { ...s, values: line.values, waiting: false, failed: null };
  else station.value = { ...s, values: {}, waiting: true };
}

// Opens the station of a device, and watches its values unless that runs already.
export function openStation(device: string): void {
  if (closing) {
    clearTimeout(closing);
    closing = null;
  }
  if (!stopWatching) {
    stopWatching = watchLines((line) => take(line.text));
    void sendLine(testCommands.watch);
  }
  if (station.value.device === device) return;
  station.value = { device, values: {}, waiting: true, failed: null };
  void sendLine(testCommands.open(device));
}

// Closes the test unless another device's page opens its station in the same turn.
export function leaveStation(): void {
  closing = setTimeout(() => {
    closing = null;
    stopWatching?.();
    stopWatching = null;
    station.value = { device: null, values: {}, waiting: false, failed: null };
    void sendLine(testCommands.close);
    void sendLine(testCommands.stop);
  }, 0);
}

// Presses a button of the station, as the display's touch does. A button of a list takes its item.
export function press(action: string, item?: number): void {
  void sendLine(testCommands.press(action, item));
}

// Runs the station of a device while the page shows.
export function useStation(device: string): void {
  useEffect(() => {
    openStation(device);
    return leaveStation;
  }, [device]);
}

// Gets whether the machine shows this device's station and sends its values.
export const live = (device: string): boolean => station.value.device === device && !station.value.waiting;

// Gets a number of the station's values, null where it has none, so a page shows "–" for it.
export const value = (name: string): number | null => {
  const v = station.value.values[name];
  return v === undefined || v === "" ? null : Number(v);
};

// Gets a number of the station's values, 0 where it has none.
export const num = (name: string): number => Number(station.value.values[name] ?? 0);

// Gets a text of the station's values, "" where it has none.
export const text = (name: string): string => station.value.values[name] ?? "";
