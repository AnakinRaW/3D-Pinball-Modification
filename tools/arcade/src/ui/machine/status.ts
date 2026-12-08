// The machine's state for the Devices page: the firmware's status lines while the page shows. The
// lines only read the drivers, so they run beside a game and beside the operator test.
import { signal } from "@preact/signals";
import { useEffect } from "preact/hooks";
import { readStatusLine, statusCommands } from "../../link/status-lines";
import { sendLine, watchLines } from "./connection";

// the values of the last status line, null until one came
export const status = signal<Record<string, string> | null>(null);

// Watches the status lines while the page that calls it shows.
export function useStatus(): void {
  useEffect(() => {
    const stop = watchLines((line) => {
      const values = readStatusLine(line.text);
      if (values) status.value = values;
    });
    void sendLine(statusCommands.watch);
    return () => {
      stop();
      status.value = null;
      void sendLine(statusCommands.stop);
    };
  }, []);
}

// Gets a number of the status, null where the machine sent none.
export const statusValue = (name: string): number | null => {
  const v = status.value?.[name];
  return v === undefined || v === "" ? null : Number(v);
};
