// A file of the game as a form, the second view of the same text. game.yml shows the section the tree
// picked: the game's numbers with the rule card, a shot, the variables or the settings. A mode's file
// shows its keys and its handlers, each event with its actions, and + action picks a sound, a shot to
// light, a mode to start or an event to raise from lists. Every field writes into the text at once.
import { useEffect, useRef, useState } from "preact/hooks";
import { convertMedia } from "../../../../media/media";
import { assetUrl, putAsset } from "../../files/game-assets";
import { cardLines } from "./CardView";
import { eventsOf } from "./names";
import { names, openEntry, openFile } from "./rules-state";
import { filesIn, setFile, workspace } from "./workspace";
import { addAction, handlersOf, keysOf, setAction, setIn, valueOf, type EntryPath } from "./yaml-edit";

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

function EventList() {
  return (
    <datalist id="rules-events">
      {eventsOf(names.value).map((e) => (
        <option key={e} value={e} />
      ))}
    </datalist>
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
              <select class="rules-in" value={l.explore ?? ""} onChange={(e) => edit("game.yml", ["card", i, "explore"], (e.target as HTMLSelectElement).value)}>
                <option value="" />
                {modes.map((m) => (
                  <option key={m} value={m}>
                    {m}
                  </option>
                ))}
              </select>
            </Field>
          </div>
        </div>
      ))}
    </>
  );
}

function ShotForm({ text, name }: { text: string; name: string }) {
  const shot = (valueOf(text, ["shots", name]) ?? {}) as Record<string, unknown>;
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
        <Input code list="rules-events" value={String(shot.event ?? "")} onSet={(v) => edit("game.yml", ["shots", name, "event"], v)} />
      </Field>
      <Field label="Lamp">
        <select class="rules-in code" value={String(shot.lamp ?? "")} onChange={(e) => edit("game.yml", ["shots", name, "lamp"], (e.target as HTMLSelectElement).value)}>
          <option value="" />
          {lamps.map((l) => (
            <option key={l} value={l}>
              {l}
            </option>
          ))}
        </select>
      </Field>
      <Field label="Group">
        <Input value={inGroups.join(", ")} onSet={setGroups} />
      </Field>
      <EventList />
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

function Settings({ text }: { text: string }) {
  const settings = keysOf(text, ["settings"]);
  return (
    <div class="rules-form three">
      <label>Name</label>
      <label>Label</label>
      <label>Default</label>
      {settings.map((s) => {
        const o = (valueOf(text, ["settings", s]) ?? {}) as Record<string, unknown>;
        return [
          <span key={`${s}-n`} class="code">
            {s}
          </span>,
          <Input key={`${s}-l`} value={String(o.label ?? "")} onSet={(v) => edit("game.yml", ["settings", s, "label"], v)} />,
          <Input key={`${s}-d`} code value={String(o.default ?? "")} onSet={(v) => edit("game.yml", ["settings", s, "default"], numberOr(v))} />,
        ];
      })}
    </div>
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
    else setKind(k);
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
        <div class="rules-pop" data-menu={kind}>
          {lists[kind]!.map((name) => {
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
          <Input code list="rules-events" value={list(valueOf(text, ["start_on"])).join(", ")} onSet={(v) => edit(path, ["start_on"], v.split(/\s*,\s*/).filter(Boolean))} />
        </Field>
        <Field label="Timeout">
          <Input code value={String(valueOf(text, ["timeout"]) ?? "")} onSet={(v) => edit(path, ["timeout"], v)} />
        </Field>
        <Field label="Slide">
          <select class="rules-in code" value={String(valueOf(text, ["slide"]) ?? "")} onChange={(e) => edit(path, ["slide"], (e.target as HTMLSelectElement).value)}>
            <option value="" />
            {n.slides.map((s) => (
              <option key={s}>{s}</option>
            ))}
          </select>
        </Field>
        <Field label="Lights">
          <select class="rules-in code" value={String(valueOf(text, ["lights"]) ?? "")} onChange={(e) => edit(path, ["lights"], (e.target as HTMLSelectElement).value)}>
            <option value="" />
            {n.lights.map((s) => (
              <option key={s}>{s}</option>
            ))}
          </select>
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
        <input class="rules-in code" list="rules-events" value={newEvent} onInput={(e) => setNewEvent((e.target as HTMLInputElement).value)} />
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
      <EventList />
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
          {keysOf(text, ["shots"]).map((s) => (
            <button key={s} class="rules-row" onClick={() => openFile("game.yml", ["shots", s])}>
              {s}
            </button>
          ))}
        </div>
      ) : entry[0] === "variables" ? (
        <Variables text={text} />
      ) : entry[0] === "settings" ? (
        <Settings text={text} />
      ) : (
        <GameNumbers text={text} />
      )}
    </div>
  );
}
