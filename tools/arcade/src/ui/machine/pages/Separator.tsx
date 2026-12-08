// The Machine view's Separator page: the servo drawn from its CAD model with its horn level at the
// start and turned up toward the end, a card for each setting with its steps, and the moves to
// either end.
import { Card, Press, StationFrame, Stepper } from "../station/Frame";
import { hornDegrees, ServoDrawing } from "../station/ServoDrawing";
import { live, num, press, text, value } from "../station/session";

// the settings in the station's order, named as the firmware names them, with their units
const SETTINGS = [
  { name: "Start", unit: "°" },
  { name: "End", unit: "°" },
  { name: "Speed", unit: "°/s" },
];

export default function Separator() {
  const on = live("separator");
  const position = text("position");
  const atEnd = on && position ? position.includes("end") : null;
  const start = value("value.0");
  const end = value("value.1");
  return (
    <StationFrame device="separator" title="Separator">
      <Card title="Servo" class="station-servo-card">
        <ServoDrawing degrees={hornDegrees(atEnd, start, end)} spanDeg={start !== null && end !== null ? end - start : null} speedDegS={value("value.2")} />
        <span class="station-figure-value small" data-value="position">
          {position || "–"}
        </span>
        <div class="station-actions">
          <Press label="To start" onPress={() => press("go_start")} />
          <Press label="To end" onPress={() => press("go_end")} />
        </div>
      </Card>
      <Card title="Settings">
        <div class="station-settings">
          {SETTINGS.map((s, i) => (
            <div key={i} data-setting={i} class="station-setting">
              <span class="station-figure-label">{text(`name.${i}`) || s.name}</span>
              <Stepper value={value(`value.${i}`)} unit={s.unit} name={`value.${i}`} onMinus={() => press("minus", i)} onPlus={() => press("plus", i)} />
            </div>
          ))}
        </div>
        <div class="station-actions">
          <Press label="SAVE" onPress={() => press("save")} />
          {num("unsaved") ? <span class="station-unsaved">unsaved</span> : null}
        </div>
      </Card>
    </StationFrame>
  );
}
