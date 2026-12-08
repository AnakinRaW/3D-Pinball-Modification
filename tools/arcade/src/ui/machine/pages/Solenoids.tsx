// The Machine view's Solenoids page: the bumpers and the scoop on the playfield lighting as they pull,
// a card for every coil with its pull time, its pulls, its contact and its FIRE, and the buttons that
// fire each in turn, arm the contacts and save.
import { lightOf } from "../../../link/test-lines";
import { SolenoidsCut } from "../station/device-cuts";
import { Bulb, Card, Press, StationFrame, Stepper } from "../station/Frame";
import { num, press, text, value } from "../station/session";

const COILS = [0, 1, 2, 3];

// The firmware acts on the chosen coil, so a coil's button chooses its coil first.
function onCoil(coil: number, action: string) {
  press("choose", coil);
  press(action);
}

export default function Solenoids() {
  const armedLeft = num("arm_left");
  return (
    <StationFrame device="solenoids" title="Solenoids">
      <Card title="Playfield" class="station-cut-card">
        <SolenoidsCut
          hits={COILS.map((c) => value(`hits.${c}`))}
          contacts={COILS.map((c) => lightOf(text(`ball.${c}`) || undefined) === "lit")}
          armed={armedLeft > 0}
        />
      </Card>
      <div class="station-coils">
        {COILS.map((c) => (
          <div key={c} data-coil={c} class={`station-coil${num(`chosen.${c}`) ? " chosen" : ""}`}>
            <header>
              <span>{text(`name.${c}`) || `Bumper ${c + 1}`}</span>
              <Bulb light={text(`ball.${c}`)} />
            </header>
            <span class="station-figure-label">Pull time</span>
            <Stepper value={value(`pull.${c}`)} unit="ms" name={`pull.${c}`} onMinus={() => onCoil(c, "minus")} onPlus={() => onCoil(c, "plus")} />
            <span class="station-figure-label">Pulls</span>
            <span class="station-figure-value" data-value={`hits.${c}`}>
              {value(`hits.${c}`) ?? "–"}
            </span>
            <Press class="station-fire" label="FIRE" onPress={() => onCoil(c, "fire")} />
          </div>
        ))}
      </div>
      <Card title="All coils" wide>
        <div class="station-actions">
          <Press label="CYCLE" onPress={() => press("cycle")} />
          <Press class={armedLeft ? "station-armed" : undefined} label={armedLeft ? `DISARM (${armedLeft} s)` : "ARM"} onPress={() => press("arm")} />
          <Press label="SAVE" onPress={() => press("save")} />
          {num("unsaved") ? <span class="station-unsaved">unsaved</span> : null}
        </div>
      </Card>
    </StationFrame>
  );
}
