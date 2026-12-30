// The Machine view's Solenoids page: the bumpers and the scoop on the playfield lighting as they pull,
// a card for every coil with its pull time, its pulls, its contact and its FIRE, and the buttons that
// fire the ticked coils together, fire the three bumpers, fire each coil in turn, arm the contacts and
// save.
import { lightOf } from "../../../link/test-lines";
import { SolenoidsCut } from "../station/device-cuts";
import { Bulb, Card, Press, StationFrame, Stepper } from "../station/Frame";
import { num, press, text, value } from "../station/session";

const COILS = [0, 1, 2, 3];

export default function Solenoids() {
  const armedLeft = num("arm_left");
  const ticked = COILS.filter((c) => num(`chosen.${c}`));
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
              <label>
                <input type="checkbox" checked={ticked.includes(c)} onClick={(e) => (e.preventDefault(), press("choose", c))} />
                {text(`name.${c}`) || `Bumper ${c + 1}`}
              </label>
              <Bulb light={text(`ball.${c}`)} />
            </header>
            <span class="station-figure-label">Pull time</span>
            <Stepper value={value(`pull.${c}`)} unit="ms" name={`pull.${c}`} onMinus={() => press("shorter", c)} onPlus={() => press("longer", c)} />
            <span class="station-figure-label">Pulls</span>
            <span class="station-figure-value" data-value={`hits.${c}`}>
              {value(`hits.${c}`) ?? "–"}
            </span>
            <Press class="station-fire" label="FIRE" onPress={() => press("fire_coil", c)} />
          </div>
        ))}
      </div>
      <Card title="All coils" wide>
        <div class="station-actions">
          <Press class="station-fire" label="FIRE TICKED" disabled={!ticked.length} onPress={() => press("fire")} />
          <Press class="station-fire" label="FIRE ALL BUMPERS" onPress={() => press("bumpers")} />
          <Press label="CYCLE" onPress={() => press("cycle")} />
          <Press class={armedLeft ? "station-armed" : undefined} label={armedLeft ? `DISARM (${armedLeft} s)` : "ARM"} onPress={() => press("arm")} />
          <Press label="SAVE" onPress={() => press("save")} />
          {num("unsaved") ? <span class="station-unsaved">unsaved</span> : null}
        </div>
      </Card>
    </StationFrame>
  );
}
