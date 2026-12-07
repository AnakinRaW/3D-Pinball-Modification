// The open show's YAML beside the timeline, with the show player's mistakes at their lines. The text
// and the timeline edit the same file: typing reads the file into the player again, and an edit of
// the timeline or of the properties enters the text as a change of the characters it touches. Undo
// and Redo take the file's history, the same as the left panel's buttons.
import { effect } from "@preact/signals";
import { basicSetup } from "codemirror";
import { indentWithTab } from "@codemirror/commands";
import { yaml } from "@codemirror/lang-yaml";
import { indentUnit } from "@codemirror/language";
import { linter, lintGutter, type Diagnostic } from "@codemirror/lint";
import { Annotation, Prec } from "@codemirror/state";
import { EditorView, keymap } from "@codemirror/view";
import { useEffect, useRef } from "preact/hooks";
import { editorColors } from "../../../editor-colors";
import { editorPx, useEditorZoom } from "../../editor-zoom";
import { changeBetween, stepOffset } from "./show-edit";
import { openShow, redoShow, selectedStep, setShowText, showInfo, showTexts, undoShow } from "./show-state";

// marks a change that came from the file's text, which the editor only follows
const following = Annotation.define<boolean>();

// The player's mistakes at their places in the text.
function diagnostics(view: EditorView): Diagnostic[] {
  const doc = view.state.doc;
  return (showInfo.value?.problems ?? []).map((p) => {
    const line = doc.line(Math.min(Math.max(p.line, 1), doc.lines));
    const from = Math.min(line.from + Math.max(p.column - 1, 0), line.to);
    return { from, to: Math.max(from, line.to), severity: "error", message: p.text };
  });
}

export function ShowText() {
  const host = useRef<HTMLDivElement>(null);
  useEditorZoom(host);
  const name = openShow.value;
  useEffect(() => {
    if (name === null) return;
    const history = (run: () => void) => () => {
      run();
      return true;
    };
    const view = new EditorView({
      parent: host.current!,
      doc: showTexts.value[name] ?? "",
      extensions: [
        Prec.highest(
          keymap.of([
            { key: "Mod-z", run: history(undoShow) },
            { key: "Mod-y", run: history(redoShow) },
            { key: "Mod-Shift-z", run: history(redoShow) },
          ]),
        ),
        basicSetup,
        editorColors,
        keymap.of([indentWithTab]),
        indentUnit.of("  "),
        yaml(),
        lintGutter(),
        linter(diagnostics, { delay: 100 }),
        EditorView.updateListener.of((u) => {
          if (u.docChanged && !u.transactions.some((t) => t.annotation(following))) setShowText(name, u.state.doc.toString(), "typed");
        }),
      ],
    });
    // the editor follows every change the file's text takes elsewhere
    const stopText = effect(() => {
      const text = showTexts.value[name];
      const doc = view.state.doc.toString();
      if (text !== undefined && text !== doc) view.dispatch({ changes: changeBetween(doc, text), annotations: following.of(true) });
    });
    // the cursor goes to the step picked
    const stopStep = effect(() => {
      const at = selectedStep.value === null ? null : stepOffset(showTexts.value[name] ?? "", selectedStep.value);
      if (at === null || view.hasFocus) return;
      const pos = Math.min(at, view.state.doc.length);
      view.dispatch({ selection: { anchor: pos }, effects: EditorView.scrollIntoView(pos, { y: "center" }), annotations: following.of(true) });
    });
    return () => {
      stopText();
      stopStep();
      view.destroy();
    };
  }, [name]);
  return <div class="config-editor lights-text" ref={host} data-editor="lights" style={{ "--editor-px": `${editorPx.value}px` }} />;
}
