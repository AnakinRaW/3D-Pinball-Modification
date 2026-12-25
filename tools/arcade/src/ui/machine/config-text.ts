// The text of the machine config that the pages config.yml and Lamps edit, read from the card and
// written back to it, with the problems the firmware's config check and the schema find in it. Both
// pages hold one text, so a change of either shows in the other. The browser keeps the text for its tab,
// so a reload loses no change, and the dev server writes it into the repository as the defaults.
import { batch, computed, effect, signal } from "@preact/signals";
import { useEffect } from "preact/hooks";
import repoConfig from "../../../../../firmware/src/resources/config.yml?raw";
import { CONFIG_PATH, writeConfig } from "../../link/card-link";
import type { Connection } from "../../link/web-serial";
import { withConfig } from "../../model/config";
import { schemaProblemsAt } from "../../model/config-schema";
import type { ConfigProblem } from "../../sim/config-check";
import { lights } from "../studio/tabs/lights/lights-state";
import { restartWith } from "../studio/tabs/lights/restart";
import { busy, checker, connection, progress, run } from "./connection";
import { machineModel } from "./drawing";

const WRITER = "/machine-config"; // where the dev server takes the repository's config, server/machine-config.ts
const KEPT = "machine-config"; // the browser's key of the text
const lineFeeds = (text: string) => text.replace(/\r\n?/g, "\n");

export const config = signal(sessionStorage.getItem(KEPT) ?? "");
effect(() => sessionStorage.setItem(KEPT, config.value));
// the repository's config, as the page loaded it or saved it last
const defaults = signal(lineFeeds(repoConfig));
export const isDefault = computed(() => config.value === defaults.value);
export const defaultsSaid = signal(""); // how the last save of the defaults went
export const problems = signal<ConfigProblem[]>([]);
// the lines, counted from 1, that Load defaults changed or added
export const changed = signal<number[]>([]);

export function check(text: string): ConfigProblem[] {
  const found = [...(checker.value?.checkConfig(text) ?? []), ...schemaProblemsAt(text, !checker.value)].sort(
    (a, b) => a.line - b.line || a.column - b.column,
  );
  problems.value = found;
  return found;
}

// Gets the lines of after, counted from 1, that a longest common run of lines with before leaves
// out: the lines Load defaults changed or added.
export function changedLines(before: string, after: string): number[] {
  const a = before.split("\n");
  const b = after.split("\n");
  // common[i][j] is the length of the longest common run of a from i and b from j
  const common = Array.from({ length: a.length + 1 }, () => new Array<number>(b.length + 1).fill(0));
  for (let i = a.length - 1; i >= 0; i--) {
    for (let j = b.length - 1; j >= 0; j--) {
      common[i]![j] = a[i] === b[j] ? common[i + 1]![j + 1]! + 1 : Math.max(common[i + 1]![j]!, common[i]![j + 1]!);
    }
  }
  const out: number[] = [];
  let i = 0;
  let j = 0;
  while (j < b.length) {
    if (i < a.length && a[i] === b[j]) {
      i++;
      j++;
    } else if (i < a.length && common[i + 1]![j]! >= common[i]![j + 1]!) {
      i++;
    } else {
      out.push(++j);
    }
  }
  return out;
}

// Takes a new text, with line feeds alone, as the editor keeps them and the card gets them. lines
// are the ones that differ from the text before.
export function setText(raw: string, lines: number[] = []): void {
  const text = lineFeeds(raw);
  batch(() => {
    config.value = text;
    changed.value = lines;
  });
  check(text);
}

// Takes the repository's config, with the lines marked that differ from the text it replaces.
export function loadDefaults(): void {
  setText(defaults.value, changedLines(config.value, defaults.value));
}

// Writes the text into the repository as the defaults. The Arcade's lamps go on with it.
export async function saveDefaults(): Promise<void> {
  const text = config.value;
  if (check(text).some((p) => p.broken)) return;
  try {
    const answer = await fetch(WRITER, { method: "POST", body: text });
    defaultsSaid.value = await answer.text();
    if (!answer.ok) return;
  } catch (error) {
    defaultsSaid.value = `config.yml not written: ${error instanceof Error ? error.message : String(error)}`;
    return;
  }
  defaults.value = text;
  const model = machineModel.value;
  if (model && lights.value) await restartWith(model, text);
  else if (model) Object.assign(model.hw, withConfig(model.hw, text));
}

async function readFromCard(c: Connection): Promise<string> {
  const file = await c.link.get(CONFIG_PATH);
  if (file.length === 0) {
    setText("");
    return `${CONFIG_PATH} is empty or not on the card`;
  }
  setText(new TextDecoder().decode(file));
  return `${CONFIG_PATH} read, ${file.length} bytes`;
}
export const readConfig = (): Promise<void> => run("Reading the config…", readFromCard);

export const configBytes = (): number => new TextEncoder().encode(config.value).length;

export const writeToCard = (): Promise<void> =>
  run("Writing the config…", async (c) => {
    // the editor checks only after a pause in typing, so the file is checked once more
    if (check(config.value).some((p) => p.broken)) throw new Error("The firmware would read no setting of this file");
    const bytes = configBytes();
    await writeConfig(c.link, config.value, (n) => progress(`Writing the config… ${n} of ${bytes} bytes`));
    return `${CONFIG_PATH} written and read back, ${bytes} bytes. The machine reads it at its next start`;
  });

// Keeps the text ready while a page that edits it shows: the config of the card comes in once the
// Teensy is connected, unless a text is there, and the check runs again once the firmware's loads.
export function useConfigText(): void {
  const c = connection.value;
  useEffect(() => {
    check(config.value);
  }, [checker.value]);
  useEffect(() => {
    if (c && !config.value && !busy()) void readConfig();
  }, [c]);
}
