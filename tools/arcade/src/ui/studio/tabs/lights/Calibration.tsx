// The Lights tab's calibration: the playfield and the ambient lights lit steadily, each in one color
// and with the brightness it may reach at most, while the current counts the most coils that pull at
// once. The firmware's lamps hold the ambient lights at what the adapter leaves them, and the panel
// names that brightness where it lies below the slider. With the machine connected, the levels start
// from its config, Live shows them on its LEDs, and Save writes them into its config.
import { signal } from "@preact/signals";
import { useState } from "preact/hooks";
import { parse } from "yaml";
import { CONFIG_PATH, writeConfig } from "../../../../link/card-link";
import { setLampNumber } from "../../../../model/lamp-wiring";
import { busy, connection, run } from "../../../machine/connection";
import type { LightsModule } from "../../../../sim/lights";
import { advance, ambientBrightness, FRAME_MS, lights, nowMs, playfieldBrightness, running } from "./lights-state";
import { hidePlayground, showPlayground, SWATCHES, toRgb } from "./Playground";
import { SHOW_KEY } from "./show-state";

const KEY = SHOW_KEY + 1; // above the keys of the playground's effects and of a show
const SETTLE_MS = 5 * FRAME_MS; // the lighting driver raises the LEDs' current over a few frames
const FULL = 255; // ambientLimit() where nothing holds the ambient lights back
const WHITE = "#ffffff";
const DARK = "#000000";

export const calibrating = signal(false);
export const coilsPull = signal(true);
const playfieldColor = signal(WHITE);
const ambientColor = signal(WHITE);

// Lights both areas in their colors at their levels. A standing clock runs on until the change shows
// in full.
export function lightCalibration(m: LightsModule): void {
  m.setBrightness(playfieldBrightness.value, ambientBrightness.value);
  m.effect({ target: "playfield", key: KEY, priority: 1, kind: "set", a: toRgb(playfieldColor.value) });
  m.effect({ target: "ambient", key: KEY, priority: 1, kind: "set", a: toRgb(ambientColor.value) });
  if (!running.value) advance(m, SETTLE_MS);
}

const PLAYFIELD_KEY = "playfield_brightness";
const AMBIENT_KEY = "ambient_brightness";
const PERCENT = 100;
const readText = async (): Promise<string> =>
  new TextDecoder().decode(await connection.value!.link.get(CONFIG_PATH)).replace(/\r\n?/g, "\n");

// Starts the levels from the connected machine's config, 1 for a level it does not name.
async function readLevels(): Promise<void> {
  if (!connection.value || busy()) return;
  const levels = await readText()
    .then((text) => (parse(text) as { lamps?: Record<string, unknown> } | null)?.lamps ?? {})
    .catch(() => null);
  const m = lights.value;
  if (!levels || !calibrating.value || !m) return;
  playfieldBrightness.value = Number(levels[PLAYFIELD_KEY] ?? 1);
  ambientBrightness.value = Number(levels[AMBIENT_KEY] ?? 1);
  lightCalibration(m);
}

// Writes the levels into the connected machine's config and gets what came of it.
async function saveLevels(): Promise<string> {
  let said = "The card is busy";
  await run("Writing the brightness…", async (c) => {
    try {
      const text = await readText();
      if (!text) throw new Error(`${CONFIG_PATH} is not on the card`);
      const level = (v: number) => Math.round(v * PERCENT) / PERCENT;
      await writeConfig(c.link, setLampNumber(setLampNumber(text, PLAYFIELD_KEY, level(playfieldBrightness.value)), AMBIENT_KEY, level(ambientBrightness.value)));
      return (said = "Saved. The machine reads it at its next start");
    } catch (error) {
      said = error instanceof Error ? error.message : String(error);
      throw error;
    }
  });
  return said;
}

// Opens the calibration over the playground, whose effects leave the lamps until it closes. The
// caller has opened the playground.
export function openCalibration(): void {
  calibrating.value = true;
  const m = lights.value;
  if (!m) return;
  hidePlayground(m);
  lightCalibration(m);
  void readLevels();
}

// Takes the calibration off the lamps, gives them full brightness again and puts the playground's
// effects back.
export function closeCalibration(): void {
  if (!calibrating.value) return;
  calibrating.value = false;
  const m = lights.value;
  if (!m) return;
  m.removeLayer(KEY);
  m.setBrightness(1, 1);
  showPlayground(m);
}

export function CalibrationPanel() {
  const [said, setSaid] = useState("");
  const m = lights.value;
  if (!m) return null;
  void nowMs.value; // the limit changes with the frames, so the panel follows the clock
  const limit = m.ambientLimit();
  const held = limit < Math.round(FULL * ambientBrightness.value);
  const area = (label: string, field: string, color: typeof playfieldColor, level: typeof playfieldBrightness) => {
    const pick = (c: string) => {
      color.value = c;
      lightCalibration(m);
    };
    return (
      <div class="group" data-area={field}>
        <h3>{label}</h3>
        <div class="swatches">
          {[...SWATCHES, DARK].map((c) => (
            <button key={c} class={color.value === c ? "swatch on" : "swatch"} data-color={c} title={c === DARK ? "Off" : c} style={{ background: c }} onClick={() => pick(c)} />
          ))}
          <input type="color" value={color.value} title="Another color" onInput={(e) => pick((e.target as HTMLInputElement).value)} />
        </div>
        <label class="field">
          <span>Brightness</span>
          <input
            type="range"
            data-field={`${field}-brightness`}
            min={0}
            max={1}
            step={0.01}
            value={level.value}
            onInput={(e) => {
              level.value = Number((e.target as HTMLInputElement).value);
              lightCalibration(m);
            }}
          />
          <output>{Math.round(level.value * 100)} %</output>
        </label>
      </div>
    );
  };
  return (
    <div class="lights-calibration">
      {area("Playfield", "playfield", playfieldColor, playfieldBrightness)}
      {area("Ambient", "ambient", ambientColor, ambientBrightness)}
      <p class="current-dimmed" data-testid="ambient-held">
        {held ? `Held at ${Math.round((limit / FULL) * 100)} %` : ""}
      </p>
      <label class="field">
        <span>Coils pull</span>
        <input type="checkbox" data-field="coils-pull" checked={coilsPull.value} onChange={(e) => (coilsPull.value = (e.target as HTMLInputElement).checked)} />
      </label>
      <button data-action="save-levels" disabled={!connection.value} title={connection.value ? "" : "Connect the Teensy to use this"} onClick={() => void saveLevels().then(setSaid)}>
        Save to the machine
      </button>
      {said && <p class="muted" data-testid="levels-said">{said}</p>}
    </div>
  );
}
