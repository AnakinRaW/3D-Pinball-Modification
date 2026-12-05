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
import { useEffect, useRef, useState } from "preact/hooks";
import { addWidget, removeWidget, setKey, valueOf, widgetsOf, type Value } from "./layout-edit";
import { describeAt, detailOf, holdsWidgets, isNested, keysOf, kindsOf, layoutCompletions, type LayoutSchema, type SchemaNode } from "./layout-schema";
import { editorColors } from "../../../editor-colors";
import { editorPx, useEditorZoom } from "../../editor-zoom";
import { useUndoKeys } from "../../undo-keys";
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
  showLayout,
  takeChanges,
  type EditorModule,
} from "./layouts";

let editor: EditorView | null = null;
const schemas = new WeakMap<EditorModule, LayoutSchema>();

// Gets the schema of a host's layout from the module's slide reader, read once.
export function schemaOf(module: EditorModule): LayoutSchema {
  let schema = schemas.get(module);
  if (!schema) {
    schema = JSON.parse(module.layoutSchema(true)) as LayoutSchema;
    schemas.set(module, schema);
  }
  return schema;
}

const textOf = () => layoutTexts.value[layoutName.value] ?? "";

// The slide reader's mistakes at their places in the text.
function diagnostics(view: EditorView): Diagnostic[] {
  const doc = view.state.doc;
  return layoutProblems.value.map((p) => {
    const line = doc.line(Math.min(Math.max(p.line, 1), doc.lines));
    const from = Math.min(line.from + Math.max(p.column - 1, 0), line.to);
    return { from, to: Math.max(from, line.to), severity: "error", message: p.text };
  });
}

// Puts the cursor on the picked widget's first line, so the text shows what the panel edits.
export function revealPicked(): void {
  const w = picked.value === null ? undefined : widgetsOf(textOf())[picked.value];
  if (!editor || !w?.map.range) return;
  const at = Math.min(w.map.range[0], editor.state.doc.length);
  editor.dispatch({ selection: { anchor: at }, effects: EditorView.scrollIntoView(at, { y: "center" }) });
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
        yamlLanguage.data.of({ autocomplete: layoutCompletions(schemaOf(module)) }),
        lintGutter(),
        linter(diagnostics, { delay: 100 }),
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
        EditorView.updateListener.of((u) => {
          if (u.docChanged) applyLayout(module, name, u.state.doc.toString());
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
// or pixels, a flag, or the text.
function valueFrom(node: SchemaNode, raw: string): Value | undefined {
  if (raw === "") return undefined;
  if (node.type === "boolean") return raw === "true";
  if ((node.type === "integer" || node.anyOf) && /^-?\d+$/.test(raw)) return Number(raw);
  return raw;
}

function Field({ module, index, k, node }: { module: EditorModule; index: number; k: string; node: SchemaNode }) {
  const current = valueOf(textOf(), index, k);
  const shown = current === undefined ? "" : String(current);
  const set = (raw: string) => editLayout(module, setKey(textOf(), index, k, valueFrom(node, raw)));
  const choices = node.enum ? node.enum.map(String) : node.type === "boolean" ? ["true", "false"] : null;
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

export function LayoutFiles({ module }: { module: unknown }) {
  const [said, setSaid] = useState("");
  useUndoKeys(
    () => editor && undo(editor),
    () => editor && redo(editor),
  );
  if (!hasLayouts(module)) return <Unbuilt class="list studio-controls layout-panel" />;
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
      <div class="layout-actions">
        <button data-action="undo" onClick={() => editor && undo(editor)}>
          Undo
        </button>
        <button data-action="redo" onClick={() => editor && redo(editor)}>
          Redo
        </button>
        <button data-action="save" disabled={text === saved.value[name]} onClick={() => void saveLayout(name, text).then(setSaid)}>
          Save
        </button>
      </div>
      {said && <p class="muted layout-said">{said}</p>}

      <h3>Host</h3>
      <ul class="layout-files">
        {Object.keys(layoutTexts.value).map((n) => (
          <li key={n}>
            <button
              class={n === name ? "active" : ""}
              data-layout-file={n}
              aria-pressed={n === name}
              onClick={() => {
                adding.value = false;
                showLayout(module, n);
              }}
            >
              {n}.yml
              {layoutTexts.value[n] !== saved.value[n] && <span class="muted"> edited</span>}
            </button>
          </li>
        ))}
      </ul>

      <div class="layout-tree-head">
        <h3>Widgets</h3>
        <button class={adding.value ? "on" : ""} data-action="add-widget" aria-pressed={adding.value} title="Add a widget" onClick={() => (adding.value = !adding.value)}>
          +
        </button>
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
      <h4>Mistakes</h4>
      <p class={problems.length ? "screen-failed" : "muted"} data-testid="layout-problems">
        {problems.length ? `${problems.length} mistakes` : "Reads without a mistake"}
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
