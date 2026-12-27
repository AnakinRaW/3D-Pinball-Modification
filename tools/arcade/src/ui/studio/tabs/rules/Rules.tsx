// The Rules tab: the game as a tree on the left, its Flow, its events, its shots on the playfield, its
// rule card or its setups played on the stage, and the open file on the right as a form or as its YAML
// text. Every file opens as text at any time, and the form and the text edit the same file. The bar of
// the studio carries the check's count of mistakes and warnings and Save while the copy differs from
// the repository's.
import { EventsView } from "./EventsView";
import { FirmwareSide, FirmwareStage, FirmwareTree } from "./FirmwareRules";
import "./rules.css";
import { useEffect, useRef, useState } from "preact/hooks";
import type { Panel } from "../../tabs";
import { focus } from "../../state";
import { useUndoKeys } from "../../undo-keys";
import { counts, severityOf, shown, type Finding, type Severity } from "./check";
import { Mark } from "./Mark";
import { CardView } from "./CardView";
import { FlowView } from "./FlowView";
import { TraceScrubber } from "../trace/Trace";
import { GameForm, hasForm, OPTION_SECTIONS } from "./GameForm";
import { GameText } from "./GameText";
import { SetupsView } from "./SetupsView";
import { ShotsView, shotsOf } from "./ShotsView";
import { freeModeName, RECIPES, recipeFiles, type Recipe } from "./recipes";
import { addingShot, fileView, openAt, openEntry, openFile, openPath, stageView, type StageView } from "./rules-state";
import { changedPaths, modePaths, redo, saveWorkspace, setFile, undo, workspace, writeFailed } from "./workspace";
import { keysOf, valueOf } from "./yaml-edit";

// Gets the section of game.yml a line stands in: the top-level key above it.
export function sectionOfLine(text: string, line: number): string | null {
  const lines = text.split("\n");
  for (let i = Math.min(line, lines.length) - 1; i >= 0; i--) {
    const key = /^([A-Za-z_][\w]*)\s*:/.exec(lines[i]!)?.[1];
    if (key) return key;
  }
  return null;
}

// the mode's priority as its file gives it, and B for the bonus
export function modePill(text: string): string {
  if (valueOf(text, ["kind"]) === "bonus") return "B";
  const p = valueOf(text, ["priority"]);
  return typeof p === "number" ? String(p) : "?";
}

function ModeMenu({ onClose }: { onClose: () => void }) {
  const add = (recipe: Recipe | null) => {
    const w = workspace.value;
    if (!w) return;
    const name = freeModeName(recipe?.key ?? "mode", w.files);
    const path = `modes/${name}.yml`;
    for (const [p, text] of Object.entries(recipeFiles(recipe, name, w.files))) setFile(p, text);
    openFile(path);
    fileView.value = "text";
    focus.value = name;
    onClose();
  };
  return (
    <div class="rules-pop" data-menu="mode">
      <button class="rules-item" onClick={() => add(null)}>
        Empty
      </button>
      <div class="rules-sep" />
      {RECIPES.map((r) => (
        <button key={r.key} class="rules-item" data-recipe={r.key} onClick={() => add(r)}>
          {r.label}
        </button>
      ))}
    </div>
  );
}

export function RulesTree() {
  useUndoKeys(
    () => undo(),
    () => redo(),
  );
  const [menu, setMenu] = useState(false);
  const menuRef = useRef<HTMLDivElement>(null);
  useEffect(() => {
    if (!menu) return;
    const close = (e: PointerEvent) => !menuRef.current?.contains(e.target as Node) && setMenu(false);
    document.addEventListener("pointerdown", close);
    return () => document.removeEventListener("pointerdown", close);
  }, [menu]);
  const w = workspace.value;
  if (!w) return <FirmwareTree />;
  const problems = shown.value;
  const game = w.files["game.yml"] ?? "";
  const path = openPath.value;
  const entry = openEntry.value;
  // game.yml's problems by the section each stands in
  const sections = new Map<string, Finding[]>();
  for (const p of problems.filter((p) => p.file === "game.yml")) {
    const s = sectionOfLine(game, p.line) ?? "card";
    sections.set(s, [...(sections.get(s) ?? []), p]);
  }
  const of = (...keys: string[]) => keys.flatMap((k) => sections.get(k) ?? []);
  // A row keeps the stage's view, so a shot picked in the Flow stays in the Flow.
  const row = (label: preact.ComponentChildren, key: string, on: boolean, click: () => void, marks: Finding[] = [], sub = false) => (
    <button key={key} class={`rules-row${on ? " selected" : ""}${sub ? " sub" : ""}`} data-row={key} onClick={click}>
      {label}
      <Mark list={marks} />
    </button>
  );
  const inGame = (section: string) => () => openFile("game.yml", [section]);
  const shots = shotsOf(w.files).map((s) => s.name);
  const modes = [...modePaths(w.files)].map(([name, p]) => ({ name, path: p, pill: modePill(w.files[p] ?? "") }));
  // the modes by priority, the bonus at the end
  modes.sort((a, b) => (a.pill === "B" ? 1 : b.pill === "B" ? -1 : Number(b.pill) - Number(a.pill) || a.name.localeCompare(b.name)));
  const options = keysOf(game, ["options"]);
  const atGame = path === "game.yml";
  const inOptions = atGame && OPTION_SECTIONS.includes(String(entry[0]));
  return (
    <aside class="list studio-controls rules-tree">
      <div class="rules-head">Game</div>
      {row("Rule card", "card", atGame && entry[0] !== "shots" && entry[0] !== "variables" && entry[0] !== "settings" && !inOptions, inGame("card"), of("card"))}
      {row("Shots", "shots", atGame && entry[0] === "shots" && entry.length === 1, inGame("shots"), of("shots", "groups"))}
      {shots.map((s) => row(s, `shot:${s}`, atGame && entry[0] === "shots" && entry[1] === s, () => openFile("game.yml", ["shots", s]), [], true))}
      {row("Variables", "vars", atGame && entry[0] === "variables", inGame("variables"), of("variables"))}
      {row("Settings", "settings", atGame && entry[0] === "settings", inGame("settings"), of("settings"))}
      {row("Options", "options", inOptions && entry.length === 1, inGame("options"), of(...OPTION_SECTIONS))}
      {options.map((o) => row(o, `option:${o}`, inOptions && entry[1] === o, () => openFile("game.yml", ["options", o]), [], true))}
      <div class="rules-head">Modes</div>
      {modes.map((m) =>
        row(
          <>
            <span class="rules-pr">{m.pill}</span>
            {m.name}
          </>,
          `mode:${m.name}`,
          path === m.path,
          () => {
            openFile(m.path);
            focus.value = m.name;
          },
          problems.filter((p) => p.file === m.path),
        ),
      )}
      <div class="rules-add" ref={menuRef}>
        <button class="small" data-action="add-mode" onClick={() => setMenu(!menu)}>
          + Mode
        </button>
        {menu && <ModeMenu onClose={() => setMenu(false)} />}
      </div>
    </aside>
  );
}

const VIEWS: [StageView, string][] = [
  ["flow", "Flow"],
  ["events", "Events"],
  ["playfield", "Playfield"],
  ["card", "Card"],
  ["setups", "Setups"],
];

export function RulesStage(panel: Panel) {
  const w = workspace.value;
  if (!w) return <FirmwareStage state={panel.state} />;
  const view = stageView.value;
  return (
    <div class="stage rules-stage" data-view={view}>
      <div class="rules-stagebar">
        <span class="rules-seg">
          {VIEWS.map(([key, label]) => (
            <button key={key} class={view === key ? "on" : ""} data-view={key} onClick={() => (stageView.value = key)}>
              {label}
            </button>
          ))}
        </span>
        <span class="grow" />
        {view === "playfield" && (
          <button class={`small${addingShot.value ? " on" : ""}`} data-action="add-shot" onClick={() => (addingShot.value = !addingShot.value)}>
            + Shot
          </button>
        )}
        {view === "flow" && <FlowView.Chips />}
      </div>
      {view === "flow" && <TraceScrubber />}
      {view === "flow" && <FlowView />}
      {view === "events" && <EventsView />}
      {view === "playfield" && <ShotsView {...panel} />}
      {view === "card" && <CardView />}
      {view === "setups" && <SetupsView />}
    </div>
  );
}

export function RulesSide() {
  const w = workspace.value;
  if (!w) return <FirmwareSide />;
  const path = openPath.value;
  const formable = hasForm(path);
  const mode = formable ? fileView.value : "text";
  const entry = openEntry.value;
  const sub = path === "game.yml" && entry[0] === "shots" && entry[1] ? ` · shots.${entry[1]}` : "";
  return (
    <div class="rules-side">
      <div class="rules-filehead">
        <span class="rules-name">
          {path}
          {sub}
        </span>
        <span class="grow" />
        <span class="rules-seg small">
          <button class={mode === "form" ? "on" : ""} data-file-view="form" disabled={!formable} onClick={() => (fileView.value = "form")}>
            Form
          </button>
          <button class={mode === "text" ? "on" : ""} data-file-view="text" onClick={() => (fileView.value = "text")}>
            Text
          </button>
        </span>
      </div>
      {w.files[path] === undefined ? null : mode === "form" ? <GameForm path={path} /> : <GameText key={path} path={path} />}
    </div>
  );
}

// The studio bar's part of the open game: the check's mistakes and warnings, which open the first one,
// Save while the copy differs from the repository's, and the server's answer to a write that failed.
export function RulesBar() {
  const w = workspace.value;
  const [said, setSaid] = useState("");
  if (!w) return null;
  const { errors, warnings } = counts.value;
  const first = (s: Severity) => shown.value.find((p) => severityOf(p) === s);
  const go = (s: Severity) => {
    const p = first(s);
    if (p) openAt(p.file, p.line, p.column);
  };
  const changed = changedPaths(w).length > 0;
  const failed = writeFailed.value;
  return (
    <span class="rules-bar">
      {failed && (
        <span class="rules-failed" data-write-failed title={failed}>
          ✖ {failed}
        </span>
      )}
      {(w.repo || w.folder) && changed && (
        <button class="small" data-action="save-game" title={said} onClick={() => void saveWorkspace().then(setSaid)}>
          Save
        </button>
      )}
      <span class="rules-probs" data-problems={`${errors}/${warnings}`}>
        {errors === 0 && warnings === 0 && <span class="ok">✓</span>}
        {errors > 0 && (
          <button class="e" onClick={() => go("error")}>
            ✖ {errors}
          </button>
        )}
        {warnings > 0 && (
          <button class="w" onClick={() => go("warning")}>
            ▲ {warnings}
          </button>
        )}
      </span>
    </span>
  );
}
