// The files of the Teensy's card. Files and folders dropped from the computer go onto the card, and
// the download saves the picked ones on the computer. A click on a file opens it beside the list:
// text in the editor, a picture of the screen, a sound or a video, read straight from the card.
import { signal } from "@preact/signals";
import { useEffect } from "preact/hooks";
import { CONFIG_PATH, deleteEntries, formatBytes, joinPath, type CardEntry } from "../../../link/card-link";
import { copyFromCard, copyToCard, type LocalDir, type LocalFile, type LocalHandle } from "../../../link/transfer";
import { busy, cardChanged, configBroken, connection, noCard, progress, run } from "../connection";
import { opened, openFile } from "./Files/opened";
import { Viewer } from "./Files/Viewer";

const cardDir = signal("/");
const cardList = signal<CardEntry[]>([]);
const cardPicked = signal<string[]>([]);
const dropping = signal(false);

type DirPicker = (options: { mode: "readwrite" }) => Promise<LocalDir>;
type SavePicker = (options: { suggestedName: string }) => Promise<LocalFile>;
const dirPicker = (): DirPicker | undefined => (globalThis as { showDirectoryPicker?: DirPicker }).showDirectoryPicker;
const savePicker = (): SavePicker | undefined => (globalThis as { showSaveFilePicker?: SavePicker }).showSaveFilePicker;

const files = (n: number) => (n === 1 ? "1 file" : `${n} files`);

const step = (file: string, done: number, total: number) => progress(`${file}  ${formatBytes(done)} of ${formatBytes(total)}`);

async function readCard() {
  const c = connection.value;
  if (!c || busy()) return;
  try {
    cardList.value = await c.link.list(cardDir.value);
  } catch {
    cardDir.value = "/";
    cardList.value = await c.link.list("/");
  }
  cardPicked.value = [];
}

// The selection after a click: the row alone, or the row toggled with Ctrl.
function pickRow(picked: string[], name: string, e: MouseEvent): string[] {
  if (!e.ctrlKey && !e.metaKey) return [name];
  return picked.includes(name) ? picked.filter((n) => n !== name) : [...picked, name];
}

// Gets the files and folders dropped from the computer. The handles have to be asked for before
// the drop event ends.
function droppedHandles(e: DragEvent): Promise<LocalHandle[]> {
  const items = [...(e.dataTransfer?.items ?? [])].filter((i) => i.kind === "file");
  return Promise.all(
    items.map(async (item): Promise<LocalHandle | null> => {
      const asHandle = (item as { getAsFileSystemHandle?: () => Promise<LocalHandle | null> }).getAsFileSystemHandle;
      if (asHandle) return asHandle.call(item);
      const file = item.getAsFile();
      if (!file) return null;
      const local: LocalFile = {
        kind: "file",
        name: file.name,
        getFile: async () => file,
        createWritable: () => Promise.reject(new Error(`${file.name} is read only`)),
      };
      return local;
    }),
  ).then((hs) => hs.filter((h): h is LocalHandle => h !== null));
}

function refuseOnCard(path: string, data: Uint8Array): string | null {
  if (path === CONFIG_PATH && configBroken(new TextDecoder().decode(data))) return "the firmware would read no setting of this file";
  return null;
}

function dropOnCard(e: DragEvent) {
  e.preventDefault();
  dropping.value = false;
  if (!connection.value) return;
  const handles = droppedHandles(e);
  const dir = cardDir.value;
  void run("Copying onto the card…", async (c) => {
    const written = await copyToCard(c.link, dir, await handles, step, refuseOnCard);
    return `${files(written.length)} copied onto the card`;
  }).then(readCard);
}

// Saves the picked entries on the computer: a single file where the save dialog puts it, anything
// else into a folder the folder dialog picks.
async function download() {
  const entries = cardList.value.filter((e) => cardPicked.value.includes(e.name));
  if (entries.length === 0) return;
  const dir = cardDir.value;
  const single = entries.length === 1 && !entries[0].dir ? entries[0] : null;
  const save = savePicker();
  const pickDir = dirPicker();
  let target: LocalFile | LocalDir;
  try {
    if (single && save) target = await save({ suggestedName: single.name });
    else if (pickDir) target = await pickDir({ mode: "readwrite" });
    else return;
  } catch {
    // the dialog was closed without a place
    return;
  }
  await run("Copying from the card…", async (c) => {
    if (target.kind === "file") {
      progress(`${single!.name}  0 B of ${formatBytes(single!.bytes)}`);
      const data = await c.link.get(joinPath(dir, single!.name));
      const out = await target.createWritable();
      await out.write(data);
      await out.close();
      return `${single!.name} saved, ${formatBytes(data.length)}`;
    }
    const written = await copyFromCard(c.link, dir, entries, target, step);
    return `${files(written.length)} saved in ${target.name}`;
  });
}

// Deletes the picked entries after the person confirms, a folder with everything below it.
async function deletePicked() {
  const entries = cardList.value.filter((e) => cardPicked.value.includes(e.name));
  if (entries.length === 0) return;
  const names = entries.map((e) => (e.dir ? `${e.name}/` : e.name)).join(", ");
  if (!confirm(`Delete ${names} from the card? This cannot be undone.`)) return;
  const dir = cardDir.value;
  await run("Deleting…", async (c) => {
    const gone = await deleteEntries(c.link, dir, entries, (path) => progress(`Deleting ${path}`));
    return `${files(gone)} deleted`;
  });
  await readCard();
}

function Crumbs({ parts, onPick }: { parts: string[]; onPick: (depth: number) => void }) {
  return (
    <nav class="crumbs">
      {parts.map((p, i) => (
        <button key={i} class="crumb" onClick={() => onPick(i)}>
          {p}
        </button>
      ))}
    </nav>
  );
}

export function FilesPage() {
  const c = connection.value;
  const changed = cardChanged.value;
  useEffect(() => {
    if (c) void readCard();
    else cardList.value = [];
  }, [c, changed]);
  const dir = cardDir.value;
  const parts = dir === "/" ? [] : dir.slice(1).split("/");
  const working = busy();
  const open = (path: string) => {
    cardDir.value = path;
    void readCard();
  };
  const show = (e: CardEntry) => {
    if (c && opened.peek()?.path !== joinPath(dir, e.name)) void openFile(c.link, dir, e);
  };
  return (
    <div class={`files-page${opened.value ? " with-file" : ""}`}>
      <section
        class={`pane card-files${dropping.value ? " dropping" : ""}`}
        data-pane="card"
        onDragOver={(e) => {
          e.preventDefault();
          if (e.dataTransfer) e.dataTransfer.dropEffect = "copy";
          dropping.value = !!c;
        }}
        onDragLeave={() => (dropping.value = false)}
        onDrop={dropOnCard}
      >
        <header class="pane-head">
          <Crumbs parts={["/", ...parts]} onPick={(i) => open(i === 0 ? "/" : `/${parts.slice(0, i).join("/")}`)} />
          <button
            class="small"
            data-action="download"
            disabled={!c || working || cardPicked.value.length === 0 || !(savePicker() || dirPicker())}
            onClick={() => void download()}
          >
            Download
          </button>
          <button
            class="small"
            data-action="delete"
            disabled={!c || working || cardPicked.value.length === 0}
            onClick={() => void deletePicked()}
          >
            Delete
          </button>
        </header>
        {!c ? (
          <p class="muted pane-empty">{noCard()}</p>
        ) : (
          <ul class="rows">
            {cardList.value.map((e) => (
              <li
                key={e.name}
                class={`row${cardPicked.value.includes(e.name) ? " picked" : ""}${opened.value?.path === joinPath(dir, e.name) ? " open" : ""}`}
                data-entry={e.name}
                onClick={(ev) => {
                  cardPicked.value = pickRow(cardPicked.value, e.name, ev);
                  if (!e.dir && !ev.ctrlKey && !ev.metaKey) show(e);
                }}
                onDblClick={() => {
                  if (e.dir) open(joinPath(dir, e.name));
                }}
              >
                <span class={`icon ${e.dir ? "dir" : "file"}`} />
                <span class="name">{e.name}</span>
                <span class="bytes">{e.dir ? "" : formatBytes(e.bytes)}</span>
              </li>
            ))}
          </ul>
        )}
      </section>
      <Viewer />
    </div>
  );
}
