// @vitest-environment jsdom
// The Machine view and the link pill in jsdom: the pill without Web Serial, the card's files over
// the fake card service, the config's editor with the check of the firmware's YAML tree, built by
// "npm run wasm", and the lines of a program with and without the card service.
import { EditorView } from "@codemirror/view";
import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it } from "vitest";
import { CardLink } from "../src/link/card-link";
import { lightsOptions } from "../src/sim/lights";
import { openPort } from "../src/link/web-serial";
import { LinkPill } from "../src/ui/machine/LinkPill";
import { changedLines } from "../src/ui/machine/pages/Config";
import { MachineView, open } from "../src/ui/machine/Machine";
import {
  addLine,
  attach,
  checker,
  clearLines,
  connect,
  connection,
  disconnect,
  port,
  REOPEN_PAUSE_MS,
  released,
  releasePort,
  sendLine,
  takeBackPort,
  status,
  waiting,
} from "../src/ui/machine/connection";
import { FakePort } from "./fake-port";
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

// waits until `ready` holds, or `ms` have passed
async function until(ready: () => boolean, ms = 1000) {
  for (let i = 0; i < ms / 20 && !ready(); i++) await act(() => new Promise((r) => setTimeout(r, 20)));
}

// waits until the open page has loaded in place of the fallback
const settle = () => until(() => !$(".machine-view > div.machine-page"), 4000);

// opens a page from the rail
async function show(key: string) {
  await click($(`[data-section=${key}]`));
  await settle();
}

// the pill's menu entry, with the menu opened first
async function menu(action: string) {
  if (!$(".link-menu")) await click($(".link-pill"));
  return $(`[data-action=${action}]`);
}

beforeEach(async () => {
  root = document.createElement("div");
  document.body.appendChild(root);
  await act(() =>
    render(
      <>
        <LinkPill openMachine={() => {}} />
        <MachineView />
      </>,
      root,
    ),
  );
  await settle();
});

afterEach(async () => {
  render(null, root);
  root.remove();
  await disconnect();
  delete (navigator as { serial?: unknown }).serial;
  connection.value = null;
  port.value = null;
  status.value = { kind: "off" };
  open.value = "files";
  clearLines();
});

describe("the rail", () => {
  it("lists the pages in the groups and the order of the machine's SETTINGS menu, then the tools", () => {
    expect($$(".rail-group h3").map((h) => h.textContent)).toEqual(["STATUS", "SERVICE", "SETTINGS", "TOOLS"]);
    expect($$("[data-section]").map((b) => b.querySelector("span")!.textContent)).toEqual([
      "Devices",
      "Ball sensors",
      "Sea lion",
      "Drain beam",
      "Solenoids",
      "Separator",
      "Lights",
      "Memory card",
      "Toggle",
      "config.yml",
      "Game settings",
      "Files",
      "Log files",
      "Firmware files",
      "Serial monitor",
    ]);
  });

  it("opens a page still to be built on its placeholder", async () => {
    await show("ball-sensors");
    expect($("[data-placeholder] h2")!.textContent).toBe("Ball sensors");
    expect($("[data-section=ball-sensors]")!.getAttribute("aria-current")).toBe("page");
  });
});

describe("the Machine view", () => {
  it("says Chrome or Edge is needed where the browser has no Web Serial", () => {
    expect($("[data-action=connect]")).toBeNull();
    expect($("[data-link]")!.textContent).toContain("Needs Chrome or Edge");
    expect($("[data-status]")!.textContent).toBe("Not connected");
  });

  it("grays the tools while no Teensy is connected and still opens them, controls disabled", async () => {
    const off = $$("[data-section]")
      .filter((b) => b.hasAttribute("data-off"))
      .map((b) => b.getAttribute("data-section"));
    expect($$("[data-section]").some((b) => (b as HTMLButtonElement).disabled)).toBe(false);
    expect(off).toEqual([
      "devices",
      "test-sea-lion",
      "test-drain-beam",
      "test-solenoids",
      "test-separator",
      "test-lights",
      "test-card",
      "test-toggle",
      "game-settings",
      "files",
      "log",
      "resources",
      "serial-monitor",
    ]);
    // the view opens on Files, which needs the Teensy
    await settle();
    expect($("[data-section=files]")!.getAttribute("aria-current")).toBe("page");
    expect($("[data-needs]")!.textContent).toBe("Connect the Teensy to use this page.");
    await show("ball-sensors");
    expect($("[data-placeholder] h2")!.textContent).toBe("Ball sensors");
    expect($("[data-needs]")).toBeNull();
    await show("test-solenoids");
    expect($("[data-section=test-solenoids]")!.getAttribute("aria-current")).toBe("page");
    expect($("[data-needs]")!.textContent).toBe("Connect the Teensy to use this page.");
    expect($("[data-off-page] fieldset")!.hasAttribute("disabled")).toBe(true);
    expect($("[data-off-page] [data-page=test-solenoids]")).not.toBeNull();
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
    // the page keeps the last card's rows until it has read this one, which holds games
    await until(() => !!$("[data-pane=card] [data-entry=games]"));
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
    await show("log");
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

  it("reads the log once the work that held the card at the connection has ended", async () => {
    const program = new FakeProgram();
    program.files.set("/log-a.txt", bytes(`0 I logger file 1\n${banner(316)}21944 I main the boot film has ended\n`));
    program.files.set("/log-b.txt", bytes(""));
    // the resource check runs as the card service answers
    await act(() => {
      status.value = { kind: "busy", text: "Checking the card's resources…" };
      connection.value = { link: new CardLink(program), close: async () => {} };
    });
    await show("log");
    await until(() => false, 100);
    expect(program.commands.filter((c) => c.startsWith("CARD GET"))).toEqual([]);
    await act(() => {
      status.value = { kind: "ready", text: "Every resource is on the card" };
    });
    await until(() => $("[data-status]")!.textContent === "1 log lines read, 1 starts");
    expect($("[data-status]")!.textContent).toBe("1 log lines read, 1 starts");
    expect($("[data-count]")!.textContent).toMatch(/ of 1$/);
  });

  it("reads the log once per connection, and a failed read waits for the button", async () => {
    // a card without log files fails the read
    const program = new FakeProgram();
    await act(() => {
      connection.value = { link: new CardLink(program), close: async () => {} };
    });
    await show("log");
    await until(() => $("[data-status]")!.getAttribute("data-status") === "failed");
    const gets = () => program.commands.filter((c) => c === "CARD GET /log-a.txt").length;
    expect(gets()).toBe(1);
    // another piece of work on the card starts and ends
    await act(() => {
      status.value = { kind: "busy", text: "Checking the card's resources…" };
    });
    await act(() => {
      status.value = { kind: "ready", text: "Every resource is on the card" };
    });
    await until(() => false, 100);
    expect(gets()).toBe(1);
  });
});

describe("the status line", () => {
  it("turns a spinner beside its text while work runs on the card, and none otherwise", async () => {
    const spinner = () => $("[data-status] [data-spinner]");
    expect(spinner()).toBeNull();
    await act(() => {
      status.value = { kind: "busy", text: "Reading the log…" };
    });
    expect(spinner()).not.toBeNull();
    expect($("[data-status]")!.textContent).toBe("Reading the log…");
    await act(() => {
      status.value = { kind: "ready", text: "2 log lines read, 1 starts" };
    });
    expect(spinner()).toBeNull();
  });
});

describe("the config", () => {
  beforeEach(() => show("config"));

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
    click($("[data-action=defaults]"));
    const config = readFileSync(resolve("../../firmware/src/resources/config.yml"), "utf8").replace(/\r\n/g, "\n");
    expect($(".cm-content")!.textContent).toContain(config.split("\n").find((l) => l.trim() && !l.startsWith("#"))!.trim());
    expect($(".card-problems .size")!.textContent).toBe(`${new TextEncoder().encode(config).length} bytes`);
  });

  it("marks the lines the defaults change", () => {
    const config = readFileSync(resolve("../../firmware/src/resources/config.yml"), "utf8").replace(/\r\n/g, "\n");
    const lines = config.split("\n");
    const k = lines.findIndex((l) => l.trim() && !l.startsWith("#"));
    const edited = [...lines.slice(0, k), "# an edited line", ...lines.slice(k + 1)].join("\n");
    expect(changedLines(edited, config)).toEqual([k + 1]);
    expect(changedLines(config, config)).toEqual([]);
    expect(changedLines("a\nb", "a\nx\nb\ny")).toEqual([2, 4]);
    const view = EditorView.findFromDOM($(".cm-content") as HTMLElement)!;
    act(() => view.dispatch({ changes: { from: 0, to: view.state.doc.length, insert: edited } }));
    click($("[data-action=defaults]"));
    expect(document.querySelectorAll(".cm-changed-line").length).toBe(1);
    expect($("[data-check=changed]")!.textContent).toBe("1 lines differ from the text before");
  });

  it.skipIf(!built)("finds no problem in the repository's config", async () => {
    await until(() => checker.value !== null);
    click($("[data-action=defaults]"));
    await until(() => !!$("[data-check]"));
    expect($("[data-check]")!.getAttribute("data-check")).toBe("clean");
  });
});

describe("a program without the card service", () => {
  // opens the fake port as the Connect button opens the real one, without the browser's picker
  async function attached() {
    const fake = new FakePort();
    const p = await openPort(fake, addLine);
    await act(() => attach(p, 50));
    return { fake, p };
  }

  it("keeps the port, says the card service is missing and opens the lines", async () => {
    // a browser with Web Serial shows the port's buttons
    Object.defineProperty(navigator, "serial", { value: {}, configurable: true });
    await attached();
    await settle();
    expect($("[data-status]")!.getAttribute("data-status")).toBe("ready");
    expect($("[data-status]")!.textContent).toContain("without the card service");
    expect($("[data-link]")!.getAttribute("data-link")).toBe("other");
    expect(await menu("disconnect")).not.toBeNull();
    expect(((await menu("restart")) as HTMLButtonElement).disabled).toBe(true);
    expect($("[data-lines]")).not.toBeNull();
    expect($("[data-section=files]")!.hasAttribute("data-off")).toBe(true);
    expect($("[data-section=serial-monitor]")!.hasAttribute("data-off")).toBe(false);
  });

  it("shows the program's lines with their time as they arrive", async () => {
    const { fake } = await attached();
    await settle();
    fake.emit("ir 0 512 498\nir 1 513 497\n");
    await until(() => $$("[data-line=in]").length === 2);
    const rows = $$("[data-line=in]");
    expect(rows.map((r) => r.querySelector(".port-text")!.textContent)).toEqual(["ir 0 512 498", "ir 1 513 497"]);
    expect(rows[0].querySelector(".log-time")!.textContent).toMatch(/^\d\d:\d\d:\d\d\.\d{3}$/);
  });

  it("sends the typed line on Enter and shows it as going out", async () => {
    const { fake } = await attached();
    await settle();
    const input = $("[data-input=send]") as HTMLInputElement;
    await act(() => {
      input.value = "rate 100";
      input.dispatchEvent(new Event("input", { bubbles: true }));
    });
    await act(() => {
      input.form!.dispatchEvent(new Event("submit", { bubbles: true, cancelable: true }));
    });
    await until(() => $$("[data-line=out]").length === 1);
    expect(fake.written).toContain("rate 100\n");
    expect($("[data-line=out]")!.textContent).toContain("rate 100");
    expect(input.value).toBe("");
  });

  it("says so when the Teensy goes away, and lets the port go", async () => {
    const { fake } = await attached();
    await act(async () => {
      fake.goAway();
      await new Promise((r) => setTimeout(r, 20));
    });
    expect(port.value).toBeNull();
    expect(fake.closed).toBe(true);
    expect($("[data-status]")!.textContent).toBe("The Teensy went away");
    await sendLine("ignored");
    expect(fake.written).not.toContain("ignored");
  });
});

describe("a program with the card service", () => {
  it("connects the card's panes and keeps the program's lines apart from the card's answers", async () => {
    const program = new FakeProgram();
    program.files.set("/config.yml", bytes("a: 1\n"));
    const fake = new FakePort(program);
    const p = await openPort(fake, addLine);
    await act(() => attach(p, 1000));
    expect($("[data-status]")!.textContent).toBe("Card ready");
    await until(() => $$("[data-pane=card] .row").length > 0);
    fake.emit("1300 I main running\n");
    await show("serial-monitor");
    await until(() => $$("[data-line=in]").length === 1);
    expect($$("[data-line]").map((r) => r.querySelector(".port-text")!.textContent)).toEqual(["1300 I main running"]);
  });

  it("offers the firmware's commands in the send field, and no command of the card service", async () => {
    const program = new FakeProgram();
    const fake = new FakePort(program);
    const p = await openPort(fake, addLine);
    await act(() => attach(p, 1000));
    await show("serial-monitor");
    const field = $("[data-input=send]") as HTMLInputElement;
    const list = document.getElementById(field.getAttribute("list")!)!;
    const offered = [...list.querySelectorAll("option")];
    expect(offered.map((o) => o.value)).toEqual(["IR VALUES", "IR SURVEY", "TEST WATCH", "TEST STOP", "TEST OPEN ", "TEST PRESS ", "TEST CLOSE", "STATUS WATCH", "STATUS STOP"]);
    expect(offered.every((o) => o.label.length > 0)).toBe(true);
    expect(offered.some((o) => o.value.startsWith("CARD"))).toBe(false);
    // the hint names the command the typed line belongs to, with its values and what it does
    const type = (text: string) =>
      act(() => {
        field.value = text;
        field.dispatchEvent(new Event("input", { bubbles: true }));
      });
    expect($("[data-hint]")).toBeNull();
    await type("IR S");
    expect($("[data-hint] code")!.textContent).toBe("IR SURVEY");
    expect($("[data-hint] span")!.textContent).toContain("mean and noise");
    await type("IR VALUES");
    expect($("[data-hint] code")!.textContent).toBe("IR VALUES");
    await type("hello");
    expect($("[data-hint]")).toBeNull();
    await type("");
  });
});

describe("a firmware that is still starting", () => {
  it("joins the card once the card service answers the greeting that gave up", async () => {
    const program = new FakeProgram();
    program.files.set("/config.yml", bytes("a: 1\n"));
    const fake = new FakePort(program, { starting: true });
    const p = await openPort(fake, addLine);
    await act(() => attach(p, 50));
    expect($("[data-status]")!.textContent).toContain("without the card service");
    expect(open.value).toBe("serial-monitor");
    await act(() => fake.start());
    await until(() => connection.value !== null);
    expect($("[data-status]")!.textContent).toBe("Card ready");
    expect(open.value).toBe("devices");
  });
});

// Web Serial with its picker and its announcement of a port that came back.
class FakeSerial {
  next: FakePort | null = null;
  // the ports the browser allowed before that are plugged in
  ports: FakePort[] = [];
  private listener: ((event: Event) => void) | null = null;

  async getPorts() {
    return this.ports;
  }

  async requestPort() {
    if (!this.next) throw new Error("no port picked");
    return this.next;
  }

  addEventListener(_type: "connect", listener: (event: Event) => void) {
    this.listener = listener;
  }

  // A port the browser allowed before comes back.
  announce(back: FakePort) {
    return act(async () => {
      this.listener?.({ target: back } as unknown as Event);
      await new Promise((r) => setTimeout(r, 20));
    });
  }
}

describe("a Teensy that comes back", () => {
  // connects through the Connect button to a firmware with the card service
  async function connected() {
    const serial = new FakeSerial();
    Object.defineProperty(navigator, "serial", { value: serial, configurable: true });
    const program = new FakeProgram();
    const fake = new FakePort(program);
    serial.next = fake;
    await act(() => connect());
    expect($("[data-status]")!.textContent).toBe("Card ready");
    expect($("[data-link]")!.textContent).toContain("Pinball firmware 0.1.0 debug");
    return { serial, program, fake };
  }

  const firmware = () => new FakePort(new FakeProgram());

  it("connects again by itself after it went away", async () => {
    const { serial, fake } = await connected();
    await act(async () => {
      fake.goAway();
      await new Promise((r) => setTimeout(r, 20));
    });
    expect(port.value).toBeNull();
    expect(waiting.value).toBe(true);
    expect($("[data-status]")!.textContent).toContain("connects again when it returns");
    expect(await menu("disconnect")).not.toBeNull();
    await serial.announce(firmware());
    await until(() => connection.value !== null);
    expect($("[data-status]")!.textContent).toBe("Card ready");
    expect(waiting.value).toBe(false);
  });

  it("connects again by itself after the restart", async () => {
    const { serial, program } = await connected();
    // the files of the card are read first
    await until(() => status.value.kind !== "busy");
    await click(await menu("restart"));
    await until(() => program.restarts === 1);
    expect(program.restarts).toBe(1);
    expect($("[data-status]")!.textContent).toContain("restarts and connects again");
    await serial.announce(firmware());
    await until(() => connection.value !== null);
    expect($("[data-status]")!.textContent).toBe("Card ready");
  });

  it("tries the open again while the Teensy refuses it", async () => {
    const { serial, fake } = await connected();
    await act(async () => {
      fake.goAway();
      await new Promise((r) => setTimeout(r, 20));
    });
    const back = firmware();
    let refusals = 2;
    const open = back.open.bind(back);
    back.open = async () => {
      if (refusals-- > 0) throw new Error("the port is busy");
      await open();
    };
    await serial.announce(back);
    await until(() => connection.value !== null, REOPEN_PAUSE_MS * 4);
    expect(back.opened).toBe(true);
    expect($("[data-status]")!.textContent).toBe("Card ready");
  });

  it("hands the port to a tool, keeps a returning Teensy for the tool, and takes the port back", async () => {
    const { serial, fake } = await connected();
    await until(() => status.value.kind !== "busy");
    await act(() => releasePort("PlatformIO upload"));
    expect(fake.closed).toBe(true);
    expect(port.value).toBeNull();
    expect($("[data-status]")!.textContent).toBe("The port is with PlatformIO upload");
    expect(await menu("disconnect")).not.toBeNull();
    // the upload restarts the Teensy, which stays with the upload until it returns the port
    const flashed = firmware();
    await serial.announce(flashed);
    expect(flashed.opened).toBe(false);
    serial.ports = [flashed];
    await act(() => takeBackPort());
    await until(() => connection.value !== null);
    expect(released.value).toBeNull();
    expect($("[data-status]")!.textContent).toBe("Card ready");
  });

  it("waits for a Teensy that is not back when the tool returns the port", async () => {
    const { serial } = await connected();
    await until(() => status.value.kind !== "busy");
    await act(() => releasePort("PlatformIO upload"));
    await act(() => takeBackPort());
    expect(waiting.value).toBe(true);
    expect($("[data-status]")!.textContent).toBe("Waiting for the Teensy to return");
    await serial.announce(firmware());
    await until(() => connection.value !== null);
    expect($("[data-status]")!.textContent).toBe("Card ready");
  });

  it("leaves another device's port alone, and stops waiting after Disconnect", async () => {
    const { serial, fake } = await connected();
    await act(async () => {
      fake.goAway();
      await new Promise((r) => setTimeout(r, 20));
    });
    await serial.announce(new FakePort(new FakeProgram(), { vendor: 0x2341 }));
    expect(port.value).toBeNull();
    await click(await menu("disconnect"));
    expect(waiting.value).toBe(false);
    const back = firmware();
    await serial.announce(back);
    expect(back.opened).toBe(false);
    expect(port.value).toBeNull();
  });
});

if (!built) it.skip("the check needs npm run wasm", () => {});
