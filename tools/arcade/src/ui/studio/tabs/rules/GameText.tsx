// A file of the game as YAML text, which every file opens as at any time. The editor completes the
// events, commands, shots, lamps and files the game and the machine name, marks each mistake in red
// and each warning in amber at its place, and offers the repair of a misspelled name and the
// acceptance of a warning in the tip. Typing changes the working copy, which the check, the Flow and
// the form follow. The lines of a handler the trace picked stand lit, with the run's values beside
// them.
import { effect, untracked } from "@preact/signals";
import { basicSetup } from "codemirror";
import { autocompletion, type CompletionContext, type CompletionResult } from "@codemirror/autocomplete";
import { indentWithTab } from "@codemirror/commands";
import { yaml } from "@codemirror/lang-yaml";
import { indentUnit } from "@codemirror/language";
import { lintGutter, setDiagnostics, type Diagnostic } from "@codemirror/lint";
import { Annotation, Prec, RangeSetBuilder, StateEffect, StateField } from "@codemirror/state";
import { Decoration, EditorView, keymap, WidgetType, type DecorationSet } from "@codemirror/view";
import { useEffect, useRef } from "preact/hooks";
import { editorColors } from "../../../editor-colors";
import { editorPx, useEditorZoom } from "../../editor-zoom";
import { changeBetween } from "../lights/show-edit";
import { accept, applyFix, fixOf, quotedOf, severityOf, shown } from "./check";
import { jump, names, openEntry } from "./rules-state";
import { optionsAt } from "./names";
import { setFile, workspace, undo, redo } from "./workspace";
import { pathAt, placeOf } from "./yaml-edit";
import { fired } from "./trace-state";

// marks a change that came from the working copy, which the editor only follows
const following = Annotation.define<boolean>();

// the lines a trace step lit, and the values beside them, by line number from 1
export interface LineMarks {
  lit: number[];
  values: Map<number, string>;
}
const setMarks = StateEffect.define<LineMarks>();

class ValueWidget extends WidgetType {
  constructor(readonly text: string) {
    super();
  }
  eq(other: ValueWidget) {
    return other.text === this.text;
  }
  toDOM() {
    const span = document.createElement("span");
    span.className = "rules-ival";
    span.textContent = this.text;
    return span;
  }
}

const lineMarks = StateField.define<DecorationSet>({
  create: () => Decoration.none,
  update(set, tr) {
    let next = set.map(tr.changes);
    for (const e of tr.effects) {
      if (!e.is(setMarks)) continue;
      const b = new RangeSetBuilder<Decoration>();
      const doc = tr.state.doc;
      const lines = [...new Set([...e.value.lit, ...e.value.values.keys()])].filter((n) => n >= 1 && n <= doc.lines).sort((a, c) => a - c);
      for (const n of lines) {
        const line = doc.line(n);
        if (e.value.lit.includes(n)) b.add(line.from, line.from, Decoration.line({ class: "rules-fired" }));
        const value = e.value.values.get(n);
        if (value) b.add(line.to, line.to, Decoration.widget({ widget: new ValueWidget(value), side: 1 }));
      }
      next = b.finish();
    }
    return next;
  },
  provide: (f) => EditorView.decorations.from(f),
});

// The check's problems of a file at their places, with the repair and the acceptance as the tip's
// buttons.
function diagnosticsOf(path: string, view: EditorView): Diagnostic[] {
  const doc = view.state.doc;
  const w = workspace.value;
  const n = names.value;
  const all = [...n.modes, ...n.shots, ...n.shotGroups, ...n.audio, ...n.slides, ...n.lights, ...n.variables, ...n.lamps, ...n.objects.map((o) => o.name)];
  return shown.value
    .filter((p) => p.file === path)
    .map((p) => {
      const line = doc.line(Math.min(Math.max(p.line, 1), doc.lines));
      const from = Math.min(line.from + Math.max(p.column - 1, 0), line.to);
      const quoted = quotedOf(p, line.text);
      const at = quoted ? line.text.indexOf(quoted, from - line.from) : -1;
      const start = at >= 0 ? line.from + at : from;
      const end = at >= 0 ? start + quoted!.length : line.to;
      const fix = fixOf(p, all, line.text);
      const actions = [];
      if (fix) {
        actions.push({
          name: fix.right,
          apply: () => {
            const text = workspace.value?.files[path];
            if (text !== undefined) setFile(path, applyFix(text, p, fix));
          },
        });
      }
      if (severityOf(p) === "warning" && w) actions.push({ name: "Accept", apply: () => accept(w.id, p) });
      return {
        from: start,
        to: Math.max(start + 1, end),
        severity: severityOf(p),
        message: p.line > 0 ? `${p.file}:${p.line}:${p.column}\n${p.text}` : p.text,
        actions,
      } satisfies Diagnostic;
    });
}

// The completions at the cursor, from the names of the game and the machine.
function completeFor(path: string) {
  return (ctx: CompletionContext): CompletionResult | null => {
    const found = optionsAt(names.value, path, ctx.state.doc.toString(), ctx.pos);
    if (!found || (found.from === ctx.pos && !ctx.explicit && !/[\s.:[,-]$/.test(ctx.state.sliceDoc(ctx.pos - 1, ctx.pos)))) return null;
    return { from: found.from, options: found.options.map((o) => ({ label: o.label, type: o.kind === "command" ? "keyword" : "variable", detail: o.kind })), validFor: /^[\w.:]*$/ };
  };
}

export function GameText({ path }: { path: string }) {
  const host = useRef<HTMLDivElement>(null);
  useEditorZoom(host);
  useEffect(() => {
    const history = (run: () => unknown) => () => {
      run();
      return true;
    };
    const view = new EditorView({
      parent: host.current!,
      doc: workspace.value?.files[path] ?? "",
      extensions: [
        Prec.highest(
          keymap.of([
            { key: "Mod-z", run: history(undo) },
            { key: "Mod-y", run: history(redo) },
            { key: "Mod-Shift-z", run: history(redo) },
          ]),
        ),
        basicSetup,
        editorColors,
        keymap.of([indentWithTab]),
        indentUnit.of("  "),
        yaml(),
        EditorView.lineWrapping,
        lintGutter(),
        autocompletion({ override: [completeFor(path)], activateOnTyping: true }),
        lineMarks,
        EditorView.updateListener.of((u) => {
          if (u.docChanged && !u.transactions.some((t) => t.annotation(following))) setFile(path, u.state.doc.toString(), "typed");
          // the cursor picks the entry it stands in, which the tree and the Flow follow
          if (u.selectionSet && u.view.hasFocus) openEntry.value = pathAt(u.state.doc.toString(), u.state.selection.main.head);
        }),
      ],
    });
    // the editor follows every change the working copy takes elsewhere
    const stopText = effect(() => {
      const text = workspace.value?.files[path];
      const doc = view.state.doc.toString();
      if (text !== undefined && text !== doc) view.dispatch({ changes: changeBetween(doc, text), annotations: following.of(true) });
    });
    // the check's result redraws the marks
    // The marks are set from the check's result, which follows each change, and the editor maps them
    // through the typing until the next result.
    const stopProblems = effect(() => {
      void shown.value;
      untracked(() => view.dispatch(setDiagnostics(view.state, diagnosticsOf(path, view))));
    });
    // the cursor goes to the line a problem or a trace step names, or to the entry picked elsewhere
    const stopJump = effect(() => {
      const j = jump.value;
      if (!j || j.path !== path) return;
      const doc = view.state.doc;
      const line = doc.line(Math.min(Math.max(j.line, 1), doc.lines));
      const pos = Math.min(line.from + Math.max(j.column - 1, 0), line.to);
      view.dispatch({ selection: { anchor: pos }, effects: EditorView.scrollIntoView(pos, { y: "center" }), annotations: following.of(true) });
    });
    const stopEntry = effect(() => {
      const entry = openEntry.value;
      if (view.hasFocus || entry.length === 0) return;
      const at = placeOf(view.state.doc.toString(), entry);
      if (!at) return;
      view.dispatch({ selection: { anchor: at.offset }, effects: EditorView.scrollIntoView(at.offset, { y: "center" }), annotations: following.of(true) });
    });
    const stopMarks = effect(() => {
      const marks = fired.value?.path === path ? fired.value : { lit: [], values: new Map<number, string>() };
      view.dispatch({ effects: setMarks.of(marks), annotations: following.of(true) });
    });
    return () => {
      stopText();
      stopProblems();
      stopJump();
      stopEntry();
      stopMarks();
      view.destroy();
    };
  }, [path]);
  return <div class="config-editor rules-text" ref={host} data-editor="rules" data-path={path} style={{ "--editor-px": `${editorPx.value}px` }} />;
}
