// @vitest-environment jsdom
// The Card view in jsdom: the Teensy's panel without Web Serial, the card's files over the fake
// card service, and the config's editor with the check of the firmware's YAML tree, built by
// "npm run wasm".
import { EditorView } from "@codemirror/view";
import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it } from "vitest";
import { CardLink } from "../src/link/card-link";
import { lightsOptions } from "../src/sim/lights";
import { CardView } from "../src/ui/Card";
import { checker, connection, status } from "../src/ui/card-connection";
import { bytes, FakeProgram } from "./fake-program";

const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);
const built = existsSync(wasm);

let root: HTMLElement;
const $ = (sel: string) => root.querySelector(sel);
const $$ = (sel: string) => [...root.querySelectorAll(sel)];
const fire = (el: Element | null, type: string) =>
  act(() => {
    el!.dispatchEvent(new MouseEvent(type, { bubbles: true }));
  });
const click = (el: Element | null) => fire(el, "click");

// waits until `ready` holds, or a second has passed
async function until(ready: () => boolean) {
  for (let i = 0; i < 50 && !ready(); i++) await act(() => new Promise((r) => setTimeout(r, 20)));
}

beforeEach(async () => {
  root = document.createElement("div");
  document.body.appendChild(root);
  await act(() => render(<CardView />, root));
});

afterEach(() => {
  render(null, root);
  root.remove();
  connection.value = null;
  status.value = { kind: "off" };
});

describe("the Card view", () => {
  it("says Chrome or Edge is needed where the browser has no Web Serial", () => {
    expect($("[data-action=connect]")).toBeNull();
    expect($(".card-panel")!.textContent).toContain("Needs Chrome or Edge");
    expect($("[data-status]")!.textContent).toBe("Not connected");
  });

  it("opens on the files of the card, with nothing to download", () => {
    expect($("[data-pane=card]")!.textContent).toContain("Not connected");
    expect(($("[data-action=download]") as HTMLButtonElement).disabled).toBe(true);
  });
});

describe("the card's files", () => {
  async function connected() {
    const program = new FakeProgram();
    program.files.set("/config.yml", bytes("a: 1\n"));
    program.files.set("/games/star/game.yml", bytes("format: 1\n"));
    program.files.set("/log-a.txt", bytes("0 I logger file 1\n"));
    await act(() => {
      connection.value = { link: new CardLink(program), close: async () => {} };
    });
    await until(() => $$("[data-pane=card] .row").length > 0);
    return program;
  }

  it("lists the root of the card, directories first, each file with its size", async () => {
    await connected();
    const rows = $$("[data-pane=card] .row").map((r) => r.textContent);
    expect(rows).toEqual(["games", "config.yml5 B", "log-a.txt18 B"]);
  });

  it("opens a directory on a double click and goes back through the path", async () => {
    await connected();
    fire($("[data-pane=card] [data-entry=games]"), "dblclick");
    await until(() => !!$("[data-pane=card] [data-entry=star]"));
    expect($$("[data-pane=card] .crumb").map((c) => c.textContent)).toEqual(["/", "games"]);
    click($$("[data-pane=card] .crumb")[0]);
    await until(() => !!$("[data-pane=card] [data-entry=games]"));
    expect($$("[data-pane=card] .row")).toHaveLength(3);
  });

  it("picks a row on a click and adds one with Ctrl", async () => {
    await connected();
    click($("[data-pane=card] [data-entry=games]"));
    await act(() => {
      $("[data-pane=card] [data-entry='log-a.txt']")!.dispatchEvent(new MouseEvent("click", { bubbles: true, ctrlKey: true }));
    });
    expect($$("[data-pane=card] .row.picked").map((r) => r.getAttribute("data-entry"))).toEqual(["games", "log-a.txt"]);
  });

  it("deletes the picked rows once the deletion is confirmed, and nothing without", async () => {
    const program = await connected();
    click($("[data-pane=card] [data-entry=games]"));
    const asked: string[] = [];
    globalThis.confirm = (text?: string) => {
      asked.push(text ?? "");
      return false;
    };
    click($("[data-action=delete]"));
    expect(asked[0]).toContain("games/");
    expect(program.files.has("/games/star/game.yml")).toBe(true);
    globalThis.confirm = () => true;
    click($("[data-action=delete]"));
    await until(() => !$("[data-pane=card] [data-entry=games]"));
    expect(program.files.has("/games/star/game.yml")).toBe(false);
    expect($$("[data-pane=card] .row").map((r) => r.getAttribute("data-entry"))).toEqual(["config.yml", "log-a.txt"]);
  });

  it("offers the download once a row is picked, where the browser can save", async () => {
    await connected();
    (globalThis as { showSaveFilePicker?: unknown }).showSaveFilePicker = () => {};
    click($("[data-pane=card] [data-entry=games]"));
    expect(($("[data-action=download]") as HTMLButtonElement).disabled).toBe(false);
    delete (globalThis as { showSaveFilePicker?: unknown }).showSaveFilePicker;
  });
});

describe("the log", () => {
  const banner = (ms: number) =>
    `${ms} I logger ====\n${ms} I logger AnakinRaW's PINBALL Modification\n${ms} I logger firmware 0.1.0 debug build\n${ms} I logger ====\n`;

  async function connectedWithLog() {
    const program = new FakeProgram();
    program.files.set("/log-a.txt", bytes(`0 I logger file 2\n${banner(316)}21944 I main the boot film has ended\n`));
    program.files.set("/log-b.txt", bytes(`314 I logger file 1\n${banner(314)}17412 W lamps no lamp 12\n`));
    await act(() => {
      connection.value = { link: new CardLink(program), close: async () => {} };
    });
    click($("[data-pane-tab=log]"));
    await until(() => $$("[data-log] [data-row]").length > 0);
  }

  const texts = () => $$("[data-log] [data-row] .log-text").map((t) => t.textContent);

  it("shows both files of the card in their order, each line with its start", async () => {
    await connectedWithLog();
    expect(texts()).toEqual(["no lamp 12", "the boot film has ended"]);
    expect($$("[data-log] [data-row] .log-start").map((t) => t.textContent)).toEqual(["#1", "#2"]);
    expect($("[data-count]")!.textContent).toBe("2 of 2");
  });

  it("filters by level, by writer and by a search", async () => {
    await connectedWithLog();
    click($("[data-level=I]"));
    await until(() => texts().length === 1);
    expect(texts()).toEqual(["no lamp 12"]);
    click($("[data-level=I]"));
    await act(() => {
      const search = $("[data-filter=search]") as HTMLInputElement;
      search.value = "boot";
      search.dispatchEvent(new Event("input", { bubbles: true }));
    });
    expect(texts()).toEqual(["the boot film has ended"]);
    await act(() => {
      const search = $("[data-filter=search]") as HTMLInputElement;
      search.value = "";
      search.dispatchEvent(new Event("input", { bubbles: true }));
      const who = $("[data-filter=who]") as HTMLSelectElement;
      who.value = "lamps";
      who.dispatchEvent(new Event("change", { bubbles: true }));
    });
    expect(texts()).toEqual(["no lamp 12"]);
  });
});

describe("the config", () => {
  beforeEach(() => click($("[data-pane-tab=config]")));

  it("writes nothing without a Teensy", () => {
    expect(($("[data-action=write]") as HTMLButtonElement).disabled).toBe(true);
    expect(($("[data-action=read]") as HTMLButtonElement).disabled).toBe(true);
  });

  it("indents by two spaces on Tab and takes the indent back on Shift+Tab", async () => {
    const content = $(".cm-content") as HTMLElement;
    const press = (shiftKey: boolean) =>
      act(() => {
        content.dispatchEvent(new KeyboardEvent("keydown", { key: "Tab", code: "Tab", keyCode: 9, shiftKey, bubbles: true, cancelable: true }));
      });
    await press(false);
    expect(content.textContent).toBe("  ");
    await press(true);
    expect(content.textContent).toBe("");
  });

  it("indents a new line under a key that ends in a colon", async () => {
    const content = $(".cm-content") as HTMLElement;
    const view = EditorView.findFromDOM(content)!;
    const enter = () =>
      act(() => {
        content.dispatchEvent(new KeyboardEvent("keydown", { key: "Enter", code: "Enter", keyCode: 13, bubbles: true, cancelable: true }));
      });
    const type = (text: string) => view.dispatch(view.state.replaceSelection(text));
    type("servo:  # the drain");
    await enter();
    type("end_deg: 35");
    await enter();
    type("- name: left");
    await enter();
    type("rgb:");
    await enter();
    expect(view.state.doc.toString()).toBe("servo:  # the drain\n  end_deg: 35\n  - name: left\n    rgb:\n      ");
  });

  it("puts the repository's config into the editor", () => {
    click($("[data-action=repo]"));
    const config = readFileSync(resolve("../../firmware/src/resources/config.yml"), "utf8").replace(/\r\n/g, "\n");
    expect($(".cm-content")!.textContent).toContain(config.split("\n").find((l) => l.trim() && !l.startsWith("#"))!.trim());
    expect($(".card-problems .size")!.textContent).toBe(`${new TextEncoder().encode(config).length} bytes`);
  });

  it.skipIf(!built)("finds no problem in the repository's config", async () => {
    await until(() => checker.value !== null);
    click($("[data-action=repo]"));
    await until(() => !!$("[data-check]"));
    expect($("[data-check]")!.getAttribute("data-check")).toBe("clean");
  });
});

if (!built) it.skip("the check needs npm run wasm", () => {});
