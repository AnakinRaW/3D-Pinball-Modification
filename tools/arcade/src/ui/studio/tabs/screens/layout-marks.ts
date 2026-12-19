// The marks the layout editor sets on a file's values: a widget's kind and a value that is one of
// its key's choices, such as a font, take the color of choices, and a color of the palette shows a
// swatch before its name.
import type { Range } from "@codemirror/state";
import { Decoration, ViewPlugin, WidgetType, type DecorationSet, type EditorView, type ViewUpdate } from "@codemirror/view";

// a key's value on a line: in a block, after "- ", or inside a flow mapping
const PAIR = /(^\s*-?\s*|[{,]\s*)([\w-]+)\s*:\s*([\w%-]+)(?=\s*(?:[,}#]|$))/g;
// a widget's kind, the key a list item opens with or the one under template
const KIND = /^(\s*-\s*|\s{2})([\w-]+)\s*:/;

class Swatch extends WidgetType {
  constructor(readonly rgb: string) {
    super();
  }

  eq(other: Swatch): boolean {
    return other.rgb === this.rgb;
  }

  toDOM(): HTMLElement {
    const dom = document.createElement("span");
    dom.className = "cm-layout-swatch";
    dom.style.background = this.rgb;
    return dom;
  }
}

const CHOICE = Decoration.mark({ class: "cm-layout-choice" });

// Marks the choices and the colors on the lines in view.
function marksOf(view: EditorView, choices: Map<string, Set<string>>, colorKeys: Set<string>, colors: Record<string, string>, kinds: Set<string>): DecorationSet {
  const out: Range<Decoration>[] = [];
  const templated = /^template:/m.test(view.state.doc.toString());
  for (const { from, to } of view.visibleRanges) {
    for (let pos = from; pos <= to; ) {
      const line = view.state.doc.lineAt(pos);
      const text = line.text.replace(/\s#.*$/, "");
      const kind = KIND.exec(text);
      if (kind && kinds.has(kind[2]!) && (kind[1]!.includes("-") || templated)) {
        const start = line.from + kind[1]!.length;
        out.push(CHOICE.range(start, start + kind[2]!.length));
      }
      for (const m of text.matchAll(PAIR)) {
        const [, , key, value] = m;
        const start = line.from + m.index + m[0].length - value!.length;
        if (colorKeys.has(key!) && colors[value!]) {
          out.push(Decoration.widget({ widget: new Swatch(colors[value!]!), side: -1 }).range(start));
        }
        if (choices.get(key!)?.has(value!)) out.push(CHOICE.range(start, start + value!.length));
      }
      pos = line.to + 1;
    }
  }
  return Decoration.set(out, true);
}

// The editor extension that sets the marks, from the keys' choices, the keys that take a color, the
// palette's colors by name and the kinds of widgets.
export function layoutMarks(choices: Map<string, Set<string>>, colorKeys: Set<string>, colors: Record<string, string>, kinds: Set<string>) {
  return ViewPlugin.fromClass(
    class {
      decorations: DecorationSet;

      constructor(view: EditorView) {
        this.decorations = marksOf(view, choices, colorKeys, colors, kinds);
      }

      update(u: ViewUpdate) {
        if (u.docChanged || u.viewportChanged) this.decorations = marksOf(u.view, choices, colorKeys, colors, kinds);
      }
    },
    { decorations: (v) => v.decorations },
  );
}
