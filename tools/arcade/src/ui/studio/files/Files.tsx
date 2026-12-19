// The open game's files, below the left panel of every tab, and the picked picture, sound or video
// in a card over the stage, in the viewer the Machine page shows the card's files in. A picture, a sound or a video dropped anywhere on the
// studio, or picked with + File, becomes the game's file as tools/picture.py and the ffmpeg commands
// of assets/media.md would make it. A text file opens in the tab that edits it.
import { useEffect, useRef, useState } from "preact/hooks";
import { tab } from "../state";
import { workspace, type Workspace } from "../tabs/rules/workspace";
import { shown } from "../tabs/rules/check";
import { Mark } from "../tabs/rules/Mark";
import { fileView, openFile } from "../tabs/rules/rules-state";
import { slideNameOf } from "../tabs/screens/game-slides";
import { hasLayouts, showLayout } from "../tabs/screens/layouts";
import { studio } from "../tabs/lights/Lights";
import { formatBytes } from "../../../link/card-link";
import { sizeOfVideo } from "../../../media/video";
import { MediaView, type MediaFile } from "../../viewer/MediaView";
import { PictureView } from "../../viewer/PictureView";
import { assetBytes, assetsChanged, assetUrl, madeSize, removeAsset } from "./game-assets";
import { dismiss, dropFiles, dropped, filesHeight, filesOpen, foldedFolders, foldFolder, pickedFile, setFilesHeight, showFiles, treeOf } from "./files-state";
import "./files.css";

const TEXT = /\.(?:yml|lights)$/;

// Opens a text file in the tab that edits it: a slide in Screens, every other in Rules, as its text
// where Rules has no form for it.
function openText(w: Workspace, path: string): void {
  const slide = slideNameOf(w.id, path);
  if (slide) {
    const module = studio.lights.value;
    if (hasLayouts(module)) showLayout(module, slide);
    tab.value = "screens";
    return;
  }
  openFile(path);
  if (!(path === "game.yml" || /^(?:modes|templates)\//.test(path))) fileView.value = "text";
  tab.value = "rules";
}

export type DropHandlers = Pick<preact.JSX.HTMLAttributes<HTMLElement>, "onDragOver" | "onDragLeave" | "onDrop">;

// Takes files dropped anywhere on an element, and tells while some are held over it. A drag inside
// the page carries no files and passes.
export function useFileDrop(): [boolean, DropHandlers] {
  const [over, setOver] = useState(false);
  return [
    over,
    {
      onDragOver: (e) => {
        if (!e.dataTransfer?.types.includes("Files") || !workspace.value) return;
        e.preventDefault();
        setOver(true);
      },
      onDragLeave: (e) => {
        if (!(e.currentTarget as HTMLElement).contains(e.relatedTarget as Node | null)) setOver(false);
      },
      onDrop: (e) => {
        if (!e.dataTransfer?.types.includes("Files") || !workspace.value) return;
        e.preventDefault();
        setOver(false);
        const files = [...(e.dataTransfer.files ?? [])];
        if (files.length) void dropFiles(files);
      },
    },
  ];
}

// the room the left panel's list keeps above the drawer, px
const LIST_MIN_PX = 120;

// The top edge of the unfolded drawer, which a drag moves up and down.
function HeightBar() {
  const start = (e: MouseEvent) => {
    e.preventDefault();
    const drawer = (e.currentTarget as HTMLElement).parentElement!;
    const room = (drawer.parentElement?.clientHeight || window.innerHeight) - LIST_MIN_PX;
    const y0 = e.clientY;
    const h0 = filesHeight.value;
    const move = (m: MouseEvent) => setFilesHeight(h0 - (m.clientY - y0), room);
    const end = () => {
      window.removeEventListener("mousemove", move);
      window.removeEventListener("mouseup", end);
      document.body.classList.remove("dragging-rows");
    };
    document.body.classList.add("dragging-rows");
    window.addEventListener("mousemove", move);
    window.addEventListener("mouseup", end);
  };
  return <div class="files-height" data-splitter="files" role="separator" aria-orientation="horizontal" onMouseDown={start} />;
}

export function FilesDrawer() {
  const input = useRef<HTMLInputElement>(null);
  const w = workspace.value;
  if (!w) return null;
  const open = filesOpen.value;
  const paths = [...new Set([...Object.keys(w.files), ...w.assets])];
  const { top, folders } = treeOf(paths);
  const problems = shown.value;
  const marksOf = (path: string) => (TEXT.test(path) ? problems.filter((p) => p.file === path) : []);
  const row = (path: string, label: string, sub: boolean) => (
    <button
      key={path}
      class={`files-row${pickedFile.value === path ? " selected" : ""}${sub ? " sub" : ""}`}
      data-file={path}
      onClick={() => (TEXT.test(path) ? openText(w, path) : (pickedFile.value = path))}
    >
      <span class="grow">{label}</span>
      <Mark list={marksOf(path)} />
    </button>
  );
  const folded = foldedFolders.value;
  return (
    <section class={`files-drawer${open ? " open" : ""}`} style={open ? { height: `${filesHeight.value}px` } : undefined}>
      {open && <HeightBar />}
      <div class="files-bar">
        <button class="files-toggle" data-action="toggle-files" aria-expanded={open} onClick={() => showFiles(!open)}>
          <span class="chevron">{open ? "▾" : "▸"}</span> Files <span class="num">{paths.length}</span>
        </button>
        <button class="small" data-action="add-file" onClick={() => input.current?.click()}>
          + File
        </button>
        <input
          ref={input}
          type="file"
          multiple
          accept="image/*,audio/*,video/*"
          hidden
          onChange={(e) => {
            const el = e.currentTarget as HTMLInputElement;
            const files = [...(el.files ?? [])];
            el.value = "";
            if (files.length) void dropFiles(files);
          }}
        />
      </div>
      {open && (
        <div class="files-tree">
          {dropped.value.map((d) => (
            <div key={d.id} class={`files-dropped${d.error ? " error" : ""}`} data-dropped={d.name} title={d.error ?? undefined}>
              <span class="grow">{d.name}</span>
              {d.error ? (
                <button class="files-x" onClick={() => dismiss(d.id)}>
                  ×
                </button>
              ) : (
                <span class="num">{Math.round(d.done * 100)} %</span>
              )}
            </div>
          ))}
          {top.map((p) => row(p, p, false))}
          {folders.map(([folder, files]) => (
            <div key={folder} class="files-folder" data-folder={folder}>
              <button class="files-head" data-action="fold-folder" aria-expanded={!folded.includes(folder)} onClick={() => foldFolder(folder)}>
                <span class="chevron">{folded.includes(folder) ? "▸" : "▾"}</span>
                <span class="grow">{folder}/</span>
                {folded.includes(folder) && <Mark list={files.flatMap(marksOf)} />}
              </button>
              {!folded.includes(folder) && files.map((p) => row(p, p.slice(folder.length + 1), true))}
            </div>
          ))}
        </div>
      )}
    </section>
  );
}

// A video's sound, as the machine pairs them: video/<name>.rgb plays with audio/<name>.wav.
function useSound(w: Workspace, path: string): Uint8Array | null {
  const [sound, setSound] = useState<Uint8Array | null>(null);
  const m = /^video\/(.+)\.rgb$/.exec(path);
  const soundPath = m ? `audio/${m[1]}.wav` : null;
  const has = soundPath !== null && w.assets.includes(soundPath);
  useEffect(() => {
    setSound(null);
    if (!has) return;
    let live = true;
    void assetBytes(w, soundPath!).then((b) => live && setSound(b));
    return () => {
      live = false;
    };
  }, [w.key, path, has]);
  return sound;
}

// A sound or a video of the game, whole, in the viewer the Machine page plays the card's in.
function Media({ w, path, bytes }: { w: Workspace; path: string; bytes: Uint8Array }) {
  const video = /\.rgb$/.test(path);
  const sound = useSound(w, path);
  const slides = Object.entries(w.files)
    .filter(([p]) => p.startsWith("slides/"))
    .map(([, t]) => t);
  const file: MediaFile = { path, kind: video ? "video" : "audio", bytes: bytes.length, buffer: bytes, arrived: bytes.length, rate: 0, sound: video ? sound : null };
  return <MediaView key={`${path}:${sound ? "sound" : ""}`} file={file} frameSize={video ? sizeOfVideo(path, bytes.length, slides, madeSize(w, path)) : null} />;
}

// Loads the bytes of the picked file, again after it changed.
function useBytes(w: Workspace | null, path: string | null): Uint8Array | null | undefined {
  const [bytes, setBytes] = useState<Uint8Array | null | undefined>(undefined);
  const changed = assetsChanged.value;
  useEffect(() => {
    setBytes(undefined);
    if (!w || !path || TEXT.test(path)) return;
    let live = true;
    void assetBytes(w, path).then((b) => live && setBytes(b));
    return () => {
      live = false;
    };
  }, [w?.key, path, changed]);
  return bytes;
}

// The picked file as the machine shows or plays it.
function body(w: Workspace, path: string, bytes: Uint8Array | null | undefined): preact.ComponentChildren {
  if (bytes === null) return <div class="files-empty error">?</div>;
  if (bytes === undefined) return null;
  if (/\.img$/.test(path)) return <PictureView bytes={bytes} />;
  if (/\.(?:png|jpe?g|webp)$/.test(path)) return <img class="files-source" src={assetUrl(w, path) ?? ""} />;
  if (/\.(?:wav|rgb)$/.test(path)) return <Media w={w} path={path} bytes={bytes} />;
  return null;
}

// The picked file in a card over the stage, which × or Escape closes.
export function FilePreview() {
  const w = workspace.value;
  const path = pickedFile.value;
  const bytes = useBytes(w, path);
  useEffect(() => {
    if (!path) return;
    const close = (e: KeyboardEvent) => {
      if (e.key === "Escape") pickedFile.value = null;
    };
    document.addEventListener("keydown", close);
    return () => document.removeEventListener("keydown", close);
  }, [path]);
  if (!w || !path) return null;
  const asset = w.assets.includes(path);
  const url = asset ? assetUrl(w, path) : null;
  return (
    <div class="files-preview" data-preview={path}>
      <div class="files-preview-bar">
        <span class="files-path">{path}</span>
        {bytes && (
          <span class="file-figure" data-figure="bytes">
            {formatBytes(bytes.length)}
          </span>
        )}
        {url && (
          <button
            class="small"
            data-action="download-file"
            onClick={() => {
              const a = document.createElement("a");
              a.href = url;
              a.download = path.split("/").pop()!;
              a.click();
            }}
          >
            Download
          </button>
        )}
        {asset && (
          <button
            class="small danger"
            data-action="remove-file"
            onClick={async () => {
              await removeAsset(path);
              pickedFile.value = null;
            }}
          >
            Delete
          </button>
        )}
        <button class="small files-x" data-action="close-preview" onClick={() => (pickedFile.value = null)}>
          ×
        </button>
      </div>
      <div class="files-preview-body">{body(w, path, bytes)}</div>
    </div>
  );
}
