// A text file of the card in the editor, saved straight back onto the card. YAML is painted in the
// theme's colors. The machine config goes through the firmware's check and keeps a backup.
import { basicSetup } from "codemirror";
import { indentWithTab } from "@codemirror/commands";
import { yaml } from "@codemirror/lang-yaml";
import { EditorView, keymap } from "@codemirror/view";
import { signal } from "@preact/signals";
import { useEffect, useRef } from "preact/hooks";
import { CONFIG_PATH, upload, writeConfig } from "../../../../link/card-link";
import { editorColors } from "../../../editor-colors";
import { busy, configBroken, connection, run, status } from "../../connection";
import { isYaml } from "./kinds";

// the text on the card, which the editor's text is compared with
const saved = signal("");
const edited = signal(false);

// Writes a text file onto the card through a part file. The machine config keeps the one it replaces
// as its backup and is refused where the firmware would read no setting of it.
export async function saveText(path: string, text: string): Promise<void> {
  if (path === CONFIG_PATH && configBroken(text)) {
    status.value = { kind: "failed", text: `${path}: the firmware would read no setting of this file` };
    return;
  }
  await run(`Saving ${path}…`, async (c) => {
    if (path === CONFIG_PATH) await writeConfig(c.link, text);
    else await upload(c.link, path, new TextEncoder().encode(text));
    saved.value = text;
    edited.value = false;
    return `${path} saved`;
  });
}

export function TextView({ path, name, bytes }: { path: string; name: string; bytes: Uint8Array }) {
  const host = useRef<HTMLDivElement>(null);
  const view = useRef<EditorView | null>(null);
  useEffect(() => {
    const text = new TextDecoder().decode(bytes);
    saved.value = text;
    edited.value = false;
    const editor = new EditorView({
      doc: text,
      parent: host.current!,
      extensions: [
        basicSetup,
        keymap.of([
          indentWithTab,
          {
            key: "Mod-s",
            preventDefault: true,
            run: (v) => {
              void saveText(path, v.state.doc.toString());
              return true;
            },
          },
        ]),
        ...(isYaml(name) ? [yaml(), editorColors] : []),
        EditorView.updateListener.of((u) => {
          if (u.docChanged) edited.value = u.state.doc.toString() !== saved.value;
        }),
      ],
    });
    view.current = editor;
    return () => {
      editor.destroy();
      view.current = null;
    };
  }, [path, bytes]);
  const revert = () => {
    const v = view.current;
    if (v) v.dispatch({ changes: { from: 0, to: v.state.doc.length, insert: saved.value } });
  };
  return (
    <div class="file-text" data-view="text">
      <div class="file-tools">
        <button
          class="small"
          data-action="save"
          disabled={!edited.value || !connection.value || busy()}
          onClick={() => view.current && void saveText(path, view.current.state.doc.toString())}
        >
          Save
        </button>
        <button class="small" data-action="revert" disabled={!edited.value} onClick={revert}>
          Revert
        </button>
      </div>
      <div class="file-editor" ref={host} />
    </div>
  );
}
