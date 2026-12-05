// The layout editor of the Screens tab. The text of the open layout file stands beside the screen,
// with the slide reader's mistakes at their lines and the schema's keys and values offered as it is
// typed. The left panel holds the file's widgets as a tree, a palette that adds a widget, the keys of
// the picked widget, Undo and Redo, and Save, which writes the file into the repository. Every edit
// goes through the text, so the text's history takes each one back.
import { basicSetup } from "codemirror";
import { indentWithTab, isolateHistory, redo, undo } from "@codemirror/commands";
import { yaml, yamlLanguage } from "@codemirror/lang-yaml";
import { indentUnit } from "@codemirror/language";
import { linter, lintGutter, type Diagnostic } from "@codemirror/lint";
import { EditorView, keymap } from "@codemirror/view";
import { useEffect, useRef, useState } from "preact/hooks";
import { addWidget, removeWidget, setKey, valueOf, widgetsOf, type Value } from "./layout-edit";
import { detailOf, holdsWidgets, isNested, keysOf, kindsOf, layoutCompletions, type LayoutSchema, type SchemaNode } from "./layout-schema";
import {
  applyLayout,
  editLayout,
  hasLayouts,
  layoutName,
  layoutProblems,
  layoutTexts,
  picked,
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

export function LayoutText({ module }: { module: EditorModule }) {
  const host = useRef<HTMLDivElement>(null);
  const name = layoutName.value;
  useEffect(() => {
    const view = new EditorView({
      parent: host.current!,
      doc: layoutTexts.value[name] ?? "",
      extensions: [
        basicSetup,
        keymap.of([indentWithTab]),
        indentUnit.of("  "),
        yaml(),
        yamlLanguage.data.of({ autocomplete: layoutCompletions(schemaOf(module)) }),
        lintGutter(),
        linter(diagnostics, { delay: 100 }),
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
  return <div class="config-editor layout-text" ref={host} data-editor="layout" />;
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

export function LayoutPanel({ module }: { module: unknown }) {
  const [said, setSaid] = useState("");
  if (!hasLayouts(module)) {
    return (
      <aside class="list studio-controls layout-panel">
        <p class="screen-failed">The firmware's layouts are not built: npm run wasm</p>
      </aside>
    );
  }
  const schema = schemaOf(module);
  const text = textOf();
  const widgets = widgetsOf(text);
  const chosen = picked.value === null ? undefined : widgets[picked.value];
  const name = layoutName.value;
  const pick = (index: number | null) => {
    picked.value = index;
    revealPicked();
  };
  const add = (kind: string) => {
    const inside = !!chosen && holdsWidgets(schema, chosen.type);
    const added = addWidget(text, kind, chosen?.index ?? null, inside);
    if (!added) return;
    editLayout(module, added.change);
    pick(added.index);
  };
  return (
    <aside class="list studio-controls layout-panel">
      <h3>Layout</h3>
      <select data-field="layout" value={name} onChange={(e) => showLayout(module, (e.currentTarget as HTMLSelectElement).value)}>
        {Object.keys(layoutTexts.value).map((n) => (
          <option key={n} value={n}>
            {n}.yml
          </option>
        ))}
      </select>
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
      <p class={layoutProblems.value.length ? "screen-failed" : "muted"} data-testid="layout-problems">
        {layoutProblems.value.length ? `${layoutProblems.value.length} mistakes` : "Reads without a mistake"}
      </p>

      <h3>Add</h3>
      <div class="layout-palette">
        {kindsOf(schema).map((kind) => (
          <button key={kind} data-kind={kind} title={schema.$defs[`kind_${kind}`]?.description} onClick={() => add(kind)}>
            {kind}
          </button>
        ))}
      </div>

      <h3>Widgets</h3>
      <ol class="layout-tree">
        {widgets.map((w) => (
          <li key={w.index}>
            <button
              class={w.index === picked.value ? "active" : ""}
              data-widget={w.index}
              style={{ paddingLeft: `${8 + w.depth * 12}px` }}
              onClick={() => pick(w.index === picked.value ? null : w.index)}
            >
              {w.type}
              {w.name && <span class="muted"> {w.name}</span>}
            </button>
          </li>
        ))}
      </ol>

      {chosen && (
        <>
          <h3>
            {chosen.type}
            {chosen.name ? ` ${chosen.name}` : ""}
          </h3>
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
      )}
    </aside>
  );
}
