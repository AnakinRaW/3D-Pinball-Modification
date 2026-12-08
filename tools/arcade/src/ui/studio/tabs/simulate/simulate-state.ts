// The simulated machine of the Simulate tab: a separate instance of the WebAssembly module, which the
// power switch starts and drops. On, the machine config and the boot film go onto its card, and
// the firmware's host starts as main.cpp starts it. Off, the instance goes, so the next start
// begins from nothing, as the machine does after a power cycle. Its clock runs while Simulate shows,
// and each pass hands the 3D view the lamps' colors and the coils that pull.
import { signal } from "@preact/signals";
import { sources } from "../../../../sources";
import { COIL_PARTS, partEvent, type HostModule } from "../../../../sim/host";
import type { LayoutModule } from "../../../../sim/layouts";
import { drawingColors, fillSkipped, loadLights, readChains, type LightsModule } from "../../../../sim/lights";
import { putOnCard, type CardFile } from "../../../../sim/screen";
import type { Model, State } from "../../../../state";
import { layoutTexts } from "../screens/layouts";

export type SimulateModule = LightsModule & HostModule & LayoutModule;
export type Power = "off" | "starting" | "on" | "missing" | "failed";

// the scene in which the firmware's host leads the screen
const HOST_SCENE = "host";
// the boot film on the card, which the host plays where host.boot_film says so
const BOOT_FILM: CardFile = { path: "/video/intro.rgb", url: sources.introRgb };

export const machine = signal<SimulateModule | null>(null);
export const power = signal<Power>("off");
// the screen that leads the player, as the host names it
export const stage = signal("");
// the parts a coil holds pulled, until the module's time in ms given
export const pulled = signal<Map<string, number>>(new Map());
// the position the toggle switch shows, 1 or 0
export const toggle = signal(0);

// the game the clock last started from the game choice, so a return to the choice keeps it
let launched: string | null = null;
// the sea lion's position in the rotary sensor's steps since the start
const rotor = { position: 0 };
// a start in flight, which a power off cuts short
let starting = 0;

// Reads the layout files the Screens tab holds into the module, so the host draws the views as the
// editor last left them.
function loadLayouts(m: SimulateModule): void {
  const known = new Set(m.layoutNames());
  for (const [name, text] of Object.entries(layoutTexts.value)) if (known.has(name)) m.layoutLoad(name, text);
}

// Switches the machine on: a fresh instance of the module, the machine config, the card's files,
// the screen and the host. The boot film plays first where the config says so.
export async function powerOn(model: Model): Promise<void> {
  if (power.value === "on" || power.value === "starting") return;
  const start = ++starting;
  power.value = "starting";
  const m = (await loadLights().catch(() => null)) as SimulateModule | null;
  if (start !== starting) return;
  if (!m) {
    power.value = "missing";
    return;
  }
  if (!m.setUp(model.hw.configText) || !m.screenBegin()) {
    power.value = "failed";
    return;
  }
  // The film lies on the card before the host reads it.
  await putOnCard(m, BOOT_FILM);
  if (start !== starting) return;
  loadLayouts(m);
  m.screenScene(HOST_SCENE);
  launched = null;
  rotor.position = 0;
  toggle.value = 0;
  pulled.value = new Map();
  machine.value = m;
  stage.value = m.hostStage();
  power.value = "on";
}

// Switches the machine off. The instance goes with everything it held.
export function powerOff(): void {
  ++starting;
  machine.value = null;
  stage.value = "";
  pulled.value = new Map();
  power.value = "off";
}

// Starts the game picked at the top left from the game choice, once for each visit of the choice
// after a start or a new pick, so the choice stays where the player returns to it.
export function launchPicked(m: SimulateModule, state: Pick<State, "game">): void {
  const game = state.game.value;
  if (stage.value !== "choice" || !game || game.source !== "firmware" || launched === game.key) return;
  launched = game.key;
  m.screenPlay(game.id);
}

// Lets the game picked next start from the game choice.
export const pickChanged = () => {
  launched = null;
};

// Takes the coils the module pulled into the parts they hold pulled, and lets go of those whose
// pull has ended.
export function followCoils(m: SimulateModule): boolean {
  const now = m.nowMs();
  const next = new Map([...pulled.value].filter(([, until]) => until > now));
  for (const p of m.coilPulls()) {
    const part = COIL_PARTS[p.coil];
    if (part) next.set(part, p.ms + p.pullMs);
  }
  const changed = next.size !== pulled.value.size || [...next.keys()].some((k) => !pulled.value.has(k));
  if (changed) pulled.value = next;
  return changed;
}

// Runs the machine for ms of simulated time and hands the 3D view the lamps' colors.
export function runMachine(m: SimulateModule, ms: number, model: Model, state: Pick<State, "glow" | "game">): void {
  m.step(ms);
  stage.value = m.hostStage();
  launchPicked(m, state);
  followCoils(m);
  const { pf, hw } = model;
  state.glow.value = fillSkipped(drawingColors(pf, hw, readChains(m)), pf, hw, m.profile().perimeterStep);
}

// Hands the machine what a click on a part sets off. Gets false for a part that sets nothing off.
export function clickPart(id: string): boolean {
  const m = machine.value;
  return !!m && partEvent(m, id, rotor);
}

// Flips the toggle switch, which publishes the position it moved to.
export function flipToggle(): void {
  const m = machine.value;
  if (!m) return;
  toggle.value = toggle.value ? 0 : 1;
  m.driverEvent("toggleSwitched", 0, toggle.value);
}
