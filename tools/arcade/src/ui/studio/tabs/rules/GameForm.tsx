// A file of the game as a form, the second view of the same text. game.yml shows the section the tree
// picked: the game's numbers with the rule card, a shot, the variables, the settings or the options
// with the goal and the list of high scores. A mode's file
// shows its keys and its handlers, each event with its actions, and + action picks a sound, a shot to
// light, a mode to start or an event to raise from lists. Every field writes into the text at once.
import { Combo, namesFor } from "./Combo";
import { useEffect, useRef, useState } from "preact/hooks";
import { convertMedia } from "../../../../media/media";
import { assetUrl, putAsset } from "../../files/game-assets";
import { cardLines } from "./CardView";
import { eventsOf } from "./names";
import { names, openEntry, openFile } from "./rules-state";
import { machineShots } from "./shot-parts";
import { shotsOf } from "./ShotsView";
import { filesIn, setFile, workspace } from "./workspace";
import { addAction, handlersOf, keysOf, setAction, setIn, valueOf, type EntryPath } from "./yaml-edit";

// the sections of game.yml the tree's Options opens
export const OPTION_SECTIONS = ["options", "goal", "high_scores"];

// machine-parts.h: the parts a game may need, by their names in needs
const PARTS: [string, string][] = [
  ["bells", "Bells"],
  ["targets", "Targets"],
  ["flipper_buttons", "Flipper buttons"],
  ["toggle_switch", "Toggle switch"],
];

// Gets whether a file has a form: game.yml and the modes.
export const hasForm = (path: string) => path === "game.yml" || /^modes\/[^/]+\.yml$/.test(path);

// the icon of an action, by its first word
export function iconOf(action: string): { cls: string; glyph: string } {
  const word = action.trim().split(/\s+/)[0] ?? "";
  if (/[+\-]?=/.test(action) && !/^(?:raise|start|stop)\b/.test(word)) return { cls: "score", glyph: "+" };
  if (word === "sound" || word === "music") return { cls: "sound", glyph: "♪" };
  if (/^(?:light|unlight|light_random|rove|lamp)$/.test(word)) return { cls: "light", glyph: "L" };
  if (word === "start" || word === "stop") return { cls: "mode", glyph: "▶" };
  if (word === "complete") return { cls: "mode", glyph: "■" };
  if (word === "raise") return { cls: "score", glyph: "!" };
  return { cls: "other", glyph: "·" };
}


// Gets the URL a sound of the open game plays from.
function soundUrl(file: string): string | null {
  const w = workspace.value;
  return w ? assetUrl(w, `audio/${file}`) : null;
}

const Field = ({ label, children }: { label: string; children: preact.ComponentChildren }) => (
  <>
    <label>{label}</label>
    {children}
  </>
);

// A text field that writes its value into the file once it changes.
// A field that writes its text into the file once Enter or leaving the field ends the typing. The
// app's onChange of a text field fires on every keystroke, which would rename a shot letter by letter.
// A new value from the file remounts the field.
function Input({ value, onSet, code, list, type, cls = "rules-in" }: { value: string; onSet: (v: string) => void; code?: boolean; list?: string; type?: string; cls?: string }) {
  return (
    <input
      key={value}
      class={`${cls}${code ? " code" : ""}`}
      defaultValue={value}
      list={list}
      type={type}
      onBlur={(e) => {
        const v = (e.target as HTMLInputElement).value;
        if (v !== value) onSet(v);
      }}
      onKeyDown={(e) => {
        if (e.key === "Enter") (e.target as HTMLInputElement).blur();
        if (e.key === "Escape") {
          (e.target as HTMLInputElement).value = value;
          (e.target as HTMLInputElement).blur();
        }
      }}
    />
  );
}

// Gets a number from a field, or its text where it holds none.
const numberOr = (v: string): number | string => (v.trim() !== "" && Number.isFinite(Number(v)) ? Number(v) : v);

function edit(path: string, at: EntryPath, value: unknown) {
  const text = workspace.value?.files[path];
  if (text !== undefined) setFile(path, setIn(text, at, value === "" ? undefined : value));
}

// The parts the game needs, which the game choice misses on a machine without them.
function Needs({ text }: { text: string }) {
  const value = valueOf(text, ["needs"]);
  const needs = Array.isArray(value) ? value.map(String) : [];
  const set = (part: string, on: boolean) => {
    const next = PARTS.map(([p]) => p).filter((p) => (p === part ? on : needs.includes(p)));
    edit("game.yml", ["needs"], next.length ? next : "");
  };
  return (
    <div class="rules-needs">
      {PARTS.map(([part, label]) => (
        <label key={part}>
          <input type="checkbox" data-needs={part} checked={needs.includes(part)} onChange={(e) => set(part, (e.target as HTMLInputElement).checked)} />
          {label}
        </label>
      ))}
    </div>
  );
}

function GameNumbers({ text }: { text: string }) {
  const lines = cardLines(text);
  const picked = openEntry.value[0] === "card" ? openEntry.value[1] : null;
  const modes = names.value.modes;
  return (
    <>
      <div class="rules-form">
        <Field label="Title">
          <Input value={String(valueOf(text, ["title"]) ?? "")} onSet={(v) => edit("game.yml", ["title"], v)} />
        </Field>
        <Field label="Players">
          <Input value={String(valueOf(text, ["players"]) ?? "")} onSet={(v) => edit("game.yml", ["players"], numberOr(v))} />
        </Field>
        <Field label="Balls">
          <Input value={String(valueOf(text, ["balls"]) ?? "")} onSet={(v) => edit("game.yml", ["balls"], numberOr(v))} />
        </Field>
        <Field label="Version">
          <Input code value={String(valueOf(text, ["version"]) ?? "")} onSet={(v) => edit("game.yml", ["version"], v)} />
        </Field>
        <Field label="Needs">
          <Needs text={text} />
        </Field>
      </div>
      <h4>Rule card</h4>
      {lines.map((l, i) => (
        <div key={i} class={`rules-handler${picked === i ? " selected" : ""}`} data-card-line={i + 1} onClick={() => (openEntry.value = ["card", i])}>
          <div class="rules-form">
            <Field label="Title">
              <Input value={l.title} onSet={(v) => edit("game.yml", ["card", i, "title"], v)} />
            </Field>
            <Field label="Text">
              <Input value={l.text} onSet={(v) => edit("game.yml", ["card", i, "text"], v)} />
            </Field>
            <Field label="Explore">
              <Combo value={l.explore ?? ""} options={modes} onSet={(v) => edit("game.yml", ["card", i, "explore"], v)} />
            </Field>
            <Field label="When">
              <Input code value={String(valueOf(text, ["card", i, "when"]) ?? "")} onSet={(v) => edit("game.yml", ["card", i, "when"], v)} />
            </Field>
          </div>
        </div>
      ))}
    </>
  );
}

function ShotForm({ text, name }: { text: string; name: string }) {
  // a machine shot shows its keys where game.yml overrides none
  const machine = machineShots().find((s) => s.name === name);
  const own = (valueOf(text, ["shots", name]) ?? {}) as Record<string, unknown>;
  const shot: Record<string, unknown> = { title: machine?.title, event: machine?.event, lamp: machine?.lamp ?? undefined, ...own };
  const groups = (valueOf(text, ["groups"]) ?? {}) as Record<string, unknown>;
  const inGroups = Object.entries(groups).filter(([, list]) => Array.isArray(list) && list.includes(name)).map(([g]) => g);
  const lamps = names.value.lamps;
  const rename = (to: string) => {
    if (!/^[A-Za-z_][A-Za-z0-9_]*$/.test(to) || to === name) return;
    const next = text.replace(new RegExp(`^(\\s*)${name}(\\s*:)`, "m"), `$1${to}$2`);
    setFile("game.yml", next);
    openFile("game.yml", ["shots", to]);
  };
  const setGroups = (v: string) => {
    let next = text;
    const want = v.split(/[,\s]+/).filter(Boolean);
    for (const g of new Set([...Object.keys(groups), ...want])) {
      const list = Array.isArray(groups[g]) ? (groups[g] as string[]).filter((s) => s !== name) : [];
      if (want.includes(g)) list.push(name);
      next = setIn(next, ["groups", g], list.length ? list : undefined);
    }
    setFile("game.yml", next);
  };
  return (
    <div class="rules-form">
      <Field label="Name">
        <Input code value={name} onSet={rename} />
      </Field>
      <Field label="Title">
        <Input value={String(shot.title ?? "")} onSet={(v) => edit("game.yml", ["shots", name, "title"], v)} />
      </Field>
      <Field label="Event">
        <Combo code value={String(shot.event ?? "")} options={eventsOf(names.value)} onSet={(v) => edit("game.yml", ["shots", name, "event"], v)} />
      </Field>
      <Field label="Lamp">
        <Combo code value={String(shot.lamp ?? "")} options={lamps} onSet={(v) => edit("game.yml", ["shots", name, "lamp"], v)} />
      </Field>
      <Field label="Group">
        <Combo multi value={inGroups.join(", ")} options={Object.keys(groups)} onSet={setGroups} />
      </Field>
    </div>
  );
}

function Variables({ text }: { text: string }) {
  const vars = keysOf(text, ["variables"]);
  const read = (v: string) => {
    const value = valueOf(text, ["variables", v]);
    return value && typeof value === "object" ? (value as Record<string, unknown>) : { value };
  };
  const add = () => {
    let i = 1;
    while (vars.includes(`value_${i}`)) i++;
    edit("game.yml", ["variables", `value_${i}`], 0);
  };
  return (
    <>
      <div class="rules-form three">
        <label>Name</label>
        <label>Start</label>
        <label>Scope</label>
        {vars.map((v) => {
          const o = read(v);
          const set = (key: string, value: unknown) => {
            const next = { ...o, [key]: value };
            if (next.scope === "player" || next.scope === "" || next.scope === undefined) delete next.scope;
            const keys = Object.keys(next);
            edit("game.yml", ["variables", v], keys.length === 1 && keys[0] === "value" ? next.value : next);
          };
          return [
            <span key={`${v}-n`} class="code">
              {v}
            </span>,
            <Input key={`${v}-v`} code value={String(o.value ?? 0)} onSet={(x) => set("value", numberOr(x))} />,
            <select key={`${v}-s`} class="rules-in" value={String(o.scope ?? "player")} onChange={(e) => set("scope", (e.target as HTMLSelectElement).value)}>
              {["player", "ball", "game", "machine"].map((s) => (
                <option key={s}>{s}</option>
              ))}
            </select>,
          ];
        })}
      </div>
      <button class="small" data-action="add-variable" onClick={add}>
        + Variable
      </button>
    </>
  );
}

// game-definition.h: the most settings a game offers, one page of the host
const SETTINGS_MAX = 8;

// the options of a setting written as the form shows them, such as "off, low, high"
const listText = (list: unknown) => (Array.isArray(list) ? list.map(String).join(", ") : "");
const listOf = (text: string) => text.split(",").map((s) => s.trim()).filter(Boolean);

// A setting: its label and default, a range of whole numbers or a list of options, and whether its
// values share one list of high scores.
function SettingForm({ text, name }: { text: string; name: string }) {
  const at = ["settings", name];
  const s = (valueOf(text, at) ?? {}) as Record<string, unknown>;
  const options = Array.isArray(s.options) ? s.options.map(String) : null;
  // A setting changes kind as a whole, so its default stands among what the new kind offers.
  const setKind = (kind: string) => {
    const keep = { label: s.label, ...(s.scores === undefined ? {} : { scores: s.scores }) };
    edit("game.yml", at, kind === "options" ? { ...keep, default: "a", options: ["a", "b"] } : { ...keep, default: 1, min: 1, max: 5 });
  };
  const setOptions = (v: string) => {
    const list = listOf(v);
    if (list.length === 0) return;
    let next = setIn(text, [...at, "options"], list);
    if (!list.includes(String(s.default))) next = setIn(next, [...at, "default"], list[0]);
    setFile("game.yml", next);
  };
  return (
    <div class="rules-handler" data-setting={name}>
      <div class="rules-choicehead">
        <span class="code">{name}</span>
        <span class="grow" />
        <button class="rules-link" data-action="remove-setting" onClick={() => edit("game.yml", at, undefined)}>
          remove
        </button>
      </div>
      <div class="rules-form">
        <Field label="Label">
          <Input value={String(s.label ?? "")} onSet={(v) => edit("game.yml", [...at, "label"], v)} />
        </Field>
        <Field label="Values">
          <select class="rules-in" data-field="kind" value={options ? "options" : "range"} onChange={(e) => setKind((e.target as HTMLSelectElement).value)}>
            <option value="range">a range</option>
            <option value="options">options</option>
          </select>
        </Field>
        {options ? (
          <>
            <Field label="Options">
              <Input code value={listText(s.options)} onSet={setOptions} />
            </Field>
            <Field label="Default">
              <select class="rules-in" data-field="default" value={String(s.default ?? "")} onChange={(e) => edit("game.yml", [...at, "default"], (e.target as HTMLSelectElement).value)}>
                {options.map((o) => (
                  <option key={o}>{o}</option>
                ))}
              </select>
            </Field>
          </>
        ) : (
          <>
            <Field label="Min">
              <Input code value={String(s.min ?? "")} onSet={(v) => edit("game.yml", [...at, "min"], numberOr(v))} />
            </Field>
            <Field label="Max">
              <Input code value={String(s.max ?? "")} onSet={(v) => edit("game.yml", [...at, "max"], numberOr(v))} />
            </Field>
            <Field label="Default">
              <Input code value={String(s.default ?? "")} onSet={(v) => edit("game.yml", [...at, "default"], numberOr(v))} />
            </Field>
          </>
        )}
        <Field label="Scores">
          <label class="rules-check">
            <input type="checkbox" data-field="shared" checked={s.scores === "shared"} onChange={(e) => edit("game.yml", [...at, "scores"], (e.target as HTMLInputElement).checked ? "shared" : undefined)} />
            shared by its values
          </label>
        </Field>
      </div>
    </div>
  );
}

function Settings({ text }: { text: string }) {
  const settings = keysOf(text, ["settings"]);
  const add = () => {
    const key = freeKey(settings, "setting");
    edit("game.yml", ["settings", key], { label: key.toUpperCase().replace("_", " "), default: 1, min: 1, max: 5 });
  };
  return (
    <>
      {settings.map((s) => (
        <SettingForm key={s} text={text} name={s} />
      ))}
      <button class="small" data-action="add-setting" disabled={settings.length >= SETTINGS_MAX} onClick={add}>
        + Setting
      </button>
    </>
  );
}

// game-keys.h: the lists of high scores a game or a choice names, and the most options and choices
const SCORE_LISTS = ["score", "time", "none"];
const OPTIONS_MAX = 3;
const CHOICES_MAX = 4;

// The variables a choice sets, written as the form shows them, such as "points = 20, bonus = 3". The
// balls under set have a field of their own in the form, so the text leaves them out.
const BALLS = "balls";
const setText = (set: unknown) =>
  set && typeof set === "object"
    ? Object.entries(set as Record<string, unknown>)
        .filter(([k]) => k !== BALLS)
        .map(([k, v]) => `${k} = ${String(v)}`)
        .join(", ")
    : "";
function setOf(text: string, balls: unknown): Record<string, number | string> | undefined {
  const out: Record<string, number | string> = balls === undefined ? {} : { [BALLS]: balls as number | string };
  for (const part of text.split(",")) {
    const m = /^\s*([A-Za-z_]\w*)\s*[=:]\s*(.+?)\s*$/.exec(part);
    if (m) out[m[1]!] = numberOr(m[2]!);
  }
  return Object.keys(out).length ? out : undefined;
}

// The goal at a place of game.yml: the top one or a choice's. A goal left with no key is removed.
function GoalFields({ text, at }: { text: string; at: EntryPath }) {
  const goal = (valueOf(text, at) ?? {}) as Record<string, unknown>;
  const set = (key: string, value: unknown) => {
    const left = Object.keys(goal).filter((k) => k !== key && goal[k] !== undefined);
    edit("game.yml", left.length || (value !== undefined && value !== "") ? [...at, key] : at, value);
  };
  return (
    <>
      <Field label="Reach">
        <Input code value={String(goal.reach ?? "")} onSet={(v) => set("reach", v)} />
      </Field>
      <Field label="Within">
        <Input code value={String(goal.within ?? "")} onSet={(v) => set("within", v)} />
      </Field>
      <Field label="Clock">
        <label class="rules-check">
          <input type="checkbox" data-field="pause" checked={goal.pause === "drain"} onChange={(e) => set("pause", (e.target as HTMLInputElement).checked ? "drain" : undefined)} />
          stops from a drain
        </label>
      </Field>
    </>
  );
}

// a select of the lists of high scores, with an empty entry where a choice takes the game's
function ScoresSelect({ value, at, inherit }: { value: unknown; at: EntryPath; inherit: boolean }) {
  return (
    <select class="rules-in" data-field="high_scores" value={value === undefined ? "" : String(value)} onChange={(e) => edit("game.yml", at, (e.target as HTMLSelectElement).value)}>
      {inherit && <option value="">the game's</option>}
      {SCORE_LISTS.map((s) => (
        <option key={s}>{s}</option>
      ))}
    </select>
  );
}

// a free name for a new entry of a map, such as option_2
function freeKey(taken: string[], stem: string): string {
  let i = 1;
  while (taken.includes(`${stem}_${i}`)) i++;
  return `${stem}_${i}`;
}

function ChoiceForm({ text, option, name }: { text: string; option: string; name: string }) {
  const at = ["options", option, "choices", name];
  const c = (valueOf(text, at) ?? {}) as Record<string, unknown>;
  const choices = keysOf(text, ["options", option, "choices"]);
  const set = (c.set && typeof c.set === "object" ? c.set : {}) as Record<string, unknown>;
  // balls and the variables share set, which is removed once it holds nothing
  const setBalls = (v: string) => {
    const left = Object.keys(set).filter((k) => k !== BALLS);
    edit("game.yml", left.length || v.trim() !== "" ? [...at, "set", BALLS] : [...at, "set"], v.trim() === "" ? undefined : numberOr(v));
  };
  return (
    <div class="rules-choice" data-choice={name}>
      <div class="rules-choicehead">
        <span class="code">{name}</span>
        <span class="grow" />
        <button class="rules-link" data-action="remove-choice" disabled={choices.length <= 2} onClick={() => edit("game.yml", at, undefined)}>
          remove
        </button>
      </div>
      <div class="rules-form">
        <Field label="Label">
          <Input value={String(c.label ?? "")} onSet={(v) => edit("game.yml", [...at, "label"], v)} />
        </Field>
        <Field label="About">
          <Input value={String(c.about ?? "")} onSet={(v) => edit("game.yml", [...at, "about"], v)} />
        </Field>
        <Field label="Balls">
          <Input code value={String(set[BALLS] ?? "")} onSet={setBalls} />
        </Field>
        <Field label="High scores">
          <ScoresSelect value={c.high_scores} at={[...at, "high_scores"]} inherit />
        </Field>
        <Field label="Set">
          <Input code value={setText(c.set)} onSet={(v) => edit("game.yml", [...at, "set"], setOf(v, set[BALLS]))} />
        </Field>
        <GoalFields text={text} at={[...at, "goal"]} />
      </div>
    </div>
  );
}

function OptionForm({ text, name, picked }: { text: string; name: string; picked: boolean }) {
  const at = ["options", name];
  const o = (valueOf(text, at) ?? {}) as Record<string, unknown>;
  const choices = keysOf(text, [...at, "choices"]);
  const addChoice = () => {
    const key = freeKey(choices, "choice");
    edit("game.yml", [...at, "choices", key], { label: key.toUpperCase().replace("_", " ") });
  };
  return (
    <div class={`rules-handler${picked ? " selected" : ""}`} data-option={name} onClick={() => !picked && (openEntry.value = ["options", name])}>
      <div class="rules-choicehead">
        <span class="code">{name}</span>
        <span class="grow" />
        <button class="rules-link" data-action="remove-option" onClick={() => edit("game.yml", at, undefined)}>
          remove
        </button>
      </div>
      <div class="rules-form">
        <Field label="Label">
          <Input value={String(o.label ?? "")} onSet={(v) => edit("game.yml", [...at, "label"], v)} />
        </Field>
        <Field label="Default">
          <select class="rules-in" data-field="default" value={String(o.default ?? choices[0] ?? "")} onChange={(e) => {
            const v = (e.target as HTMLSelectElement).value;
            edit("game.yml", [...at, "default"], v === choices[0] ? undefined : v);
          }}>
            {choices.map((c) => (
              <option key={c}>{c}</option>
            ))}
          </select>
        </Field>
        <Field label="Scores">
          <label class="rules-check">
            <input type="checkbox" data-field="shared" checked={o.scores === "shared"} onChange={(e) => edit("game.yml", [...at, "scores"], (e.target as HTMLInputElement).checked ? "shared" : undefined)} />
            shared by its choices
          </label>
        </Field>
      </div>
      {choices.map((c) => (
        <ChoiceForm key={c} text={text} option={name} name={c} />
      ))}
      <button class="small" data-action="add-choice" disabled={choices.length >= CHOICES_MAX} onClick={addChoice}>
        + Choice
      </button>
    </div>
  );
}

// The options of game.yml with the game's goal and its list of high scores.
function Options({ text }: { text: string }) {
  const options = keysOf(text, ["options"]);
  const entry = openEntry.value;
  const add = () => {
    const key = freeKey(options, "option");
    edit("game.yml", ["options", key], { label: key.toUpperCase().replace("_", " "), choices: { a: { label: "A" }, b: { label: "B" } } });
    openEntry.value = ["options", key];
  };
  return (
    <>
      <div class="rules-form">
        <Field label="High scores">
          <ScoresSelect value={valueOf(text, ["high_scores"]) ?? "score"} at={["high_scores"]} inherit={false} />
        </Field>
      </div>
      <h4>Goal</h4>
      <div class="rules-form" data-goal>
        <GoalFields text={text} at={["goal"]} />
      </div>
      <h4>Options</h4>
      {options.map((o) => (
        <OptionForm key={o} text={text} name={o} picked={entry[0] === "options" && entry[1] === o} />
      ))}
      <button class="small" data-action="add-option" disabled={options.length >= OPTIONS_MAX} onClick={add}>
        + Option
      </button>
    </>
  );
}

type Pick = "variable" | "sound" | "light" | "mode" | "raise" | "complete";
const PICKS: { key: Pick; label: string; action: string }[] = [
  { key: "variable", label: "Variable", action: "score += 1000" },
  { key: "sound", label: "Sound", action: "sound " },
  { key: "light", label: "Light", action: "light " },
  { key: "mode", label: "Mode", action: "start " },
  { key: "raise", label: "Raise", action: "raise " },
  { key: "complete", label: "Complete", action: "complete" },
];

// The menu of + action: the kinds of action, and for a kind with a list the names to pick from.
function ActionMenu({ path, event, onClose }: { path: string; event: string; onClose: () => void }) {
  const [kind, setKind] = useState<Pick | null>(null);
  const [filter, setFilter] = useState("");
  const box = useRef<HTMLDivElement>(null);
  const file = useRef<HTMLInputElement>(null);
  useEffect(() => {
    const close = (e: PointerEvent) => !box.current?.contains(e.target as Node) && onClose();
    document.addEventListener("pointerdown", close);
    return () => document.removeEventListener("pointerdown", close);
  }, [onClose]);
  const add = (action: string) => {
    const text = workspace.value?.files[path];
    if (text !== undefined) setFile(path, addAction(text, event, action));
    onClose();
  };
  const n = names.value;
  const w = workspace.value!;
  const lists: Partial<Record<Pick, string[]>> = {
    variable: n.variables,
    sound: filesIn(w, "audio"),
    light: [...n.shots, ...n.shotGroups],
    mode: n.modes,
    raise: n.raised.length ? n.raised : [`${path.replace(/^modes\/|\.yml$/g, "")}_done`],
  };
  const pick = (k: Pick) => {
    if (!lists[k]) add(PICKS.find((p) => p.key === k)!.action);
    else {
      setKind(k);
      setFilter("");
    }
  };
  const actionOf = (k: Pick, name: string) =>
    k === "variable" ? `${name} += 1000` : k === "sound" ? `sound ${name}` : k === "light" ? `light ${name} amber` : k === "mode" ? `start ${name}` : `raise ${name}`;
  // A sound in another format than the machine's is turned into its WAV first.
  const importWav = async (f: File) => {
    const made = await convertMedia(f).catch(() => []);
    const wav = made.find((m) => m.path.startsWith("audio/"));
    if (!wav) return;
    await putAsset(wav.path, wav.bytes);
    add(`sound ${wav.path.slice("audio/".length)}`);
  };
  return (
    <div class="rules-menus" ref={box}>
      <div class="rules-pop" data-menu="action">
        {PICKS.map((p) => {
          const icon = iconOf(p.action);
          return (
            <button key={p.key} class={`rules-item${kind === p.key ? " on" : ""}`} data-pick={p.key} onClick={() => pick(p.key)}>
              <span class={`rules-ic ${p.key === "raise" ? "score" : icon.cls}`}>{p.key === "raise" ? "!" : p.key === "variable" ? "+" : icon.glyph}</span>
              {p.label}
            </button>
          );
        })}
      </div>
      {kind && (
        <div class="rules-pop rules-pick" data-menu={kind}>
          <input class="rules-in code" data-filter value={filter} autoFocus onInput={(e) => setFilter((e.target as HTMLInputElement).value)} />
          <div class="rules-pick-list">
          {namesFor(lists[kind]!, filter.trim()).map((name) => {
            const url = kind === "sound" ? soundUrl(name) : null;
            return (
              <div key={name} class="rules-item-row">
                <button class="rules-item code" data-name={name} onClick={() => add(actionOf(kind, name))}>
                  {name}
                </button>
                {url && (
                  <button class="rules-play" title={name} onClick={() => void new Audio(url).play()}>
                    ▶
                  </button>
                )}
              </div>
            );
          })}
          </div>
          {kind === "sound" && (
            <>
              <div class="rules-sep" />
              <button class="rules-item" onClick={() => file.current?.click()}>
                Import WAV…
              </button>
              <input
                ref={file}
                type="file"
                accept="audio/*,.wav,.mp3,.ogg,.flac,.m4a"
                hidden
                onChange={(e) => {
                  const f = (e.target as HTMLInputElement).files?.[0];
                  if (f) void importWav(f);
                }}
              />
            </>
          )}
        </div>
      )}
    </div>
  );
}

function ModeForm({ path, text }: { path: string; text: string }) {
  const [adding, setAdding] = useState<string | null>(null);
  const [newEvent, setNewEvent] = useState("");
  const handlers = handlersOf(text);
  const picked = openEntry.value[0] === "on" ? openEntry.value[1] : null;
  const list = (v: unknown) => (Array.isArray(v) ? v.map(String) : typeof v === "string" ? [v] : []);
  const n = names.value;
  return (
    <>
      <div class="rules-form">
        <Field label="Priority">
          <Input code value={String(valueOf(text, ["priority"]) ?? "")} onSet={(v) => edit(path, ["priority"], numberOr(v))} />
        </Field>
        <Field label="Title">
          <Input value={String(valueOf(text, ["title"]) ?? "")} onSet={(v) => edit(path, ["title"], v)} />
        </Field>
        <Field label="Start on">
          <Combo multi code value={list(valueOf(text, ["start_on"])).join(", ")} options={eventsOf(n)} onSet={(v) => edit(path, ["start_on"], v.split(/\s*,\s*/).filter(Boolean))} />
        </Field>
        <Field label="Timeout">
          <Input code value={String(valueOf(text, ["timeout"]) ?? "")} onSet={(v) => edit(path, ["timeout"], v)} />
        </Field>
        <Field label="Slide">
          <Combo code value={String(valueOf(text, ["slide"]) ?? "")} options={n.slides} onSet={(v) => edit(path, ["slide"], v)} />
        </Field>
        <Field label="Lights">
          <Combo code value={String(valueOf(text, ["lights"]) ?? "")} options={n.lights} onSet={(v) => edit(path, ["lights"], v)} />
        </Field>
      </div>
      <h4>Handlers</h4>
      {handlers.map((h) => (
        <div key={h.event} class={`rules-handler${picked === h.event ? " selected" : ""}`} data-handler={h.event} onClick={() => (openEntry.value = ["on", h.event])}>
          <div class="when">
            <span class="kw">WHEN</span>
            <span class="rules-ev">{h.event}</span>
            {h.after && <span class="kw">AFTER {h.after}</span>}
          </div>
          <div class="do">
            {h.actions.map((a, i) => {
              const icon = iconOf(a);
              return (
                <div key={`${i}-${a}`} class="act">
                  <span class={`rules-ic ${icon.cls}`}>{icon.glyph}</span>
                  <Input cls="rules-act" code value={a} onSet={(v) => setFile(path, setAction(workspace.value!.files[path]!, h.event, i, v.trim() || undefined))} />
                </div>
              );
            })}
            {picked === h.event && (
              <div class="rules-add">
                <button class="rules-link" data-action="add-action" onClick={() => setAdding(adding === h.event ? null : h.event)}>
                  + action
                </button>
                {adding === h.event && <ActionMenu path={path} event={h.event} onClose={() => setAdding(null)} />}
              </div>
            )}
          </div>
        </div>
      ))}
      <div class="rules-newhandler">
        <Combo code value={newEvent} options={eventsOf(n)} onSet={setNewEvent} />
        <button
          class="small"
          data-action="add-handler"
          disabled={!newEvent.trim()}
          onClick={() => {
            setFile(path, addAction(text, newEvent.trim(), "score += 1000"));
            openEntry.value = ["on", newEvent.trim()];
            setNewEvent("");
          }}
        >
          + Handler
        </button>
      </div>
    </>
  );
}

export function GameForm({ path }: { path: string }) {
  const text = workspace.value?.files[path] ?? "";
  const entry = openEntry.value;
  if (path !== "game.yml") return <div class="rules-formview">{<ModeForm path={path} text={text} />}</div>;
  return (
    <div class="rules-formview">
      {entry[0] === "shots" && typeof entry[1] === "string" ? (
        <ShotForm text={text} name={entry[1]} />
      ) : entry[0] === "shots" ? (
        <div class="rules-list">
          {shotsOf(workspace.value?.files ?? {}).map(({ name: s }) => (
            <button key={s} class="rules-row" onClick={() => openFile("game.yml", ["shots", s])}>
              {s}
            </button>
          ))}
        </div>
      ) : entry[0] === "variables" ? (
        <Variables text={text} />
      ) : entry[0] === "settings" ? (
        <Settings text={text} />
      ) : OPTION_SECTIONS.includes(String(entry[0])) ? (
        <Options text={text} />
      ) : (
        <GameNumbers text={text} />
      )}
    </div>
  );
}
