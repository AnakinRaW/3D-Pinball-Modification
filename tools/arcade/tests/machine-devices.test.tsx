// @vitest-environment jsdom
// The Machine view's Devices page: the firmware's status lines read, watched while the page shows,
// a tile for every tile of the warning lights with its light and its gauges, and a click on a tile
// that opens the device's page.
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { readStatusLine, statusCommands, TILES } from "../src/link/status-lines";
import type { TeensyPort } from "../src/link/web-serial";
import { addLine, port } from "../src/ui/machine/connection";
import { open } from "../src/ui/machine/Machine";
import Devices from "../src/ui/machine/pages/Devices";

const STATUS = [
  "STATUS",
  "tile.0=2",
  "tile.1=4",
  "tile.2=2",
  "angle=423",
  "turns=1",
  "beam=1",
  "ball.0=0",
  "ball.1=1",
  "ball.2=0",
  "armed=1",
  "pulls.0=1",
  "pulls.1=1",
  "pulls.2=1",
  "pulls.3=1",
  "servo=1",
  "servo_start=30",
  "servo_end=75",
  "servo_speed=90",
  "playfield=40",
  "ambient=25",
  "toggle=1",
  "contacts=1056",
  "closures=4",
  "last_closed=5",
  "lost=3",
  "ir.4=0",
  "ir.9=1",
  "ir.2=2",
  "testing=1",
].join("\t");

let root: HTMLElement;
let sent: string[];
const $ = (sel: string) => root.querySelector(sel);
const all = (sel: string) => [...root.querySelectorAll(sel)];
const turn = () => act(() => new Promise((r) => setTimeout(r, 0)));
const line = (text: string) => act(() => addLine({ t: 0, dir: "in", text }));

beforeEach(() => {
  root = document.createElement("div");
  document.body.appendChild(root);
  sent = [];
  port.value = { send: vi.fn(async (t: string) => void sent.push(t)) } as unknown as TeensyPort;
});

afterEach(async () => {
  render(null, root);
  root.remove();
  await turn();
  port.value = null;
});

describe("the status lines", () => {
  it("read as the machine's values, nothing for a line of anything else", () => {
    expect(readStatusLine("STATUS\ttile.0=2\tangle=423\tfault=")).toEqual({ "tile.0": "2", angle: "423", fault: "" });
    expect(readStatusLine("STATUS FAIL unknown command")).toBeUndefined();
    expect(readStatusLine("TEST END")).toBeUndefined();
    expect(statusCommands).toEqual({ watch: "STATUS WATCH", stop: "STATUS STOP" });
  });
});

describe("the Devices page", () => {
  it("watches the status lines while it shows and stops them when it goes", async () => {
    await act(() => render(<Devices />, root));
    await turn();
    expect(sent).toEqual(["STATUS WATCH"]);
    render(null, root);
    await turn();
    expect(sent).toEqual(["STATUS WATCH", "STATUS STOP"]);
  });

  it("shows a tile for every tile of the warning lights, its light and dashes before a line came", async () => {
    await act(() => render(<Devices />, root));
    expect(all("[data-tile]").map((t) => t.querySelector("header span")!.textContent)).toEqual([...TILES]);
    expect($("[data-tile='0'] .device-word")!.textContent).toBe("–");
    expect($(".station-chip")!.textContent).toBe("No machine");
    expect($("[data-gauge=angle] b")!.textContent).toBe("–°");
  });

  it("draws the machine's values as gauges", async () => {
    await act(() => render(<Devices />, root));
    await line(STATUS);
    expect($("[data-tile='0'] .device-word")!.textContent).toBe("Works");
    expect($("[data-tile='1'] .device-word")!.textContent).toBe("Failed");
    expect($(".station-chip")!.textContent).toBe("Live");
    expect(root.textContent).toContain("The operator test runs");
    expect($("[data-gauge=angle] b")!.textContent).toBe("42°");
    expect($("[data-gauge=angle] .gauge-figure span")!.textContent).toBe("turn 1");
    expect($("[data-value=beam]")!.textContent).toBe("Ball in the beam");
    expect(all("[data-gauge=coils] .disc").map((p) => p.textContent)).toEqual(["1", "2", "3", "Scoop"]);
    expect(all("[data-gauge=coils] .disc.on").map((p) => p.textContent)).toEqual(["2"]);
    expect($("[data-value='pulls.3']")!.textContent).toBe("1 pull");
    expect($("[data-gauge=coils] .flash")).toBeNull();
    expect($("[data-value=armed]")!.textContent).toBe("Armed");
    expect($("[data-gauge=servo] b")!.textContent).toBe("45°");
    expect($("[data-gauge=playfield] b")!.textContent).toBe("40%");
    expect($("[data-gauge=ambient] b")!.textContent).toBe("25%");
    expect($("[data-gauge=toggle]")!.getAttribute("data-position")).toBe("1");
    expect($("[data-value=lost]")!.textContent).toContain("3");
    // the ball sensors in the read order, the one with the ball lit and the failed one red
    expect(all("[data-gauge=sensors] [data-sensor]").map((s) => [s.textContent, s.getAttribute("data-state")])).toEqual([
      ["4", "clear"],
      ["9", "ball"],
      ["2", "failed"],
    ]);
    expect($("[data-value=balls-on]")!.textContent).toBe("1 ball on a sensor");
  });

  it("flashes a coil at a pull it starts while the page shows, the scoop as much as a bumper", async () => {
    await act(() => render(<Devices />, root));
    await line(STATUS);
    await line(STATUS.replace("pulls.3=1", "pulls.3=2"));
    expect($("[data-coil='3'] .flash")!.getAttribute("data-pulls")).toBe("2");
    expect($("[data-value='pulls.3']")!.textContent).toBe("2 pulls");
    expect($("[data-coil='0'] .flash")).toBeNull();
  });

  it("shows each hit target of the config lit while its contact is closed", async () => {
    await act(() => render(<Devices />, root));
    await line(STATUS);
    // contacts=1056 closes E-6 and E-11: the top bell and the test target
    const targets = all("[data-tile='4'] [data-sensor]").map((e) => [e.getAttribute("data-sensor"), e.getAttribute("data-state")]);
    expect(targets).toEqual([
      ["4", "clear"],
      ["5", "clear"],
      ["6", "ball"],
      ["7", "clear"],
      ["11", "ball"],
    ]);
    expect($("[data-value='closed']")!.textContent).toBe("Top bell, Test target");
    await line(STATUS.replace("contacts=1056", "contacts=0"));
    expect($("[data-value='closed']")!.textContent).toBe("All open");
  });

  it("flashes a hit target at each closure the page sees, however short", async () => {
    await act(() => render(<Devices />, root));
    await line(STATUS);
    expect($("[data-tile='4'] .flash")).toBeNull();
    // E-11 closed and opened between two lines: last_closed is its pin 10
    await line(STATUS.replace("contacts=1056", "contacts=0").replace("closures=4", "closures=5").replace("last_closed=5", "last_closed=10"));
    expect($("[data-tile='4'] [data-sensor='11'] .flash")!.getAttribute("data-hits")).toBe("5");
    expect($("[data-tile='4'] [data-sensor='6'] .flash")).toBeNull();
    expect($("[data-value='closures']")!.textContent).toBe("5 hits");
  });

  it("shows the ball store's front and back foil lit under a ball, and a flash at each closure", async () => {
    await act(() => render(<Devices />, root));
    const foils = () => all("[data-gauge=store] [data-foil]").map((e) => [e.textContent, e.getAttribute("data-state")]);
    expect(foils()).toEqual([
      ["Front", "none"],
      ["Back", "none"],
    ]);
    await line(STATUS);
    expect(foils()).toEqual([
      ["Front", "clear"],
      ["Back", "clear"],
    ]);
    await line(STATUS.replace("contacts=1056", "contacts=2"));
    expect(foils()[0]).toEqual(["Front", "ball"]);
    await line(STATUS.replace("contacts=1056", "contacts=1"));
    expect(foils()).toEqual([
      ["Front", "clear"],
      ["Back", "ball"],
    ]);
    // E-2 closed and opened between two lines: last_closed is its pin 1
    await line(STATUS.replace("contacts=1056", "contacts=0").replace("closures=4", "closures=5").replace("last_closed=5", "last_closed=1"));
    expect($("[data-foil='2'] .flash")!.getAttribute("data-hits")).toBe("5");
    expect($("[data-foil='1'] .flash")).toBeNull();
  });

  it("opens a device's page on a click of its tile, and nothing from a tile without a page", async () => {
    open.value = "devices";
    await act(() => render(<Devices />, root));
    await act(() => ($("[data-tile='5']") as HTMLElement).click());
    expect(open.value).toBe("test-separator");
    open.value = "devices";
    await act(() => ($("[data-tile='4']") as HTMLElement).click());
    expect(open.value).toBe("devices");
    expect($("[data-tile='4']")!.getAttribute("role")).toBeNull();
  });
});
