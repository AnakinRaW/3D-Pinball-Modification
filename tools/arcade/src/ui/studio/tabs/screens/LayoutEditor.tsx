// The layout editor of the Screens tab. The left panel lists the layout files by who reads them,
// the open file's widgets as a tree with a button that adds a widget, Undo and Redo, and Save, which
// writes the file into the repository. The right panel holds the keys of the picked widget and the
// slide reader's mistakes. The text of the open file opens beside the screen, with the mistakes at
// their lines and the schema's keys and values offered as it is typed. Every edit goes through the
// text, so the text's history takes each one back.
import { basicSetup } from "codemirror";
import { indentWithTab, isolateHistory, redo, undo } from "@codemirror/commands";
import { yaml, yamlLanguage } from "@codemirror/lang-yaml";
import { indentUnit } from "@codemirror/language";
import { linter, lintGutter, type Diagnostic } from "@codemirror/lint";
import { EditorView, hoverTooltip, keymap } from "@codemirror/view";
import { signal } from "@preact/signals";
import type { ComponentChildren } from "preact";
import { useEffect, useRef, useState } from "preact/hooks";
import { addWidget, removeWidget, setKey, valueOf, widgetsOf, type Value } from "./layout-edit";
import {
  choicesByKey,
  colorKeys,
  describeAt,
  detailOf,
  holdsWidgets,
  isNested,
  isSpacing,
  keysOf,
  kindsOf,
  layoutCompletions,
  sizesFor,
  valuesUsed,
  type LayoutSchema,
  type SchemaNode,
} from "./layout-schema";
import { layoutMarks } from "./layout-marks";
import { editorColors } from "../../../editor-colors";
import { editorPx, useEditorZoom } from "../../editor-zoom";
import { useUndoKeys } from "../../undo-keys";
import { CODE_SCENES, gameOfLayout, type LayoutFormat } from "../../../../sim/layouts";
import { scenes } from "./screen-state";
import type { State } from "../../../../state";
import {
  applyLayout,
  editLayout,
  hasLayouts,
  layoutName,
  layoutProblems,
  layoutTexts,
  boxes,
  picked,
  pickWidget,
  saved,
  saveLayout,
  viewFolders,
  codeScene,
  showCodeScene,
  showLayout,
  takeChanges,
  valuesOf,
  type EditorModule,
} from "./layouts";

let editor: EditorView | null = null;
const schemas = new WeakMap<EditorModule, Map<LayoutFormat, LayoutSchema>>();

// Gets the format of a layout file by its name: a template's, or a host's layout, whose schema
// takes a game's slide as well.
export const formatOf = (name: string): LayoutFormat => (name.startsWith("templates/") || name.includes("/templates/") ? "template" : "host");

// Gets the schema of a file of the open layout's format from the module's slide reader, read once.
export function schemaOf(module: EditorModule, format: LayoutFormat = formatOf(layoutName.value)): LayoutSchema {
  let byFormat = schemas.get(module);
  if (!byFormat) schemas.set(module, (byFormat = new Map()));
  let schema = byFormat.get(format);
  if (!schema) {
    schema = module.layoutSchema(format) as LayoutSchema;
    byFormat.set(format, schema);
  }
  return schema;
}

const textOf = () => layoutTexts.value[layoutName.value] ?? "";

// The slide reader's mistakes at their places in the text, and a warning on each name in braces
// that is none of the file's values.
const diagnosticsFor = (module: EditorModule, name: string) => (view: EditorView): Diagnostic[] => {
  const doc = view.state.doc;
  const mistakes: Diagnostic[] = layoutProblems.value.map((p) => {
    const line = doc.line(Math.min(Math.max(p.line, 1), doc.lines));
    const from = Math.min(line.from + Math.max(p.column - 1, 0), line.to);
    return { from, to: Math.max(from, line.to), severity: "error", message: p.text };
  });
  const values = valuesOf(module, name);
  const takes = values.length ? `the file takes ${values.map((v) => `{${v}}`).join(", ")}` : "the file takes no value";
  for (const used of valuesUsed(doc.toString())) {
    if (!values.includes(used.name)) mistakes.push({ from: used.from, to: used.to, severity: "warning", message: `{${used.name}} is unknown, ${takes}` });
  }
  return mistakes;
};

// Puts the cursor on the picked widget's first line, so the text shows what the panel edits.
export function revealPicked(): void {
  const w = picked.value === null ? undefined : widgetsOf(textOf())[picked.value];
  if (!editor || !w?.item.range) return;
  const at = Math.min(w.item.range[0], editor.state.doc.length);
  editor.dispatch({ selection: { anchor: at }, effects: EditorView.scrollIntoView(at, { y: "center" }) });
}

// Gets the innermost widget whose lines hold a place in the text, null outside every widget.
export function widgetAt(text: string, pos: number): number | null {
  const lineFrom = text.lastIndexOf("\n", pos - 1) + 1;
  const end = text.indexOf("\n", pos);
  const lineTo = end < 0 ? text.length : end;
  let found: number | null = null;
  for (const w of widgetsOf(text)) {
    const range = w.item.range;
    // a widget's first line starts with the "- " before its kind
    if (range && range[0] <= lineTo && lineFrom < range[1]) found = w.index;
  }
  return found;
}

export function LayoutText({ module, hidden = false }: { module: EditorModule; hidden?: boolean }) {
  const host = useRef<HTMLDivElement>(null);
  const name = layoutName.value;
  useEditorZoom(host);
  useEffect(() => {
    const view = new EditorView({
      parent: host.current!,
      doc: layoutTexts.value[name] ?? "",
      extensions: [
        basicSetup,
        editorColors,
        keymap.of([indentWithTab]),
        indentUnit.of("  "),
        yaml(),
        yamlLanguage.data.of({ autocomplete: layoutCompletions(schemaOf(module), () => valuesOf(module, name)) }),
        lintGutter(),
        linter(diagnosticsFor(module, name), { delay: 100 }),
        // the mouse over a key or a kind shows what the slide reader's schema says of it
        hoverTooltip((view, pos) => {
          const said = describeAt(schemaOf(module), view.state.doc.toString(), pos);
          if (!said) return null;
          return {
            pos: said.from,
            end: said.to,
            above: true,
            create: () => {
              const dom = document.createElement("div");
              dom.className = "layout-hover";
              dom.textContent = said.text;
              return { dom };
            },
          };
        }),
        layoutMarks(choicesByKey(schemaOf(module)), colorKeys(schemaOf(module)), module.layoutColors(), new Set(kindsOf(schemaOf(module)))),
        EditorView.updateListener.of((u) => {
          if (u.docChanged) applyLayout(module, name, u.state.doc.toString());
          // a click or a cursor move onto a widget's lines picks the widget on the screen
          if (u.selectionSet && u.transactions.some((t) => t.isUserEvent("select"))) {
            const at = widgetAt(u.state.doc.toString(), u.state.selection.main.head);
            if (at !== null && at !== picked.value) pickWidget(module, at);
          }
        }),
      ],
    });
    editor = view;
    takeChanges((change) => view.dispatch({ changes: change, userEvent: "input", annotations: isolateHistory.of("full") }));
    return () => {
      takeChanges(null);
      editor = null;
      view.destroy();
    };
  }, [module, name]);
  return <div class="config-editor layout-text" ref={host} data-editor="layout" hidden={hidden} style={{ "--editor-px": `${editorPx.value}px` }} />;
}

// Reads what a field holds as the value its key takes: a number where the key takes whole numbers
// or pixels, the numbers of a margin or a padding, a flag, or the text.
function valueFrom(node: SchemaNode, raw: string): Value | undefined {
  if (raw === "") return undefined;
  if (node.type === "boolean") return raw === "true";
  if (isSpacing(node)) {
    const numbers = raw.replace(/[[\]]/g, "").split(/[\s,]+/).filter(Boolean);
    if (numbers.every((n) => /^-?\d+$/.test(n)) && [1, 2, 4].includes(numbers.length)) {
      return numbers.length === 1 ? Number(numbers[0]) : numbers.map(Number);
    }
    return raw;
  }
  const numeric = node.enum?.every((v) => typeof v === "number") ?? false;
  if ((node.type === "integer" || node.anyOf || numeric) && /^-?\d+$/.test(raw)) return Number(raw);
  return raw;
}

function Field({ module, index, k, node }: { module: EditorModule; index: number; k: string; node: SchemaNode }) {
  const current = valueOf(textOf(), index, k);
  const shown = current === undefined ? "" : Array.isArray(current) ? `[${current.join(", ")}]` : String(current);
  const set = (raw: string) => editLayout(module, setKey(textOf(), index, k, valueFrom(node, raw)));
  // a size offers the sizes the widget's font comes in
  const font = valueOf(textOf(), index, "font");
  const choices =
    k === "size"
      ? sizesFor(schemaOf(module), typeof font === "string" ? font : undefined).map(String)
      : node.enum
        ? node.enum.map(String)
        : node.type === "boolean"
          ? ["true", "false"]
          : null;
  // the values a text shows in braces, which a press adds to its end
  const values = valuesOf(module, layoutName.value);
  return (
    <label class="layout-field" title={node.description}>
      <span>{k}</span>
      {choices ? (
        <select data-key={k} value={shown} onChange={(e) => set((e.currentTarget as HTMLSelectElement).value)}>
          <option value="">–</option>
          {choices.map((c) => (
            <option key={c} value={c}>
              {c}
            </option>
          ))}
        </select>
      ) : (
        <input
          data-key={k}
          type={node.type === "integer" ? "number" : "text"}
          value={shown}
          placeholder={detailOf(node)}
          onChange={(e) => set((e.currentTarget as HTMLInputElement).value)}
        />
      )}
      {k === "text" && values.length > 0 && (
        <span class="layout-values">
          {values.map((v) => (
            <button key={v} data-value={v} title="Add the value to the text" onClick={() => set(`${shown}{${v}}`)}>
              {`{${v}}`}
            </button>
          ))}
        </span>
      )}
    </label>
  );
}

const lineOf = (p: { line: number; column: number; text: string }) => `${p.line}:${p.column}: ${p.text}`;

// the kinds a widget can be, shown under the tree while the add button is pressed
const adding = signal(false);
// the widgets of each file whose inner widgets the tree folds away, by their place in the file
const collapsed = signal<Record<string, number[]>>({});

function Unbuilt({ class: cls }: { class: string }) {
  return (
    <aside class={cls}>
      <p class="screen-failed">The firmware's layouts are not built: npm run wasm</p>
    </aside>
  );
}

// The two kinds of file the picker keeps apart: the host's views and the slides of a game.
type Scope = "host" | "game";
const scopeOf = (name: string): Scope => (gameOfLayout(name) === null ? "host" : "game");
const pickerOpen = signal(false);
const search = signal("");
// the file the arrow keys moved to in the open list, null until a key moves
const cursor = signal<string | null>(null);
// the file each scope had open last, which a switch back opens again
const lastOf: Partial<Record<Scope, string>> = {};
const fileLabel = (name: string) => `${name.replace(/^.*\//, "")}.yml`;
// a host view's file with the folder of its group, "in-game/toast-view.yml"
const pathLabel = (name: string) => (viewFolders[name] ? `${viewFolders[name]}/${fileLabel(name)}` : fileLabel(name));
// The folders of the host's views come first and in the order of their names, as a file tree
// lists them, and the files of the views' folder itself after them.
const folderOrder = (a: string, b: string) => (a === b ? 0 : a === "" ? 1 : b === "" ? -1 : a.localeCompare(b));
// The scenes the firmware draws without a file follow the files, each under the entry "code:<key>".
const CODE = "code:";
const sceneLabel = (key: string) => scenes.value.find((s) => s.key === key)?.label ?? key;

// The open file: a switch between the host's views and the slides of the game the studio edits,
// and a button that opens the files of that side with a search field.
function LayoutPicker({ module, state, children }: { module: EditorModule; state: Pick<State, "game">; children?: ComponentChildren }) {
  const box = useRef<HTMLDivElement>(null);
  const fileButton = useRef<HTMLButtonElement>(null);
  // A press anywhere outside the picker closes its list.
  useEffect(() => {
    if (!pickerOpen.value) return;
    const close = (event: PointerEvent) => {
      if (!box.current?.contains(event.target as Node)) pickerOpen.value = false;
    };
    document.addEventListener("pointerdown", close);
    return () => document.removeEventListener("pointerdown", close);
  }, [pickerOpen.value]);
  const game = state.game.value;
  const name = layoutName.value;
  const scope = scopeOf(name);
  const names = Object.keys(layoutTexts.value);
  const filesOf = (s: Scope) => names.filter((n) => (s === "host" ? gameOfLayout(n) === null : gameOfLayout(n) === game?.id));
  const query = search.value.trim().toLowerCase();
  const shown = filesOf(scope).filter((n) => pathLabel(n).toLowerCase().includes(query));
  // The host's views stand under the folders of their groups, as their files do.
  const folderOf = (n: string) => (scope === "host" ? (viewFolders[n] ?? "") : "");
  const groups = [...new Set(shown.map(folderOf))].sort(folderOrder).map((folder) => ({ folder, files: shown.filter((n) => folderOf(n) === folder) }));
  const coded = scope === "host" ? CODE_SCENES.filter((k) => `${k} ${sceneLabel(k)}`.toLowerCase().includes(query)) : [];
  const order = [...groups.flatMap((g) => g.files), ...coded.map((k) => CODE + k)];
  const current = codeScene.value === null ? name : CODE + codeScene.value;
  // The arrow keys start from the open file, or from the first match of a search.
  const highlighted = cursor.value !== null && order.includes(cursor.value) ? cursor.value : !query && order.includes(current) ? current : order[0];
  const step = (by: number) => {
    if (order.length) cursor.value = order[Math.min(order.length - 1, Math.max(0, order.indexOf(highlighted) + by))];
  };
  // The file the keys moved to stays in sight in a list longer than the menu.
  useEffect(() => {
    box.current?.querySelector(".layout-picker-menu .cursor")?.scrollIntoView?.({ block: "nearest" });
  }, [highlighted, pickerOpen.value]);
  const edited = (n: string) => layoutTexts.value[n] !== saved.value[n];
  const open = (n: string | undefined) => {
    pickerOpen.value = false;
    search.value = "";
    cursor.value = null;
    if (!n) return;
    adding.value = false;
    if (n.startsWith(CODE)) {
      showCodeScene(module, n.slice(CODE.length));
      return;
    }
    lastOf[scopeOf(n)] = n;
    showLayout(module, n);
  };
  const switchTo = (to: Scope) => {
    if (to === scope) return;
    lastOf[scope] = name;
    const files = filesOf(to);
    const last = lastOf[to];
    open(last && files.includes(last) ? last : files[0]);
  };
  return (
    <div class="layout-picker" ref={box}>
      <div class="seg layout-scope">
        <button class={scope === "host" ? "on" : ""} data-scope="host" aria-pressed={scope === "host"} onClick={() => switchTo("host")}>
          Host
        </button>
        <button
          class={scope === "game" ? "on" : ""}
          data-scope="game"
          aria-pressed={scope === "game"}
          disabled={filesOf("game").length === 0}
          title={!game ? "Pick a game" : filesOf("game").length ? undefined : "No slides"}
          onClick={() => switchTo("game")}
        >
          {game?.title ?? "Game"}
        </button>
      </div>
      <div class="layout-file-row">
        <button
          class="layout-file"
          data-action="pick-layout"
          ref={fileButton}
          aria-expanded={pickerOpen.value}
          onClick={() => (pickerOpen.value = !pickerOpen.value)}
          onKeyDown={(e) => {
            if (e.key !== "ArrowDown" && e.key !== "ArrowUp") return;
            e.preventDefault();
            pickerOpen.value = true;
          }}
        >
          <span>
            {codeScene.value === null ? pathLabel(name) : sceneLabel(codeScene.value)}
            {codeScene.value === null && edited(name) && <span class="muted"> edited</span>}
          </span>
          <span class="chevron">{pickerOpen.value ? "▴" : "▾"}</span>
        </button>
        {children}
      </div>
      {pickerOpen.value && (
        <div class="layout-picker-menu">
          <input
            type="search"
            data-action="search-layout"
            placeholder="Search"
            value={search.value}
            ref={(input) => input?.focus()}
            onInput={(e) => {
              search.value = (e.currentTarget as HTMLInputElement).value;
              cursor.value = null;
            }}
            onKeyDown={(e) => {
              if (e.key === "ArrowDown" || e.key === "ArrowUp") {
                e.preventDefault();
                step(e.key === "ArrowDown" ? 1 : -1);
              }
              if (e.key === "Enter" || e.key === "Escape") {
                open(e.key === "Enter" ? highlighted : undefined);
                fileButton.current?.focus();
              }
            }}
          />
          <ul>
            {groups.map((g) => [
              g.folder && (
                <li key={`folder:${g.folder}`} class="layout-folder" data-layout-folder={g.folder}>
                  {g.folder}/
                </li>
              ),
              ...g.files.map((n) => (
                <li key={n} class={g.folder ? "in-folder" : ""}>
                  <button
                    class={[n === current ? "active" : "", n === highlighted ? "cursor" : ""].join(" ").trim()}
                    data-layout-file={n}
                    aria-pressed={n === current}
                    onClick={() => open(n)}
                  >
                    {fileLabel(n)}
                    {edited(n) && <span class="muted"> edited</span>}
                  </button>
                </li>
              )),
            ])}
            {coded.length > 0 && (
              <li class="layout-folder" data-layout-folder="built in">
                built in
              </li>
            )}
            {coded.map((k) => (
              <li key={CODE + k} class="in-folder">
                <button
                  class={[CODE + k === current ? "active" : "", CODE + k === highlighted ? "cursor" : ""].join(" ").trim()}
                  data-code-scene={k}
                  aria-pressed={CODE + k === current}
                  onClick={() => open(CODE + k)}
                >
                  {sceneLabel(k)}
                </button>
              </li>
            ))}
          </ul>
          {order.length === 0 && <p class="muted">No match</p>}
        </div>
      )}
    </div>
  );
}

export function LayoutFiles({ module, state }: { module: unknown; state: Pick<State, "game"> }) {
  const [said, setSaid] = useState("");
  useUndoKeys(
    () => editor && undo(editor),
    () => editor && redo(editor),
  );
  if (!hasLayouts(module)) return <Unbuilt class="list studio-controls layout-panel" />;
  // a scene drawn without a file has no widgets to list
  if (codeScene.value !== null) {
    return (
      <aside class="list studio-controls layout-panel">
        <LayoutPicker module={module} state={state} />
      </aside>
    );
  }
  const schema = schemaOf(module);
  const text = textOf();
  const widgets = widgetsOf(text);
  const chosen = picked.value === null ? undefined : widgets[picked.value];
  const name = layoutName.value;
  const pick = (index: number | null) => {
    pickWidget(module, index);
    revealPicked();
  };
  // the widgets the sample shown builds, which the screen can mark
  const shown = new Set(boxes.value.map((b) => b.index));
  // The tree folds the inner widgets of a collapsed widget away. The widgets around the picked one
  // stay open, so a pick on the screen always shows in the tree.
  const parents = new Set(widgets.flatMap((w) => (w.parent === null ? [] : [w.parent])));
  const around = new Set<number>();
  for (let at = chosen?.parent ?? null; at !== null; at = widgets[at]?.parent ?? null) around.add(at);
  const folds = collapsed.value[name] ?? [];
  const isFolded = (index: number) => folds.includes(index) && !around.has(index);
  const hidden = (w: (typeof widgets)[number]) => {
    for (let at = w.parent; at !== null; at = widgets[at]?.parent ?? null) if (isFolded(at)) return true;
    return false;
  };
  const fold = (index: number, shut: boolean) => {
    const rest = folds.filter((i) => i !== index);
    collapsed.value = { ...collapsed.value, [name]: shut ? [...rest, index] : rest };
  };
  const add = (kind: string) => {
    const inside = !!chosen && holdsWidgets(schema, chosen.type);
    const added = addWidget(text, kind, chosen?.index ?? null, inside);
    adding.value = false;
    if (!added) return;
    editLayout(module, added.change);
    pick(added.index);
  };
  return (
    <aside class="list studio-controls layout-panel">
      <LayoutPicker module={module} state={state}>
        {/* Save belongs to the file and stands out while the file holds changes. */}
        <button
          class={text === saved.value[name] ? "" : "on"}
          data-action="save"
          disabled={text === saved.value[name]}
          title="Save the file into the repository"
          onClick={() => void saveLayout(name, text).then(setSaid)}
        >
          Save
        </button>
      </LayoutPicker>
      {said && <p class="muted layout-said">{said}</p>}

      <div class="layout-tree-head">
        <h3 title="A widget is one element of the screen, such as a text, a picture or a button.">Widgets</h3>
        <span class="layout-tree-tools">
          <button class="icon" data-action="undo" title="Undo (Ctrl+Z)" aria-label="Undo" onClick={() => editor && undo(editor)}>
            ↶
          </button>
          <button class="icon" data-action="redo" title="Redo (Ctrl+Y)" aria-label="Redo" onClick={() => editor && redo(editor)}>
            ↷
          </button>
          <button class={`icon${adding.value ? " on" : ""}`} data-action="add-widget" aria-pressed={adding.value} title="Add a widget" onClick={() => (adding.value = !adding.value)}>
            +
          </button>
        </span>
      </div>
      {adding.value && (
        <div class="layout-palette">
          {kindsOf(schema).map((kind) => (
            <button key={kind} data-kind={kind} title={schema.$defs[`kind_${kind}`]?.description} onClick={() => add(kind)}>
              {kind}
            </button>
          ))}
        </div>
      )}
      <ol class="layout-tree">
        {widgets.map((w) => {
          if (hidden(w)) return null;
          const folds = parents.has(w.index);
          const folded = folds && isFolded(w.index);
          return (
            <li key={w.index} style={{ paddingLeft: `${w.depth * 12}px` }}>
              {folds ? (
                <button class="layout-fold" data-fold={w.index} aria-expanded={!folded} title={folded ? "Expand" : "Collapse"} onClick={() => fold(w.index, !folded)}>
                  {folded ? "▸" : "▾"}
                </button>
              ) : (
                <span class="layout-fold" />
              )}
              <button
                class={`${w.index === picked.value ? "active" : ""}${shown.has(w.index) ? "" : " absent"}`}
                data-widget={w.index}
                title={schema.$defs[`kind_${w.type}`]?.description}
                onClick={() => pick(w.index === picked.value ? null : w.index)}
              >
                {w.type}
                {w.name && <span class="muted"> {w.name}</span>}
              </button>
            </li>
          );
        })}
      </ol>
    </aside>
  );
}

export function LayoutProperties({ module }: { module: unknown }) {
  if (!hasLayouts(module)) return <Unbuilt class="card layout-properties" />;
  if (codeScene.value !== null) {
    return (
      <section class="card layout-properties">
        <p class="muted">No widget picked</p>
      </section>
    );
  }
  const schema = schemaOf(module);
  const text = textOf();
  const chosen = picked.value === null ? undefined : widgetsOf(text)[picked.value];
  const problems = layoutProblems.value;
  return (
    <section class="card layout-properties">
      {chosen ? (
        <>
          <h2>
            {chosen.type}
            {chosen.name ? ` ${chosen.name}` : ""}
          </h2>
          <div class="layout-fields">
            {keysOf(schema, chosen.type)
              .filter((k) => !isNested(k.node))
              .map((k) => (
                <Field key={`${chosen.index}-${k.key}`} module={module} index={chosen.index} k={k.key} node={k.node} />
              ))}
          </div>
          <button
            data-action="remove"
            onClick={() => {
              editLayout(module, removeWidget(text, chosen.index));
              picked.value = null;
            }}
          >
            Remove
          </button>
        </>
      ) : (
        <p class="muted">No widget picked</p>
      )}
      <h4>Problems</h4>
      <p class={problems.length ? "screen-failed" : "muted"} data-testid="layout-problems">
        {problems.length ? `${problems.length} ${problems.length === 1 ? "problem" : "problems"}` : "No problems"}
      </p>
      {problems.length > 0 && (
        <ul class="errors layout-problems">
          {problems.map((p) => (
            <li key={lineOf(p)}>{lineOf(p)}</li>
          ))}
        </ul>
      )}
    </section>
  );
}
