// The machine config of the card in an editor that the firmware's YAML tree checks before the
// config goes onto the card.
import { basicSetup } from "codemirror";
import { indentWithTab } from "@codemirror/commands";
import { yaml, yamlLanguage } from "@codemirror/lang-yaml";
import { indentService, indentUnit, type IndentContext } from "@codemirror/language";
import { RangeSetBuilder, StateEffect, StateField } from "@codemirror/state";
import { linter, lintGutter, type Diagnostic } from "@codemirror/lint";
import { Decoration, EditorView, keymap, type DecorationSet } from "@codemirror/view";
import { effect } from "@preact/signals";
import { configCompletions } from "../../../model/config-schema";
import { useEffect, useRef } from "preact/hooks";
import { changed, check, config, configBytes, problems, useConfigText } from "../config-text";
import { ConfigToolbar } from "../ConfigToolbar";
import { checker } from "../connection";
import { editorColors } from "../../editor-colors";


// The indent of a new line in the config. After a key that ends in a colon the line moves in by two
// spaces, under a list item it lines up with the item's key, and otherwise it keeps the indent of the
// line above. A blank line above leaves the indent to the YAML language.
export function configIndent(context: IndentContext, pos: number): number | null {
  const above = context.lineAt(pos, -1).text.slice(0, pos - context.lineAt(pos, -1).from);
  const text = above.replace(/\s+#.*$/, "").replace(/\s+$/, "");
  if (!text.trim()) return null;
  const key = /^[ -]*/.exec(text)![0].length;
  return text.endsWith(":") ? key + 2 : key;
}

// the marks of the lines Load defaults changed, which follow the text while it is edited
const setMarks = StateEffect.define<number[]>();
const changedMark = Decoration.line({ class: "cm-changed-line" });
const marks = StateField.define<DecorationSet>({
  create: () => Decoration.none,
  update(set, tr) {
    let next = set.map(tr.changes);
    for (const e of tr.effects) {
      if (!e.is(setMarks)) continue;
      const builder = new RangeSetBuilder<Decoration>();
      for (const n of e.value) builder.add(tr.state.doc.line(n).from, tr.state.doc.line(n).from, changedMark);
      next = builder.finish();
    }
    return next;
  },
  provide: (f) => EditorView.decorations.from(f),
});
// The problems of the config at their places in the editor.
function diagnostics(view: EditorView): Diagnostic[] {
  const doc = view.state.doc;
  return check(doc.toString()).map((p) => {
    const line = doc.line(Math.min(Math.max(p.line, 1), doc.lines));
    const from = Math.min(line.from + Math.max(p.column - 1, 0), line.to);
    return { from, to: Math.max(from, line.to), severity: p.broken ? "error" : "warning", message: p.text };
  });
}

function ConfigEditor() {
  const host = useRef<HTMLDivElement>(null);
  useEffect(() => {
    const view = new EditorView({
      parent: host.current!,
      doc: config.value,
      extensions: [
        basicSetup,
        // Tab indents and Shift+Tab takes the indent back, by two spaces, since YAML takes no tab
        keymap.of([indentWithTab]),
        indentUnit.of("  "),
        indentService.of(configIndent),
        yaml(),
        marks,
        yamlLanguage.data.of({ autocomplete: configCompletions }),
        editorColors,
        lintGutter(),
        linter(diagnostics, { delay: 300 }),
        EditorView.updateListener.of((u) => {
          if (u.docChanged) config.value = u.state.doc.toString();
        }),
      ],
    });
    // a text from the card, the defaults or the page Lamps comes into the editor, with its marks
    let marked = changed.peek();
    const stop = effect(() => {
      const text = config.value;
      const lines = changed.value;
      if (view.state.doc.toString() !== text) view.dispatch({ changes: { from: 0, to: view.state.doc.length, insert: text } });
      if (lines !== marked) view.dispatch({ effects: setMarks.of(lines) });
      marked = lines;
    });
    return () => {
      stop();
      view.destroy();
    };
  }, []);
  return <div class="config-editor" ref={host} data-editor="config" />;
}

export function ConfigPage() {
  useConfigText();
  const bytes = configBytes();
  return (
    <div class="card-config">
      <ConfigToolbar />
      <ConfigEditor />
      <section class="side card-problems">
        <h2>Check</h2>
        {!checker.value && (
          <p class="muted">
            The firmware check needs <code>npm run wasm</code>; YAML syntax and schema are checked locally.
          </p>
        )}
        {problems.value.length === 0 ? (
          <p class="muted" data-check="clean">
            No problems found
          </p>
        ) : (
          <ul class="problems" data-check="problems">
            {problems.value.map((p, i) => (
              <li key={i} class={p.broken ? "broken" : "warning"}>
                <span class="where">
                  {p.line}:{p.column}
                </span>{" "}
                {p.text}
              </li>
            ))}
          </ul>
        )}
        {changed.value.length > 0 && (
          <p class="muted" data-check="changed">
            {changed.value.length} lines differ from the text before
          </p>
        )}
        <p class="muted size">{bytes} bytes</p>
      </section>
    </div>
  );
}
