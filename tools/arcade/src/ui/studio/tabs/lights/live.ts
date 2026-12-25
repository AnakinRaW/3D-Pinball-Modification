// The Lights tab's colors for the machine's live lights. The studio's lamps first start with the
// machine's config, so every lamp and strip lies on the LEDs it has there.
import { CONFIG_PATH } from "../../../../link/card-link";
import { otherChains } from "../../../../link/live-lights";
import { ADAPTERS, type Adapter } from "../../../../model/current";
import type { Model } from "../../../../state";
import { connection } from "../../../machine/connection";
import type { LiveSource } from "../../../machine/live-lights";
import { adapter, chains, lights } from "./lights-state";
import { restartWith } from "./restart";

// The machine's config, empty where the card does not give it.
const machineConfig = async (): Promise<string> => {
  try {
    return new TextDecoder().decode(await connection.peek()!.link.get(CONFIG_PATH)).replace(/\r\n?/g, "\n");
  } catch {
    return "";
  }
};

async function takeConfig(model: Model): Promise<void> {
  const text = await machineConfig();
  if (text && lights.peek() && text !== model.hw.configText.replace(/\r\n?/g, "\n")) await restartWith(model, text);
}

// Takes the adapter of the machine, whose cap the lighting driver holds the LEDs under.
function takeAdapter(capMa: number): void {
  const m = lights.peek();
  if (!m) return;
  const own = adapter.peek();
  const found = [own, ...ADAPTERS.filter((a) => a !== own)].find((a) => m.setAdapter(a) && m.profile().capMa === capMa) ?? own;
  m.setAdapter(found);
  adapter.value = found as Adapter;
}

export const liveSource = (model: Model): LiveSource => ({
  colors: () => chains.value,
  prepare: () => takeConfig(model),
  ready: takeAdapter,
  misfit: (leds) => {
    const other = otherChains(chains.peek(), leds);
    return other.length ? `The machine started with another config, LEDs on its chains: ${other.join(", ")}` : "";
  },
});
