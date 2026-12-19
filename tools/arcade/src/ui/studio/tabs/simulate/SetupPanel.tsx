// The setup Simulate starts the picked game in: a choice for each of its options and a value for
// each of its settings, which go into the game's settings file on the simulated card before the
// host starts it. A change counts from the next start of the game.
import { defaultSetup } from "../../../../sim/setups";
import type { State } from "../../../../state";
import { checked } from "../rules/check";
import { pickSetup, setups } from "./simulate-state";

export function SetupPanel({ state }: { state: State }) {
  const game = state.game.value;
  const rules = checked.value?.rules;
  if (!game || !rules || (rules.options.length === 0 && rules.settings.length === 0)) return null;
  const setup = setups.value.get(game.key) ?? defaultSetup(rules);
  const set = (part: "options" | "settings", name: string, value: string | number) =>
    pickSetup(game.key, { ...setup, [part]: { ...setup[part], [name]: value } });
  return (
    <section class="card simulate-setup">
      <h2>Setup</h2>
      <dl class="simulate-readout">
        {rules.options.map((o) => [
          <dt key={`${o.name}-l`}>{o.label}</dt>,
          <dd key={`${o.name}-v`}>
            <select class="simulate-pick" data-option={o.name} value={setup.options[o.name]} onChange={(e) => set("options", o.name, (e.target as HTMLSelectElement).value)}>
              {o.choices.map((c) => (
                <option key={c.name} value={c.name}>
                  {c.label}
                </option>
              ))}
            </select>
          </dd>,
        ])}
        {rules.settings.map((s) => {
          const values: (string | number)[] = s.options.length ? s.options : Array.from({ length: s.max - s.min + 1 }, (_, i) => s.min + i);
          return [
            <dt key={`${s.name}-l`}>{s.label}</dt>,
            <dd key={`${s.name}-v`}>
              <select
                class="simulate-pick"
                data-setting={s.name}
                value={String(setup.settings[s.name])}
                onChange={(e) => {
                  const v = (e.target as HTMLSelectElement).value;
                  set("settings", s.name, s.options.length ? v : Number(v));
                }}
              >
                {values.map((v) => (
                  <option key={v} value={String(v)}>
                    {v}
                  </option>
                ))}
              </select>
            </dd>,
          ];
        })}
      </dl>
    </section>
  );
}
