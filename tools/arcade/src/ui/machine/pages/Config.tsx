// The machine config of the card in an editor that the firmware's YAML tree checks before the
// config goes onto the card.
import { basicSetup } from "codemirror";
import { indentWithTab } from "@codemirror/commands";
import { yaml, yamlLanguage } from "@codemirror/lang-yaml";
import { indentService, indentUnit, type IndentContext } from "@codemirror/language";
import { RangeSetBuilder, StateEffect, StateField } from "@codemirror/state";
import { linter, lintGutter, type Diagnostic } from "@codemirror/lint";
import { Decoration, EditorView, keymap, type DecorationSet } from "@codemirror/view";
import { signal } from "@preact/signals";
import { configCompletions, schemaProblemsAt } from "../../../model/config-schema";
import { useEffect, useRef } from "preact/hooks";
import repoConfig from "../../../../../../firmware/src/resources/config.yml?raw";
import { CONFIG_PATH, writeConfig } from "../../../link/card-link";
import type { Connection } from "../../../link/web-serial";
import type { ConfigProblem } from "../../../sim/config-check";
import { busy, checker, connection, progress, run, status } from "../connection";
import { editorColors } from "../../editor-colors";

const config = signal<string>("");
const problems = signal<ConfigProblem[]>([]);
let editor: EditorView | null = null;

const decoder = new TextDecoder();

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

function check(text: string): ConfigProblem[] {
  const found = [...(checker.value?.checkConfig(text) ?? []), ...schemaProblemsAt(text, !checker.value)].sort(
    (a, b) => a.line - b.line || a.column - b.column,
  );
  problems.value = found;
  return found;
}

// Gets the lines of after, counted from 1, that a longest common run of lines with before leaves
// out: the lines Load defaults changed or added.
export function changedLines(before: string, after: string): number[] {
  const a = before.split("\n");
  const b = after.split("\n");
  // common[i][j] is the length of the longest common run of a from i and b from j
  const common = Array.from({ length: a.length + 1 }, () => new Array<number>(b.length + 1).fill(0));
  for (let i = a.length - 1; i >= 0; i--) {
    for (let j = b.length - 1; j >= 0; j--) {
      common[i]![j] = a[i] === b[j] ? common[i + 1]![j + 1]! + 1 : Math.max(common[i + 1]![j]!, common[i]![j + 1]!);
    }
  }
  const out: number[] = [];
  let i = 0;
  let j = 0;
  while (j < b.length) {
    if (i < a.length && a[i] === b[j]) {
      i++;
      j++;
    } else if (i < a.length && common[i + 1]![j]! >= common[i]![j + 1]!) {
      i++;
    } else {
      out.push(++j);
    }
  }
  return out;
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
// how many lines the marks cover, for the toolbar
const marked = signal(0);

// Puts a config into the editor, with line feeds alone, as the editor keeps them and the card gets
// them. changed marks the lines, counted from 1, that differ from the text before.
function setText(raw: string, changed: number[] = []) {
  const text = raw.replace(/\r\n?/g, "\n");
  config.value = text;
  marked.value = changed.length;
  editor?.dispatch({ changes: { from: 0, to: editor.state.doc.length, insert: text } });
  editor?.dispatch({ effects: setMarks.of(changed) });
  check(text);
}

// Puts the repository's config into the editor, with the lines marked that differ from the text it
// replaces.
export function loadDefaults() {
  const text = repoConfig.replace(/\r\n?/g, "\n");
  setText(text, changedLines(config.value, text));
}

async function readFromCard(c: Connection): Promise<string> {
  const file = await c.link.get(CONFIG_PATH);
  if (file.length === 0) {
    setText("");
    return `${CONFIG_PATH} is empty or not on the card`;
  }
  setText(decoder.decode(file));
  return `${CONFIG_PATH} read, ${file.length} bytes`;
}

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
    editor = view;
    return () => {
      editor = null;
      view.destroy();
    };
  }, []);
  return <div class="config-editor" ref={host} data-editor="config" />;
}

export function ConfigPage() {
  const c = connection.value;
  const working = status.value.kind === "busy";
  const broken = problems.value.some((p) => p.broken);
  const bytes = new TextEncoder().encode(config.value).length;
  useEffect(() => {
    check(config.value);
  }, [checker.value]);
  // the config of the card comes into the editor once the Teensy is connected, unless one is there
  useEffect(() => {
    if (c && !config.value && !busy()) void run("Reading the config…", readFromCard);
  }, [c]);
  return (
    <div class="card-config">
      <div class="card-toolbar actions">
        <span class="card-path">{CONFIG_PATH}</span>
        <button data-action="read" disabled={!c || working} onClick={() => void run("Reading the config…", readFromCard)}>
          Read from card
        </button>
        <button data-action="defaults" disabled={working} onClick={loadDefaults}>
          Load defaults
        </button>
        <button
          class="primary"
          data-action="write"
          disabled={!c || working || broken}
          onClick={() =>
            void run("Writing the config…", async (conn) => {
              // the editor checks only after a pause in typing, so the file is checked once more
              if (check(config.value).some((p) => p.broken)) throw new Error("The firmware would read no setting of this file");
              await writeConfig(conn.link, config.value, (n) => progress(`Writing the config… ${n} of ${bytes} bytes`));
              return `${CONFIG_PATH} written and read back, ${bytes} bytes. The machine reads it at its next start`;
            })
          }
        >
          Write to card
        </button>
      </div>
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
        {marked.value > 0 && (
          <p class="muted" data-check="changed">
            {marked.value} lines differ from the text before
          </p>
        )}
        <p class="muted size">{bytes} bytes</p>
      </section>
    </div>
  );
}
