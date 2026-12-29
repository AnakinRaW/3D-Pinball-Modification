// What the Lamps page holds: the wiring the config's text gives, the list, the lamp and the strip's LED
// picked, and the changes to take back. A change writes the config's text, which the page config.yml shares.
import { batch, computed, signal } from "@preact/signals";
import { CHAINS, loadConfig, SECTIONS, STRIP_GROUPS } from "../../../../model/config";
import { gapBetween, inGap, litLeds, putBefore, putInGroup, sectionOf, setGaps, wiringOf, writeWiring, type Section, type Strip, type Wiring } from "../../../../model/lamp-wiring";
import { config, setText } from "../../config-text";

type Rgb = [number, number, number];

export const LABELS: Record<string, string> = {
  perimeter_left: "Perimeter left",
  perimeter_right: "Perimeter right",
  ceiling: "Ceiling",
  playfield_lower: "Lower",
  playfield_middle: "Middle",
  playfield_upper: "Upper",
};
export const COLORS: Record<string, Rgb> = {
  perimeter_left: [90, 120, 200],
  perimeter_right: [90, 120, 200],
  ceiling: [200, 120, 90],
  playfield_lower: [60, 210, 190],
  playfield_middle: [255, 190, 40],
  playfield_upper: [200, 110, 255],
};
const LED_BYTES = 3; // red, green and blue

export const css = (c: Rgb) => `rgb(${c.join(",")})`;
export const isSection = (list: string): list is Section => (SECTIONS as readonly string[]).includes(list);
export const isStrip = (list: string): list is Strip => (STRIP_GROUPS as readonly string[]).includes(list);

// the wiring, null for a text that is empty or no YAML
export const wiring = computed<Wiring | null>(() => {
  try {
    const w = wiringOf(config.value);
    return SECTIONS.some((s) => w.chains[s]) ? w : null;
  } catch {
    return null;
  }
});
export const openList = signal<string>(SECTIONS[0]); // a strip, a section or a named group
export const pickedLamp = signal<string | null>(null);
export const wireByClick = signal(false);
export const pickedLed = signal<number | null>(null); // on the open strip
// a gap by two clicks: off, waiting for its first end, or that end
export const gapByClick = signal<"off" | "first" | number>("off");

export function openAs(list: string): void {
  batch(() => {
    if (list !== openList.value) {
      pickedLed.value = null;
      gapByClick.value = "off";
    }
    openList.value = list;
  });
}

// The texts before each change and after each change taken back. They lead to the text `ours`, so a
// text from the card, the defaults or the page config.yml starts them anew.
const past = signal<string[]>([]);
const future = signal<string[]>([]);
const ours = signal("");
const continues = () => ours.value === config.value;

export const canUndo = () => continues() && past.value.length > 0;
export const canRedo = () => continues() && future.value.length > 0;

function take(text: string, before: string[], after: string[]): void {
  batch(() => {
    past.value = before;
    future.value = after;
    ours.value = text;
    setText(text);
  });
}

export function edit(next: Wiring): void {
  const before = config.value;
  const text = writeWiring(before, next);
  if (text !== before) take(text, [...(continues() ? past.value : []), before], []);
}

export function undo(): void {
  if (canUndo()) take(past.value[past.value.length - 1]!, past.value.slice(0, -1), [...future.value, config.value]);
}
export function redo(): void {
  if (canRedo()) take(future.value[future.value.length - 1]!, [...past.value, config.value], future.value.slice(0, -1));
}

// Puts a lamp into the open list before another one, or at its end.
export function place(name: string, before: string | null): void {
  const list = openList.value;
  const w = wiring.value;
  if (w && !isStrip(list)) edit(isSection(list) ? putBefore(w, name, list, before) : putInGroup(w, list, name, before));
}

export function pick(name: string): void {
  pickedLamp.value = name;
  // a lamp picked beside an open strip opens the section it lies on
  if (isStrip(openList.value)) openAs((wiring.value && sectionOf(wiring.value, name)) ?? SECTIONS[0]);
  else if (wireByClick.value) place(name, null);
}

// Picks an LED of the open strip, which may be an end of the gap being made.
export function pickLed(led: number): void {
  pickedLed.value = led;
  const from = gapByClick.value;
  const strip = openList.value;
  const w = wiring.value;
  if (from === "off" || !w || !isStrip(strip)) return;
  if (from === "first") {
    gapByClick.value = led;
    return;
  }
  gapByClick.value = "off";
  edit(setGaps(w, strip, [...(w.gaps[strip] ?? []), gapBetween(from, led)]));
}

// A lamp's LEDs in words, a run as its first and last.
export const ledsText = (leds: number[]) => {
  const run = leds.every((led, i) => i === 0 || led === leds[i - 1]! + 1);
  return run && leds.length > 1 ? `${leds[0]}–${leds[leds.length - 1]}` : leds.join(", ");
};

// The colors of every chain with the picked lamp alone lit in white, on the LEDs and as bright as the
// machine shows it with the config's adapter, or with the open strip in its
// color, dark in its gaps, and its picked LED in white.
export function liveColors(): Uint8Array[] {
  const w = wiring.value;
  const name = pickedLamp.value;
  const out = CHAINS.map((c) => {
    const group = w && Object.keys(w.chains).find((g) => w.chains[g] === c);
    return new Uint8Array(LED_BYTES * (group ? w.counts[group]! : 0));
  });
  const strip = openList.value;
  if (w && isStrip(strip)) {
    const leds = out[(CHAINS as readonly string[]).indexOf(w.chains[strip]!)];
    for (let led = 0; leds && led < w.counts[strip]!; led++) {
      if (led === pickedLed.value) leds.fill(255, LED_BYTES * led, LED_BYTES * (led + 1));
      else if (!inGap(w, strip, led)) leds.set(COLORS[strip]!, LED_BYTES * led);
    }
    return out;
  }
  const section = w && name ? sectionOf(w, name) : null;
  if (!w || !name || !section) return out;
  const chain = out[(CHAINS as readonly string[]).indexOf(w.chains[section]!)];
  const { leds, value } = litLeds(w, name, loadConfig(config.value).adapterA);
  for (const led of leds) chain?.fill(value, LED_BYTES * led, LED_BYTES * (led + 1));
  return out;
}
