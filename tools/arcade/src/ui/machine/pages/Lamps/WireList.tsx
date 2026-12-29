// The Lamps page's left panel: the strips and the sections with their chains, the named groups, and the
// lamps of the open section along its wire or of the open group in its order. A lamp dragged onto another one takes the place before it.
import { CHAINS, SECTIONS } from "../../../../model/config";
import { alongWire, configLampName, LED_GROUPS, lampOf, removeGroup, setChain, setGroup, type Wiring } from "../../../../model/lamp-wiring";
import type { Model } from "../../../../state";
import { useChange } from "../../../use-change";
import { LiveSwitch } from "../../LiveSwitch";
import type { LiveSource } from "../../live-lights";
import { canRedo, canUndo, COLORS, css, edit, isSection, isStrip, LABELS, ledsText, liveColors, openAs, openList, pick, pickedLamp, place, redo, undo, wireByClick } from "./wiring-state";

const LIVE: LiveSource = { colors: liveColors };

let dragged: string | null = null; // the lamp of the list being dragged

export function WireList({ model, w, problems }: { model: Model; w: Wiring; problems: string[] }) {
  const list = openList.value;
  const section = isSection(list) ? list : null;
  const members = section ? alongWire(w, section).map((l) => l.name) : (w.groups[list] ?? []);
  const loose = model.pf.lamps.map((l) => configLampName(l.id)).filter((n) => !lampOf(w, n));
  const addGroup = () => {
    let n = 1;
    while (`group_${n}` in w.groups) n++;
    edit(setGroup(w, `group_${n}`, []));
    openAs(`group_${n}`);
  };
  const name = useChange<HTMLInputElement>(list, (el) => {
    const to = el.value.trim();
    if (!/^[a-z0-9_]+$/.test(to) || to in w.groups) {
      el.value = list;
      return;
    }
    edit({ ...w, groups: Object.fromEntries(Object.entries(w.groups).map(([k, v]) => [k === list ? to : k, v])) });
    openAs(to);
  });

  return (
    <aside class="list lamps-list">
      <LiveSwitch source={LIVE} />
      <div class="actions">
        <button data-action="undo" disabled={!canUndo()} onClick={undo}>
          Undo
        </button>
        <button data-action="redo" disabled={!canRedo()} onClick={redo}>
          Redo
        </button>
      </div>
      {problems.length > 0 && (
        <ul class="errors" data-testid="wiring-problems">
          {problems.map((p) => (
            <li key={p}>{p}</li>
          ))}
        </ul>
      )}
      <h3>Chains</h3>
      <ul class="lamps-chains">
        {LED_GROUPS.filter((g) => g in w.chains).map((g) => (
          <li key={g}>
            <button class={g === list ? "active" : ""} data-list={g} onClick={() => openAs(g)}>
              <i style={{ background: css(COLORS[g]) }} />
              {LABELS[g]} <span class="muted">{w.counts[g]}</span>
            </button>
            <select data-chain={g} title="The chain" value={w.chains[g]} onChange={(e) => edit(setChain(w, g, (e.currentTarget as HTMLSelectElement).value))}>
              {CHAINS.map((c) => (
                <option key={c} value={c}>
                  {c}
                </option>
              ))}
            </select>
          </li>
        ))}
      </ul>
      <div class="lamps-head">
        <h3>Groups</h3>
        <button data-action="add-group" title="Add a group" onClick={addGroup}>
          +
        </button>
      </div>
      <div class="chips">
        {Object.keys(w.groups).map((g) => (
          <button key={g} class={g === list ? "chip on" : "chip"} data-list={g} onClick={() => openAs(g)}>
            {g}
          </button>
        ))}
      </div>
      {!isStrip(list) && (
        <>
          <div class="lamps-head">
            {section ? <h3>{LABELS[section]}</h3> : <input key={list} ref={name} class="lamps-group-name" data-field="group-name" defaultValue={list} />}
            {!section && (
              <button
                data-action="delete-group"
                title="Delete the group"
                onClick={() => {
                  edit(removeGroup(w, list));
                  openAs(SECTIONS[0]);
                }}
              >
                ×
              </button>
            )}
            <button data-action="wire" class={wireByClick.value ? "on" : ""} aria-pressed={wireByClick.value} onClick={() => (wireByClick.value = !wireByClick.value)}>
              Wire by click
            </button>
          </div>
          <ol class="lamps-wire">
            {members.map((n) => (
              <li
                key={n}
                draggable
                data-lamp={n}
                onDragStart={() => (dragged = n)}
                onDragOver={(e) => e.preventDefault()}
                onDrop={(e) => {
                  e.preventDefault();
                  if (dragged) place(dragged, n);
                  dragged = null;
                }}
              >
                <button class={n === pickedLamp.value ? "active" : ""} onClick={() => (pickedLamp.value = n)}>
                  <span class="muted">{section ? ledsText(lampOf(w, n)!.leds) : members.indexOf(n) + 1}</span> {n}
                </button>
                {!section && (
                  <button class="close" title="Take the lamp out of the group" onClick={() => edit(setGroup(w, list, members.filter((x) => x !== n)))}>
                    ×
                  </button>
                )}
              </li>
            ))}
          </ol>
        </>
      )}
      {loose.length > 0 && (
        <>
          <h3>Not wired</h3>
          <div class="chips" data-testid="not-wired">
            {loose.map((n) => (
              <button key={n} class={n === pickedLamp.value ? "chip on" : "chip"} data-lamp={n} onClick={() => pick(n)}>
                {n}
              </button>
            ))}
          </div>
        </>
      )}
    </aside>
  );
}
