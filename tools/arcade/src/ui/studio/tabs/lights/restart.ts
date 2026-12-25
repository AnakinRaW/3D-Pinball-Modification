// Starts the studio's lamps with another machine config and puts back what they showed.
import type { Model } from "../../../../state";
import { calibrating } from "./Calibration";
import { lights, restartLights } from "./lights-state";
import { movePlayground, showPlayground } from "./Playground";
import { openShow } from "./show-state";

export async function restartWith(model: Model, text: string): Promise<void> {
  const old = lights.peek();
  if (!(await restartLights(model, text))) return;
  if (old) movePlayground(old, lights.peek()!);
  // the Lights tab puts an open show and the calibration onto the new module
  if (openShow.peek() === null && !calibrating.peek()) showPlayground(lights.peek()!);
}
