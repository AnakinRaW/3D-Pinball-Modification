// The firmware's lamps component, lighting driver and screen as one WebAssembly module, shared by the
// studio's tabs: the module, its simulated clock, the colors of the frame shown and the adapter's
// profile. A pass of the clock hands the drawing and the current readout the chains' colors.
import { signal } from "@preact/signals";
import type { Adapter } from "../../../../model/current";
import { drawingColors, fillSkipped, loadLights, readChains, type LightsModule } from "../../../../sim/lights";
import type { Model, State } from "../../../../state";

export type Status = "loading" | "missing" | "failed" | "ready";

// the lamps hand the driver a frame every 10 ms, Lamps::FRAME_US in firmware/src/components/lamps.h
export const FRAME_MS = 10;

export const lights = signal<LightsModule | null>(null);
export const status = signal<Status>("loading");
export const running = signal(true);
export const speed = signal(1);
export const nowMs = signal(0);
export const cap = signal(255);
export const chains = signal<Uint8Array[]>([]); // the colors of the frame shown
export const adapter = signal<Adapter>(3);
export const playfieldBrightness = signal(1);
export const ambientBrightness = signal(1);

let loading: Promise<void> | null = null;
// the model and the app's state the clock paints, set while the studio shows
let view: { model: Model; state: State } | null = null;

export function ensureLoaded(model: Model): Promise<void> {
  loading ??= loadLights()
    .then((m) => {
      if (!m) {
        status.value = "missing";
        return;
      }
      if (!m.setUp(model.hw.configText)) {
        status.value = "failed";
        return;
      }
      adapter.value = m.adapterA() as Adapter;
      lights.value = m;
      status.value = "ready";
    })
    .catch(() => {
      status.value = "failed";
    });
  return loading;
}

export const setView = (v: { model: Model; state: State } | null) => {
  view = v;
};

// Runs the main loop for ms of simulated time and hands the drawing and the readout the colors. The
// drawing shows the perimeter LEDs the profile leaves dark in the color of their lit neighbor.
export function advance(m: LightsModule, ms: number): void {
  m.step(ms);
  nowMs.value = m.nowMs();
  cap.value = m.capBrightness();
  chains.value = readChains(m);
  if (view) {
    const { pf, hw } = view.model;
    view.state.glow.value = fillSkipped(drawingColors(pf, hw, chains.value), pf, hw, m.profile().perimeterStep);
  }
}

// A hot update of this module would leave the studio's clock running on the old signals, so the page
// reloads.
if (import.meta.hot) import.meta.hot.accept(() => location.reload());
