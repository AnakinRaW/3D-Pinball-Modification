// @vitest-environment jsdom
// The Files page's viewer in jsdom over the fake card service: a click on a file opens it beside
// the list, text in the editor saved straight back to the card, a picture with its size, a sound and
// a video playing while they arrive.
import { EditorView } from "@codemirror/view";
import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it } from "vitest";
import { CardLink } from "../src/link/card-link";
import { MachineView, open } from "../src/ui/machine/Machine";
import { connection, status } from "../src/ui/machine/connection";
import { muted } from "../src/ui/machine/pages/Files/MediaView";
import { closeFile } from "../src/ui/machine/pages/Files/opened";
import { lightsOptions } from "../src/sim/lights";
import { bytes, FakeProgram, text, type FakeOptions } from "./fake-program";

const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);

let root: HTMLElement;
const $ = (sel: string) => root.querySelector(sel);
const fire = (el: Element | null, type: string, init: MouseEventInit = {}) =>
  act(() => {
    el!.dispatchEvent(new MouseEvent(type, { bubbles: true, ...init }));
  });
const click = (el: Element | null) => fire(el, "click");

async function until(ready: () => boolean, ms = 2000) {
  for (let i = 0; i < ms / 20 && !ready(); i++) await act(() => new Promise((r) => setTimeout(r, 20)));
}

// Web Audio as far as the player uses it: the clock runs from the test's start.
class FakeAudioContext {
  static made = 0;
  static played = 0;
  static gain = { value: 1 }; // the volume of the last context made
  readonly sampleRate = 44100;
  readonly destination = {};
  private readonly start = performance.now();
  constructor() {
    FakeAudioContext.made++;
  }
  get currentTime() {
    return (performance.now() - this.start) / 1000;
  }
  createBuffer(_channels: number, length: number) {
    return { length, copyToChannel() {} };
  }
  createGain() {
    FakeAudioContext.gain = { value: 1 };
    return { gain: FakeAudioContext.gain, connect() {} };
  }
  createBufferSource() {
    return { buffer: null, connect() {}, start: () => FakeAudioContext.played++, stop() {} };
  }
  resume() {
    return Promise.resolve();
  }
  close() {
    return Promise.resolve();
  }
}

// Gets a mono WAV file of 16-bit samples at 44.1 kHz, all silent.
function wav(frames: number): Uint8Array {
  const out = new Uint8Array(44 + frames * 2);
  const view = new DataView(out.buffer);
  out.set(bytes("RIFF"), 0);
  view.setUint32(4, 36 + frames * 2, true);
  out.set(bytes("WAVEfmt "), 8);
  view.setUint32(16, 16, true);
  view.setUint16(20, 1, true);
  view.setUint16(22, 1, true);
  view.setUint32(24, 44100, true);
  view.setUint32(28, 88200, true);
  view.setUint16(32, 2, true);
  view.setUint16(34, 16, true);
  out.set(bytes("data"), 36);
  view.setUint32(40, frames * 2, true);
  return out;
}

// Gets an opaque picture file of one color, as tools/picture.py writes it.
function picture(width: number, height: number): Uint8Array {
  const out = new Uint8Array(12 + width * height * 2).fill(0xf8, 12);
  const view = new DataView(out.buffer);
  out[0] = 0x19;
  out[1] = 0x1b;
  view.setUint16(4, width, true);
  view.setUint16(6, height, true);
  view.setUint16(8, width * 2, true);
  return out;
}

async function connected(options: FakeOptions = {}) {
  const program = new FakeProgram(options);
  program.files.set("/config.yml", bytes("a: 1\n"));
  program.files.set("/names.yml", bytes("star: Star\n"));
  program.files.set("/notes", bytes("plain text\n"));
  program.files.set("/firmware.hex", new Uint8Array(1024 * 1024 + 1));
  program.files.set("/tests/badge.img", picture(4, 3));
  program.files.set("/audio/tone.wav", wav(44100));
  program.files.set("/audio/clip.wav", wav(4410));
  program.files.set("/video/clip.rgb", new Uint8Array(320 * 240 * 2 * 3));
  await act(() => {
    connection.value = { link: new CardLink(program), close: async () => {} };
  });
  await until(() => !!$("[data-pane=card] [data-entry='names.yml']"));
  return program;
}

const row = (name: string) => $(`[data-pane=card] [data-entry='${name}']`);

// opens a directory and waits for a file in it
async function into(dir: string, file: string) {
  fire(row(dir), "dblclick");
  await until(() => !!row(file));
}

beforeEach(async () => {
  (globalThis as { AudioContext?: unknown }).AudioContext = FakeAudioContext;
  FakeAudioContext.made = 0;
  FakeAudioContext.played = 0;
  open.value = "files";
  root = document.createElement("div");
  document.body.appendChild(root);
  await act(() => render(<MachineView />, root));
  await until(() => !$(".machine-view > div.machine-page"), 4000);
});

afterEach(async () => {
  await act(() => closeFile());
  muted.value = false;
  // the page keeps its directory, so the next test starts at the root
  const home = $("[data-pane=card] .crumb");
  if (home) click(home);
  await until(() => !!row("names.yml") || !connection.value, 500);
  render(null, root);
  root.remove();
  connection.value = null;
  status.value = { kind: "off" };
  delete (globalThis as { AudioContext?: unknown }).AudioContext;
});

describe("text", () => {
  it("opens a text file in the editor on a click and saves it back through a part file", async () => {
    const program = await connected();
    click(row("names.yml"));
    await until(() => !!$("[data-view=text] .cm-content"));
    expect($("[data-figure=name]")!.textContent).toBe("names.yml");
    expect(row("names.yml")!.classList.contains("open")).toBe(true);
    const editor = EditorView.findFromDOM($("[data-view=text] .cm-editor") as HTMLElement)!;
    expect(editor.state.doc.toString()).toBe("star: Star\n");
    expect(($("[data-action=save]") as HTMLButtonElement).disabled).toBe(true);
    await act(() => editor.dispatch({ changes: { from: editor.state.doc.length, insert: "moon: Moon\n" } }));
    expect(($("[data-action=save]") as HTMLButtonElement).disabled).toBe(false);
    click($("[data-action=save]"));
    await until(() => text(program.files.get("/names.yml")!) === "star: Star\nmoon: Moon\n");
    expect(text(program.files.get("/names.yml")!)).toBe("star: Star\nmoon: Moon\n");
    expect(program.commands).toContain("CARD MOVE /names.yml.part\t/names.yml");
    await until(() => ($("[data-action=save]") as HTMLButtonElement).disabled);
    expect(($("[data-action=save]") as HTMLButtonElement).disabled).toBe(true);
  });

  it("saves the machine config with its backup, and Revert puts the card's text back", async () => {
    const program = await connected();
    click(row("config.yml"));
    await until(() => !!$("[data-view=text] .cm-content"));
    const editor = EditorView.findFromDOM($("[data-view=text] .cm-editor") as HTMLElement)!;
    await act(() => editor.dispatch({ changes: { from: 0, insert: "# x\n" } }));
    click($("[data-action=revert]"));
    expect(editor.state.doc.toString()).toBe("a: 1\n");
    await act(() => editor.dispatch({ changes: { from: 5, insert: "b: 2\n" } }));
    click($("[data-action=save]"));
    await until(() => program.files.has("/config.yml.bak"));
    expect(text(program.files.get("/config.yml")!)).toBe("a: 1\nb: 2\n");
    expect(text(program.files.get("/config.yml.bak")!)).toBe("a: 1\n");
  });

  it("opens an unknown file that reads as text, and leaves a large unknown file unread", async () => {
    const program = await connected();
    click(row("notes"));
    await until(() => !!$("[data-view=text] .cm-content"));
    expect($("[data-pane=file]")!.getAttribute("data-kind")).toBe("text");
    click(row("firmware.hex"));
    await until(() => !!$("[data-figure=unread]"));
    expect($("[data-figure=unread]")!.textContent).toBe("1.0 MB");
    expect(program.commands).not.toContain("CARD GET /firmware.hex");
  });

  it("picks a file with Ctrl without opening it, and Close closes the open file", async () => {
    await connected();
    await fire(row("names.yml"), "click", { ctrlKey: true });
    expect(row("names.yml")!.classList.contains("picked")).toBe(true);
    expect($("[data-pane=file]")).toBeNull();
    click(row("names.yml"));
    await until(() => !!$("[data-pane=file]"));
    click($("[data-action=close]"));
    expect($("[data-pane=file]")).toBeNull();
  });
});

describe("pictures", () => {
  it("shows a picture of the screen with its size and format", async () => {
    await connected();
    await into("tests", "badge.img");
    click(row("badge.img"));
    await until(() => !!$("[data-view=picture]"));
    expect($("[data-figure=size]")!.textContent).toBe("4 × 3");
    expect($("[data-figure=format]")!.textContent).toBe("RGB565_SWAPPED");
  });
});

describe("sounds and videos", () => {
  it("plays a sound once it has arrived, with its format and its length", async () => {
    await connected();
    await into("audio", "tone.wav");
    click(row("tone.wav"));
    await until(() => !!$("[data-view=audio] [data-figure=format]"));
    expect($("[data-figure=format]")!.textContent).toBe("44100 Hz · 16 bit · mono");
    await until(() => $("[data-action=play]")!.textContent === "Pause");
    expect($("[data-figure=time]")!.textContent).toMatch(/ \/ 0:01\.0$/);
    expect(FakeAudioContext.played).toBeGreaterThan(0);
    click($("[data-action=play]"));
    expect($("[data-action=play]")!.textContent).toBe("Play");
  });

  it("opens a video with the sound of its name, and counts its frames", async () => {
    const program = await connected();
    await into("video", "clip.rgb");
    click(row("clip.rgb"));
    await until(() => !!$("[data-view=video] [data-figure=frames]"));
    expect($("[data-figure=frames]")!.textContent).toBe("3 frames");
    expect($("[data-figure=sound]")).not.toBeNull();
    expect(program.commands).toContain("CARD GET /audio/clip.wav");
    expect(($("[data-field=width]") as HTMLInputElement).value).toBe("320");
    await until(() => $("[data-figure=time]")!.textContent === "0:00.0 / 0:00.1");
    expect($("[data-figure=time]")!.textContent).toBe("0:00.0 / 0:00.1");
  });

  it("plays a video with its sound, mutes it, and keeps it muted for the next file", async () => {
    await connected();
    await into("video", "clip.rgb");
    click(row("clip.rgb"));
    await until(() => !!$("[data-action=mute]"));
    expect(FakeAudioContext.gain.value).toBe(1);
    click($("[data-action=mute]"));
    expect(FakeAudioContext.gain.value).toBe(0);
    expect($("[data-action=mute]")!.textContent).toBe("Unmute");
    await act(() => closeFile());
    click(row("clip.rgb"));
    await until(() => !!$("[data-action=mute]"));
    expect(FakeAudioContext.gain.value).toBe(0);
    click($("[data-action=mute]"));
    expect(FakeAudioContext.gain.value).toBe(1);
    expect($("[data-action=mute]")!.textContent).toBe("Mute");
  });

  it("keeps what arrived of a sound playable after the card fails the read again and again", async () => {
    await connected({ failGetChunks: [1, 2, 3, 4] });
    await into("audio", "tone.wav");
    click(row("tone.wav"));
    await until(() => !!$("[data-failed]"), 4000);
    expect($("[data-failed]")!.textContent).toBe("/audio/tone.wav: FAIL the card did not give the file");
    expect($("[data-view=audio]")).not.toBeNull();
  });
});
