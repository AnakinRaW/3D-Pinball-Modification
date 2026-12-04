// @vitest-environment jsdom
// The Machine view's firmware files in jsdom, over the fake card service: the firmware's check of
// its resources on the card, and the copy of the missing and outdated ones.
import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { CardLink } from "../src/link/card-link";
import { lfsPointer, RESOURCES } from "../src/model/resources";
import { connection, resourceChecks, status } from "../src/ui/machine/connection";
import { lightsOptions } from "../src/sim/lights";
import { MachineView, open } from "../src/ui/machine/Machine";
import { bytes, FakeProgram, text } from "./fake-program";

// the config page's check loads the WebAssembly module, which a test hands over from the disk
const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);

let root: HTMLElement;
const $ = (sel: string) => root.querySelector(sel);
const $$ = (sel: string) => [...root.querySelectorAll(sel)];
const click = (el: Element | null) =>
  act(() => {
    el!.dispatchEvent(new MouseEvent("click", { bubbles: true }));
  });

async function until(ready: () => boolean, ms = 2000) {
  for (let i = 0; i < ms / 20 && !ready(); i++) await act(() => new Promise((r) => setTimeout(r, 20)));
}

// the sources the copy fetches, a few bytes each in place of the real files
const sources = new Map(RESOURCES.map((r) => [r.url!, bytes(`source of ${r.card}`)]));

beforeEach(() => {
  root = document.createElement("div");
  document.body.appendChild(root);
  vi.stubGlobal("fetch", async (url: string) => new Response(sources.get(url)));
});

afterEach(() => {
  render(null, root);
  root.remove();
  vi.unstubAllGlobals();
  connection.value = null;
  resourceChecks.value = null;
  status.value = { kind: "off" };
  open.value = "files";
});

describe("the firmware's resources", () => {
  it("each have a source the page fetches, and an LFS pointer is told from a file", () => {
    expect(RESOURCES.map((r) => r.card)).toContain("/video/intro.rgb");
    for (const r of RESOURCES) expect(r.url, r.source).toBeDefined();
    expect(lfsPointer(bytes("version https://git-lfs.github.com/spec/v1\noid sha256:00"))).toBe(true);
    expect(lfsPointer(bytes("a: 1\n"))).toBe(false);
  });
});

describe("the firmware files page", () => {
  async function opened(program: FakeProgram) {
    await act(() => {
      connection.value = { link: new CardLink(program), close: async () => {} };
      open.value = "resources";
    });
    await act(() => render(<MachineView />, root));
    await until(() => $$("[data-resource][data-state=OK], [data-resource][data-state=MISSING]").length > 0);
  }

  it("checks the card on opening, marks the stale ones in the rail, copies them and checks again", async () => {
    const program = new FakeProgram({
      resources: RESOURCES.map((r) => ({ path: r.card, bytes: sources.get(r.url!)!, seed: r.seed })),
    });
    program.files.set("/config.yml", bytes("a: 2\n"));
    program.files.set("/audio/intro.wav", bytes("an older sound"));
    await opened(program);
    const state = (card: string) => $(`[data-resource="${card}"]`)!.getAttribute("data-state");
    expect(state("/video/intro.rgb")).toBe("MISSING");
    expect(state("/audio/intro.wav")).toBe("OUTDATED");
    expect(state("/config.yml")).toBe("OK");
    // every resource but the machine's config is missing or outdated
    expect($("[data-section=resources] .rail-badge")!.textContent).toBe(String(RESOURCES.length - 1));
    await click($("[data-action=copy-stale]"));
    await until(() => state("/video/intro.rgb") === "OK" && state("/audio/intro.wav") === "OK");
    expect(text(program.files.get("/video/intro.rgb")!)).toBe("source of /video/intro.rgb");
    // the machine's config stays as the machine wrote it
    expect(text(program.files.get("/config.yml")!)).toBe("a: 2\n");
    expect($("[data-section=resources] .rail-badge")).toBeNull();
  });
});
