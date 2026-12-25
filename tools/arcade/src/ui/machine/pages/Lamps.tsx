// The Lamps page: which lamp of the machine config takes which LEDs of which chain, and which LEDs of a
// strip lie hidden, on the drawing. It edits the text the page config.yml shows. Live lights the picked
// lamp alone or the open strip on the connected machine, before the config goes onto the card.
import { configProblems, loadConfig } from "../../../model/config";
import { useUndoKeys } from "../../studio/undo-keys";
import { config, problems, useConfigText } from "../config-text";
import { ConfigToolbar } from "../ConfigToolbar";
import { machineModel } from "../drawing";
import { LampProps } from "./Lamps/LampProps";
import { StripProps } from "./Lamps/StripProps";
import { WireDrawing } from "./Lamps/WireDrawing";
import { WireList } from "./Lamps/WireList";
import { isStrip, openList, redo, undo, wiring } from "./Lamps/wiring-state";

export default function Lamps() {
  useConfigText();
  useUndoKeys(undo, redo);
  const model = machineModel.value;
  const w = wiring.value;
  if (!model || !w) {
    const broken = problems.value.filter((p) => p.broken);
    return (
      <div class="lamps-page">
        <ConfigToolbar />
        <div class="lamps-none" data-testid="no-lamps">
          {config.value === "" ? "No config loaded" : broken.length ? broken.map((p) => <p key={p.text}>{`${p.line}:${p.column} ${p.text}`}</p>) : "The config holds no lamps"}
        </div>
      </div>
    );
  }
  const list = openList.value;
  const refused = configProblems(loadConfig(config.value));
  return (
    <div class="lamps-page" data-page="lamps">
      <ConfigToolbar refused={refused.length > 0} />
      <WireList model={model} w={w} problems={refused} />
      <WireDrawing model={model} w={w} />
      <aside class="side lamps-side">
        {isStrip(list) ? <StripProps key={list} w={w} strip={list} /> : <LampProps w={w} />}
      </aside>
    </div>
  );
}
