// @vitest-environment jsdom
// The Machine view's game settings in jsdom, over the fake card service: the settings file read and
// written as the firmware reads and writes it, the defaults loaded and marked, and the reset of a
// game's statistics.
import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it } from "vitest";
import { CardLink } from "../src/link/card-link";
import type { RuleSetting } from "../src/sim/game-check";
import { lightsOptions } from "../src/sim/lights";
import { connection, status } from "../src/ui/machine/connection";
import { MachineView, open } from "../src/ui/machine/Machine";
import { readSettings, readValue, writeSettings } from "../src/ui/machine/pages/GameSettings";
import { bytes, FakeProgram, text } from "./fake-program";

const wasm = resolve("src/wasm/simulator.wasm");
const built = existsSync(wasm);
if (built) lightsOptions.wasmBinary = readFileSync(wasm);

let root: HTMLElement;
const $ = (sel: string) => root.querySelector(sel);
const click = (el: Element | null) =>
  act(() => {
    el!.dispatchEvent(new MouseEvent("click", { bubbles: true }));
  });

async function until(ready: () => boolean, ms = 4000) {
  for (let i = 0; i < ms / 20 && !ready(); i++) await act(() => new Promise((r) => setTimeout(r, 20)));
}

const BALLS: RuleSetting = { name: "rounds", label: "Balls", start: 3, min: 1, max: 5, options: [], shared: false };
const LEVEL: RuleSetting = { name: "level", label: "Difficulty", start: 0, min: 0, max: 1, options: ["easy", "hard"], shared: false };

beforeEach(() => {
  root = document.createElement("div");
  document.body.appendChild(root);
});

afterEach(() => {
  render(null, root);
  root.remove();
  connection.value = null;
  status.value = { kind: "off" };
  open.value = "files";
});

describe("the settings file", () => {
  it("is read as the firmware reads it and written as the firmware writes it", () => {
    expect(readValue(BALLS, 5)).toBe(5);
    expect(readValue(BALLS, 6)).toBeNull();
    expect(readValue(BALLS, "many")).toBeNull();
    expect(readValue(LEVEL, "hard")).toBe(1);
    expect(readValue(LEVEL, "brutal")).toBeNull();
    expect(readSettings([BALLS, LEVEL], "rounds: 9\nlevel: hard\n")).toEqual([3, 1]);
    expect(readSettings([BALLS, LEVEL], "rounds: [")).toEqual([3, 0]);
    expect(readSettings([BALLS, LEVEL], undefined)).toEqual([3, 0]);
    expect(writeSettings([BALLS, LEVEL], [1, 1])).toBe("rounds: 1\nlevel: hard\n");
  });
});

describe.skipIf(!built)("the game settings page", () => {
  const GAME =
    "format: 1\ntitle: Rated\nsettings:\n  rounds: {label: Balls, default: 3, min: 1, max: 5}\n" +
    "  level: {label: Difficulty, default: easy, options: [easy, hard]}\n" +
    "variables:\n  played: {scope: machine, title: Games played}\n";

  async function opened(program: FakeProgram) {
    await act(() => {
      connection.value = { link: new CardLink(program), close: async () => {} };
      open.value = "game-settings";
    });
    await act(() => render(<MachineView />, root));
    await until(() => status.value.kind !== "busy" && !!$("[data-game]"));
  }

  it("reads a game's settings, marks a value off its default, loads the defaults and writes the file", { timeout: 15000 }, async () => {
    const program = new FakeProgram();
    program.files.set("/games/rated/game.yml", bytes(GAME));
    program.files.set("/games/rated/modes/base.yml", bytes("priority: 0\n"));
    program.files.set("/games/rated/settings.yml", bytes("rounds: 5\n"));
    await opened(program);
    expect($("[data-pick=rated] .detail")!.textContent).toBe("2 settings");
    const rounds = $("[data-setting=rounds]")!;
    expect((rounds.querySelector("input") as HTMLInputElement).value).toBe("5");
    expect(rounds.classList.contains("changed")).toBe(true);
    expect($("[data-setting=level]")!.classList.contains("changed")).toBe(false);
    click($("[data-action=defaults]"));
    expect((rounds.querySelector("input") as HTMLInputElement).value).toBe("3");
    expect($("[data-setting=rounds]")!.classList.contains("changed")).toBe(false);
    await act(() => {
      const select = $("[data-setting=level] select") as HTMLSelectElement;
      select.value = "1";
      select.dispatchEvent(new Event("change", { bubbles: true }));
    });
    click($("[data-action=write]"));
    await until(() => text(program.files.get("/games/rated/settings.yml")!) === "rounds: 3\nlevel: hard\n");
    expect(text(program.files.get("/games/rated/settings.yml")!)).toBe("rounds: 3\nlevel: hard\n");
  });

  it("resets the statistics after a second press, and Cancel leaves them", { timeout: 15000 }, async () => {
    const program = new FakeProgram();
    program.files.set("/games/rated/game.yml", bytes(GAME));
    program.files.set("/games/rated/modes/base.yml", bytes("priority: 0\n"));
    program.files.set("/games/rated/highscores.yml", bytes("scores:\n  - {name: ANNA, score: 1200}\n"));
    program.files.set("/games/rated/machine.yml", bytes("played: 7\n"));
    program.files.set("/names.yml", bytes("names: [ANNA]\n"));
    await opened(program);
    click($("[data-action=ask-reset]"));
    click($("[data-action=cancel]"));
    expect(program.files.has("/games/rated/highscores.yml")).toBe(true);
    click($("[data-action=ask-reset]"));
    click($("[data-action=reset]"));
    await until(() => !program.files.has("/games/rated/machine.yml"));
    expect(program.files.has("/games/rated/highscores.yml")).toBe(false);
    expect(program.files.has("/games/rated/machine.yml")).toBe(false);
    expect(program.files.has("/names.yml")).toBe(true);
    expect(($("[data-action=ask-reset]") as HTMLButtonElement).disabled).toBe(true);
  });
});
