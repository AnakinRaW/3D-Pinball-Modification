// The dialog of a new game: its title, where its folder lies, in games/ of the repository or in a
// folder of the computer the browser opens, the folder's name the title gives, and what it starts
// from, empty, the starter or a copy of another game's files. Create writes the files into the folder
// and opens the game on the Rules tab.
import { useEffect, useState } from "preact/hooks";
import type { LocalDir } from "../../../../link/transfer";
import { holds } from "../../../../model/folder-games";
import type { State } from "../../../../state";
import { folderPicker } from "../../../Games";
import { tab } from "../../state";
import { folderOf, newGameFiles, type Start } from "./recipes";
import { makeGame } from "./rules-state";

export function NewGame({ state, onClose }: { state: State; onClose: () => void }) {
  const [title, setTitle] = useState("");
  const [from, setFrom] = useState<"empty" | "starter" | "copy">("starter");
  const copies = state.games.value.filter((g) => g.source !== "firmware" && g.files);
  const [copy, setCopy] = useState(copies[0]?.key ?? "");
  // the folder that takes the game's folder, null for the repository's games/
  const [parent, setParent] = useState<LocalDir | null>(null);
  const [inParent, setInParent] = useState(false);
  const id = folderOf(title);
  useEffect(() => {
    let live = true;
    setInParent(false);
    if (parent && id) void holds(parent, id).then((h) => live && setInParent(h));
    return () => {
      live = false;
    };
  }, [parent, id]);
  const taken = parent ? inParent : state.games.value.some((g) => g.source === "repo" && g.id === id);
  const pickParent = async () => {
    const pick = folderPicker();
    if (!pick) return;
    try {
      setParent(await pick({ mode: "readwrite" }));
    } catch {
      // the picker was closed without a folder
    }
  };
  const create = async () => {
    const source = copies.find((g) => g.key === copy);
    const start: Start = from === "copy" && source?.files ? { kind: "copy", files: source.files } : from === "empty" ? { kind: "empty" } : { kind: "starter" };
    const folder = parent ? await parent.getDirectoryHandle(id, { create: true }) : undefined;
    void makeGame(state, id, newGameFiles(title.trim(), start), fetch, folder);
    tab.value = "rules";
    onClose();
  };
  return (
    <>
      <div class="rules-shade" onClick={onClose} />
      <div class="rules-dialog" role="dialog" data-dialog="new-game">
        <h3>New game</h3>
        <div class="rules-form">
          <label>Title</label>
          <input class="rules-in" value={title} autoFocus onInput={(e) => setTitle((e.target as HTMLInputElement).value)} />
          <label>Place</label>
          <span class="rules-seg small">
            <button class={parent ? "" : "on"} data-place="repo" onClick={() => setParent(null)}>
              Repository
            </button>
            <button class={parent ? "on" : ""} data-place="folder" disabled={!folderPicker()} onClick={() => void pickParent()}>
              Folder…
            </button>
          </span>
          <label>Folder</label>
          <span class={`rules-in code muted${taken ? " taken" : ""}`} data-folder-shown>
            {parent ? parent.name : "games"}/{id}
          </span>
        </div>
        <div class="rules-head">Start from</div>
        <div class="rules-tiles">
          <button class={`rules-tile${from === "empty" ? " on" : ""}`} data-start="empty" onClick={() => setFrom("empty")}>
            <b>Empty</b>
            <span>base</span>
          </button>
          <button class={`rules-tile${from === "starter" ? " on" : ""}`} data-start="starter" onClick={() => setFrom("starter")}>
            <b>Starter</b>
            <span>base · ball_save · bonus</span>
          </button>
          <div class={`rules-tile${from === "copy" ? " on" : ""}`} data-start="copy" onClick={() => setFrom("copy")}>
            <b>Copy</b>
            <select value={copy} onChange={(e) => setCopy((e.target as HTMLSelectElement).value)}>
              {copies.map((g) => (
                <option key={g.key} value={g.key}>
                  {g.title}
                </option>
              ))}
            </select>
          </div>
        </div>
        <div class="rules-buttons">
          <button onClick={onClose}>Cancel</button>
          <button class="primary" data-action="create-game" disabled={!id || taken || (from === "copy" && !copy)} onClick={() => void create()}>
            Create
          </button>
        </div>
      </div>
    </>
  );
}
