// @vitest-environment jsdom
// The game's files below every tab's left column: their tree, the files dropped onto the studio turned
// into the game's files, written through the dev server for a game of the repository, and the picked
// file's picture, sound or video in a card with what it holds.
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { encodePicture } from "../src/media/picture";
import { wavOf } from "../src/media/sound";
import { frameBytes } from "../src/media/video";
import { tab } from "../src/ui/studio/state";
import { fileView, openPath } from "../src/ui/studio/tabs/rules/rules-state";
import { createWorkspace, setFile, workspace } from "../src/ui/studio/tabs/rules/workspace";
import { assetBytes, putAsset, removeAsset } from "../src/ui/studio/files/game-assets";
import { dropFiles, dropped, filesHeight, filesOpen, FILES_MIN_PX, foldedFolders, pickedFile, showFiles, treeOf } from "../src/ui/studio/files/files-state";
import { checked } from "../src/ui/studio/tabs/rules/check";
import { FilePreview, FilesDrawer } from "../src/ui/studio/files/Files";

const memory = () => {
  const items = new Map<string, string>();
  return { getItem: (k: string) => items.get(k) ?? null, setItem: (k: string, v: string) => void items.set(k, v), removeItem: (k: string) => void items.delete(k), clear: () => items.clear() };
};
let calls: string[];
let root: HTMLElement;

beforeEach(() => {
  vi.stubGlobal("localStorage", memory());
  calls = [];
  vi.stubGlobal("fetch", async (url: string, init?: RequestInit) => {
    calls.push(`${init?.method ?? "GET"} ${url}`);
    return new Response("written");
  });
  globalThis.URL.createObjectURL ??= () => "blob:x";
  globalThis.URL.revokeObjectURL ??= () => {};
  createWorkspace("comet", { "game.yml": "title: Comet\n", "modes/a.yml": "priority: 10\n" });
  root = document.createElement("div");
  document.body.appendChild(root);
});

afterEach(() => {
  act(() => render(null, root));
  root.remove();
  workspace.value = null;
  pickedFile.value = null;
  dropped.value = [];
  filesOpen.value = false;
  foldedFolders.value = [];
  checked.value = null;
  vi.unstubAllGlobals();
});

const flush = () => act(() => new Promise((r) => setTimeout(r, 0)));

describe("a game's files", () => {
  it("lists the files at the top first, game.yml leading, then the folders in their order", () => {
    const t = treeOf(["thumbnail.img", "game.yml", "audio/b.wav", "modes/x.yml", "extra/n.bin", "audio/a.wav"]);
    expect(t.top).toEqual(["game.yml", "thumbnail.img"]);
    expect(t.folders.map(([f, files]) => [f, files.length])).toEqual([
      ["modes", 1], ["slides", 0], ["templates", 0], ["lights", 0], ["pictures", 0], ["audio", 2], ["video", 0], ["extra", 1],
    ]);
  });

  it("writes an added file into the repository's game, keeps its bytes and removes it", async () => {
    await putAsset("audio/pop.wav", Uint8Array.of(1, 2, 3));
    expect(calls).toEqual(["POST /game-files/comet/audio/pop.wav"]);
    expect(workspace.value!.assets).toEqual(["audio/pop.wav"]);
    expect([...(await assetBytes(workspace.value!, "audio/pop.wav"))!]).toEqual([1, 2, 3]);
    await removeAsset("audio/pop.wav");
    expect(calls.at(-1)).toBe("DELETE /game-files/comet/audio/pop.wav");
    expect(workspace.value!.assets).toEqual([]);
  });

  it("turns dropped files into the game's files, and keeps those it cannot with their error", async () => {
    const put = vi.fn(async (path: string, _bytes: Uint8Array, _f?: unknown, _size?: unknown) => `${path} added`);
    const convert = async (f: File, progress: (d: number) => void) => {
      progress(0.5);
      if (f.name === "broken.mp4") throw new Error("the browser cannot decode this video");
      return [{ path: "video/clip.rgb", bytes: new Uint8Array(2) }, { path: "audio/clip.wav", bytes: new Uint8Array(2) }];
    };
    await dropFiles([new File(["x"], "clip.mp4", { type: "video/mp4" }), new File(["x"], "broken.mp4", { type: "video/mp4" }), new File(["x"], "notes.txt")], convert, put);
    expect(put.mock.calls.map((c) => c[0])).toEqual(["video/clip.rgb", "audio/clip.wav"]);
    expect(pickedFile.value).toBe("video/clip.rgb");
    expect(dropped.value.map((d) => [d.name, d.error])).toEqual([
      ["broken.mp4", "the browser cannot decode this video"],
      ["notes.txt", "no picture, sound or video"],
    ]);
  });
});

describe("the files of the studio", () => {
  const show = () => {
    showFiles(true);
    act(() =>
      render(
        <>
          <FilesDrawer />
          <FilePreview />
        </>,
        root,
      ),
    );
  };
  const $ = (s: string) => root.querySelector(s);
  const figure = (k: string) => $(`[data-figure="${k}"]`)?.textContent;

  it("shows a picture, a sound and a video in the viewer the Machine page shows the card's in", async () => {
    // Web Audio as far as the player asks for it
    vi.stubGlobal(
      "AudioContext",
      class {
        currentTime = 0;
        sampleRate = 44100;
        destination = {};
        createGain = () => ({ gain: { value: 1 }, connect() {} });
        createBuffer = (_c: number, length: number) => ({ length, copyToChannel() {} });
        createBufferSource = () => ({ buffer: null, connect() {}, start() {}, stop() {} });
        resume = () => Promise.resolve();
        close = () => Promise.resolve();
      },
    );
    await putAsset("pictures/dot.img", encodePicture([255, 0, 0, 255, 0, 0, 255, 128], 2, 1));
    await putAsset("audio/hit.wav", wavOf(new Float32Array(44100)));
    await putAsset("video/clip.rgb", new Uint8Array(frameBytes(320, 240) * 50));
    show();
    expect([...root.querySelectorAll("[data-folder] [data-file]")].map((b) => b.getAttribute("data-file"))).toEqual([
      "modes/a.yml", "pictures/dot.img", "audio/hit.wav", "video/clip.rgb",
    ]);
    act(() => ($('[data-file="pictures/dot.img"]') as HTMLElement).click());
    await flush();
    expect($('[data-view="picture"]')).not.toBeNull();
    expect([figure("size"), figure("format")]).toEqual(["2 × 1", "RGB565A8"]);
    act(() => ($('[data-file="audio/hit.wav"]') as HTMLElement).click());
    await flush();
    expect($('[data-view="wave"]')).not.toBeNull();
    expect([figure("format"), figure("time")]).toEqual(["44100 Hz · 16 bit · mono", "0:00.0 / 0:01.0"]);
    act(() => ($('[data-file="video/clip.rgb"]') as HTMLElement).click());
    await flush();
    expect(figure("frames")).toBe("50 frames");
    expect(($('[data-field="width"]') as HTMLInputElement).value).toBe("320");
    expect($('[data-action="play"]')).not.toBeNull();
    act(() => ($('[data-action="remove-file"]') as HTMLElement).click());
    await flush();
    expect($('[data-file="video/clip.rgb"]')).toBeNull();
    expect($("[data-preview]")).toBeNull();
  });

  it("closes the card with × and with Escape, and folds the tree, which the browser remembers", async () => {
    await putAsset("audio/hit.wav", wavOf(new Float32Array(441)));
    show();
    act(() => ($('[data-file="audio/hit.wav"]') as HTMLElement).click());
    expect($('[data-preview="audio/hit.wav"]')).not.toBeNull();
    act(() => ($('[data-action="close-preview"]') as HTMLElement).click());
    expect($("[data-preview]")).toBeNull();
    act(() => ($('[data-file="audio/hit.wav"]') as HTMLElement).click());
    act(() => void document.dispatchEvent(new KeyboardEvent("keydown", { key: "Escape" })));
    expect($("[data-preview]")).toBeNull();
    act(() => ($('[data-action="toggle-files"]') as HTMLElement).click());
    expect([$("[data-file]"), localStorage.getItem("pinball-arcade-studio-files")]).toEqual([null, "closed"]);
    await act(() => dropFiles([new File(["x"], "notes.txt")]));
    expect($(".files-dropped.error")).not.toBeNull();
  });

  it("marks a file's warnings beside its name, folds a folder with its marks on it, and takes a height", () => {
    checked.value = { title: "Comet", problems: [{ file: "modes/a.yml", line: 1, column: 1, text: "mode a never ends", severity: "warning", entry: null, also: null, seed: null }], rules: null } as never;
    show();
    const row = $('[data-file="modes/a.yml"]')!;
    expect(row.classList.contains("warning")).toBe(false);
    expect(row.querySelector('[data-mark="warning"]')).not.toBeNull();
    act(() => ($('[data-folder="modes"] [data-action="fold-folder"]') as HTMLElement).click());
    expect($('[data-file="modes/a.yml"]')).toBeNull();
    expect($('[data-folder="modes"] [data-mark="warning"]')).not.toBeNull();
    expect(localStorage.getItem("pinball-arcade-studio-folders")).toBe('["modes"]');
    act(() => ($('[data-folder="modes"] [data-action="fold-folder"]') as HTMLElement).click());
    expect($('[data-file="modes/a.yml"]')).not.toBeNull();
    const before = filesHeight.value;
    act(() => {
      $('[data-splitter="files"]')!.dispatchEvent(new MouseEvent("mousedown", { bubbles: true, clientY: 500 }));
      window.dispatchEvent(new MouseEvent("mousemove", { clientY: 440 }));
      window.dispatchEvent(new MouseEvent("mouseup", {}));
    });
    expect(filesHeight.value).toBe(before + 60);
    expect((root.querySelector(".files-drawer") as HTMLElement).style.height).toBe(`${before + 60}px`);
    act(() => {
      $('[data-splitter="files"]')!.dispatchEvent(new MouseEvent("mousedown", { bubbles: true, clientY: 0 }));
      window.dispatchEvent(new MouseEvent("mousemove", { clientY: 5000 }));
      window.dispatchEvent(new MouseEvent("mouseup", {}));
    });
    expect(filesHeight.value).toBe(FILES_MIN_PX);
  });

  it("opens a mode in Rules as its form, any other text there as text, and lists a dropped file it could not take in red", async () => {
    act(() => void setFile("lights/glow.lights", "steps: []\n"));
    show();
    act(() => ($('[data-file="modes/a.yml"]') as HTMLElement).click());
    expect([tab.value, openPath.value]).toEqual(["rules", "modes/a.yml"]);
    fileView.value = "form";
    tab.value = "lights";
    act(() => ($('[data-file="lights/glow.lights"]') as HTMLElement).click());
    expect([tab.value, openPath.value, fileView.value, pickedFile.value]).toEqual(["rules", "lights/glow.lights", "text", null]);
    await act(() => dropFiles([new File(["x"], "notes.txt")]));
    expect($(".files-dropped.error")?.textContent).toContain("notes.txt");
  });
});
