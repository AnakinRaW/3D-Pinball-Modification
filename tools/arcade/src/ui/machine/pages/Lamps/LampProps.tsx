// The Lamps page's right panel, the lamp picked.
import { SECTIONS } from "../../../../model/config";
import { lampOf, lit3a, putBefore, putInGroup, sectionOf, setCount, setGroup, setLeds, setLit3a, setShare, takeOff, type Wiring } from "../../../../model/lamp-wiring";
import { useChange } from "../../../use-change";
import { PastTheChain } from "./PastTheChain";
import { edit, LABELS, pickedLamp } from "./wiring-state";

const MAX_LEDS = 8; // more LEDs than any insert holds

// The section, the LEDs, the brightness and the groups of the picked lamp.
export function LampProps({ w }: { w: Wiring }) {
  const name = pickedLamp.value;
  const lamp = name ? lampOf(w, name) : undefined;
  const leds = useChange<HTMLInputElement>(`${name} ${lamp?.leds}`, (el) => {
    const next = el.value.split(/[\s,]+/).filter(Boolean).map(Number);
    if (name && next.length && next.every((n) => Number.isInteger(n) && n >= 0)) edit(setLeds(w, name, next));
    else el.value = lamp?.leds.join(", ") ?? "";
  });
  const share = useChange<HTMLInputElement>(`${name} ${w.shares[name ?? ""]}`, (el) => {
    const v = Number(el.value);
    if (name) edit(setShare(w, name, el.value === "" ? null : Math.min(1, Math.max(0, v / 100))));
  });
  if (!name) return null;
  const section = sectionOf(w, name);
  const count = lamp?.leds.length ?? 0;
  const lit = lit3a(w, name);
  return (
    <>
      <h3>{name}</h3>
      <div class="group" data-testid="wired-lamp">
        <div class="field">
          <span>Section</span>
          <div class="seg">
            {SECTIONS.map((s) => (
              <button key={s} class={s === section ? "on" : ""} data-section={s} onClick={() => s !== section && edit(putBefore(w, name, s, null))}>
                {LABELS[s]}
              </button>
            ))}
            <button class={section ? "" : "on"} data-section="" onClick={() => edit(takeOff(w, name))}>
              None
            </button>
          </div>
        </div>
        {lamp && (
          <>
            <label class="field">
              <span>Count</span>
              <input
                type="number"
                data-field="lamp-count"
                min={1}
                max={MAX_LEDS}
                value={count}
                onInput={(e) => {
                  const v = Number((e.target as HTMLInputElement).value);
                  if (Number.isInteger(v) && v >= 1 && v <= MAX_LEDS) edit(setCount(w, name, v));
                }}
              />
            </label>
            <label class="field">
              <span>LEDs</span>
              <input key={`${name} ${lamp.leds}`} ref={leds} type="text" data-field="lamp-leds" defaultValue={lamp.leds.join(", ")} />
            </label>
            <label class="field">
              <span>Per LED %</span>
              <input
                key={`${name} ${w.shares[name]}`}
                ref={share}
                type="number"
                data-field="lamp-share"
                min={0}
                max={100}
                defaultValue={name in w.shares ? String(Math.round(w.shares[name] * 100)) : ""}
                placeholder={String(Math.round(100 / count))}
              />
            </label>
            {count > 1 && (
              <div class="field">
                <span>Lit with 3 A</span>
                <div class="chips" data-testid="lit-3a">
                  {lamp.leds.map((led, k) => (
                    <button
                      key={led}
                      class={lit.includes(k) ? "chip on" : "chip"}
                      data-lit={led}
                      aria-pressed={lit.includes(k)}
                      disabled={lit.length === 1 && lit.includes(k)}
                      onClick={() => edit(setLit3a(w, name, lit.includes(k) ? lit.filter((x) => x !== k) : [...lit, k]))}
                    >
                      {led}
                    </button>
                  ))}
                </div>
              </div>
            )}
            <PastTheChain chain={w.chains[section!]!} last={Math.max(...lamp.leds)} />
          </>
        )}
      </div>
      <h3>Groups</h3>
      <div class="chips">
        {Object.entries(w.groups).map(([g, lamps]) => (
          <button
            key={g}
            class={lamps.includes(name) ? "chip on" : "chip"}
            data-group={g}
            aria-pressed={lamps.includes(name)}
            onClick={() => edit(lamps.includes(name) ? setGroup(w, g, lamps.filter((n) => n !== name)) : putInGroup(w, g, name, null))}
          >
            {g}
          </button>
        ))}
      </div>
    </>
  );
}
