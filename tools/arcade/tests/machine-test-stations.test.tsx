// @vitest-environment jsdom
// The Machine view's device pages of the operator test: the test's lines read, a page that opens
// its device's station, presses its buttons and shows its values, and the test closed once the
// last device's page goes.
import { render } from "preact";
import { act } from "preact/test-utils";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { readTestLine, testCommands } from "../src/link/test-lines";
import type { TeensyPort } from "../src/link/web-serial";
import { addLine, port } from "../src/ui/machine/connection";
import BallSensors from "../src/ui/machine/pages/BallSensors";
import Solenoids from "../src/ui/machine/pages/Solenoids";
import DrainBeam from "../src/ui/machine/pages/DrainBeam";
import Lights from "../src/ui/machine/pages/Lights";
import MemoryCard from "../src/ui/machine/pages/MemoryCard";
import SeaLion from "../src/ui/machine/pages/SeaLion";
import Separator from "../src/ui/machine/pages/Separator";
import Toggle from "../src/ui/machine/pages/Toggle";
import { section } from "../src/ui/machine/sections";
import { machineModel } from "../src/ui/machine/drawing";
import type { Model } from "../src/state";
import { leaveStation, openStation, station } from "../src/ui/machine/station/session";

// two ball sensors, the first chosen and recorded since the start, the second with a ball on it
const BALL_SENSORS = [
  "TEST ball-sensors-test-view",
  "state=2",
  "fault=",
  "note=",
  "sensors=2",
  "measuring=0",
  "progress=0",
  "cleared=1",
  "channel=4",
  "level=2125",
  "threshold=3400",
  "release=3000",
  "clear=2100",
  "ball=5400",
  "rec_clear=2110",
  "rec_ball=5380",
  "noise=12",
  "name.0=Scoop",
  "name.1=Sensor 9",
  "light.0=1",
  "light.1=0",
  "value.0=212",
  "value.1=540",
  "chosen.0=1",
  "chosen.1=0",
  "pair.0=2",
  "pair.1=0",
].join("\t");

const SOLENOIDS = "TEST solenoids-test-view\tstate=2\tfault=\tnote=\tname.2=Bumper 3\tpull.2=20\thits.2=4\tchosen.2=1\tarm_left=0";

// a drawing with the sea lion, the drain, the bumpers and the scoop, each in a different place
function cutModel(): Model {
  const at = (point: [number, number]) => ({ point });
  return {
    svg: '<svg viewBox="0 0 200 200"><g id="sea-lion" transform="translate(50 50) rotate(36.6)"><rect width="4" height="4"/></g></svg>',
    pf: {
      viewBox: [0, 0, 200, 200],
      lamps: [],
      strips: [],
      items: new Map([
        ["sea-lion", at([50, 50])],
        ["drain", at([100, 180])],
        ["bumper-1", at([60, 100])],
        ["bumper-2", at([80, 110])],
        ["bumper-3", at([60, 120])],
        ["ball-scoop", at([30, 115])],
      ]),
    },
    hw: { spans: new Map() },
  } as unknown as Model;
}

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

describe("the test's lines", () => {
  it("read as the values of a page, the end of the pages and a refusal", () => {
    expect(readTestLine(SOLENOIDS)).toEqual({
      kind: "values",
      layout: "solenoids-test-view",
      values: { state: "2", fault: "", note: "", "name.2": "Bumper 3", "pull.2": "20", "hits.2": "4", "chosen.2": "1", arm_left: "0" },
    });
    expect(readTestLine("TEST END")).toEqual({ kind: "end" });
    expect(readTestLine("TEST FAIL a game runs")).toEqual({ kind: "fail", why: "a game runs" });
    expect(readTestLine("IR 12 34")).toBeUndefined();
    expect(testCommands.press("choose", 2)).toBe("TEST PRESS choose 2");
    expect(testCommands.press("fire")).toBe("TEST PRESS fire");
  });
});

describe("a device's station", () => {
  it("opens with the lines watched, takes its values and refusals, and closes the test at the end", async () => {
    openStation("solenoids");
    expect(sent).toEqual([testCommands.watch, "TEST OPEN solenoids"]);
    expect(station.value.waiting).toBe(true);
    addLine({ t: 0, dir: "in", text: SOLENOIDS });
    expect(station.value.waiting).toBe(false);
    expect(station.value.values["pull.2"]).toBe("20");
    // a line of another page leaves the station waiting
    addLine({ t: 0, dir: "in", text: "TEST card-test-view\tlost=0" });
    expect(station.value.waiting).toBe(true);
    addLine({ t: 0, dir: "in", text: "TEST FAIL a game runs" });
    expect(station.value.failed).toBe("a game runs");
    leaveStation();
    await turn();
    expect(sent.slice(-2)).toEqual([testCommands.close, testCommands.stop]);
    expect(station.value.device).toBeNull();
  });

  it("goes to the next device's station without closing the test", async () => {
    openStation("solenoids");
    leaveStation();
    openStation("separator");
    await turn();
    expect(sent).toEqual([testCommands.watch, "TEST OPEN solenoids", "TEST OPEN separator"]);
    leaveStation();
    await turn();
    expect(sent.slice(-2)).toEqual([testCommands.close, testCommands.stop]);
  });
});

describe("the device pages", () => {
  it("stand in the rail's SERVICE group and work only with the pinball firmware", () => {
    for (const key of ["ball-sensors", "test-sea-lion", "test-solenoids", "test-toggle"]) {
      const s = section(key)!;
      expect(s.group).toBe("SERVICE");
      expect(s.works("firmware")).toBe(true);
      expect(s.works("other")).toBe(false);
    }
  });

  it("show every ball sensor, choose one on a click and draw its value across its levels", async () => {
    await act(() => render(<BallSensors />, root));
    expect(sent).toEqual([testCommands.watch, "TEST OPEN ball-sensors"]);
    await line(BALL_SENSORS);
    expect(all("[data-sensor] header span:first-child").map((s) => s.textContent)).toEqual(["Scoop", "Sensor 9"]);
    expect($("[data-value='value.1']")!.textContent).toBe("540");
    expect($("[data-sensor='0']")!.classList.contains("chosen")).toBe(true);
    expect($("[data-pair='0']")!.textContent).toBe("saved");
    expect($("[data-value=rec_ball]")!.textContent).toBe("538.0");
    expect(all("[data-level]").map((l) => l.getAttribute("data-level"))).toEqual(["ball", "threshold", "release", "clear"]);
    await act(() => ($("[data-sensor='1']") as HTMLButtonElement).click());
    expect(sent.at(-1)).toBe("TEST PRESS choose 1");
  });

  it("record every sensor: the clear track, the ball on each, then the read order", async () => {
    await act(() => render(<BallSensors />, root));
    const recordLine = (cleared: number, pairs: number[], measuring = 0) =>
      line(
        BALL_SENSORS.replace("cleared=1", `cleared=${cleared}`)
          .replace("pair.0=2", `pair.0=${pairs[0]}`)
          .replace("pair.1=0", `pair.1=${pairs[1]}`)
          .replace("measuring=0", `measuring=${measuring}`)
          .replace("progress=0", `progress=${measuring ? 40 : 0}`),
      );
    const pressOf = (label: string) => $(`[data-record] [data-press='${label}']`) as HTMLButtonElement;
    await recordLine(0, [0, 0]);
    expect($("[data-step=clear]")!.classList.contains("now")).toBe(true);
    await act(() => pressOf("MEASURE CLEAR").click());
    expect(sent.at(-1)).toBe("TEST PRESS clear");
    // while it measures, the bar shows how far it came and no button presses
    await recordLine(0, [0, 0], 1);
    expect($("[data-measuring=clear]")!.textContent).toContain("40 %");
    expect(pressOf("MEASURE CLEAR").disabled).toBe(true);
    await recordLine(1, [0, 0]);
    expect($("[data-value=lay]")!.textContent).toBe("Lay the ball on Scoop");
    await act(() => pressOf("MEASURE BALL").click());
    expect(sent.at(-1)).toBe("TEST PRESS ball 0");
    await recordLine(1, [1, 0]);
    expect($("[data-value=lay]")!.textContent).toBe("Lay the ball on Sensor 9");
    expect($("[data-step='ball.0']")!.classList.contains("done")).toBe(true);
    await recordLine(1, [1, 1]);
    expect($("[data-step=order]")!.classList.contains("now")).toBe(true);
    await act(() => pressOf("SET ORDER").click());
    expect(sent.at(-1)).toBe("TEST PRESS order");
    expect(pressOf("RESTART")).not.toBeNull();
  });

  it("show every coil, press each coil's buttons and fire the ticked coils together", async () => {
    await act(() => render(<Solenoids />, root));
    expect(sent).toEqual([testCommands.watch, "TEST OPEN solenoids"]);
    expect($("[data-waiting]")).not.toBeNull();
    await line(SOLENOIDS);
    expect($("[data-waiting]")).toBeNull();
    expect($("[data-value='pull.2']")!.textContent).toBe("20 ms");
    expect($("[data-value='hits.2']")!.textContent).toBe("4");
    expect($("[data-coil='2']")!.classList.contains("chosen")).toBe(true);
    await act(() => {
      ($("[data-coil='2'] [data-press=FIRE]") as HTMLButtonElement).click();
    });
    expect(sent.at(-1)).toBe("TEST PRESS fire_coil 2");
    await act(() => ($("[data-coil='1'] [data-press='+']") as HTMLButtonElement).click());
    expect(sent.at(-1)).toBe("TEST PRESS longer 1");
    await act(() => ($("[data-coil='1'] [data-press='−']") as HTMLButtonElement).click());
    expect(sent.at(-1)).toBe("TEST PRESS shorter 1");
    // a tick goes to the machine, and shows once the machine names the coil chosen
    const tick = (c: number) => $(`[data-coil='${c}'] input`) as HTMLInputElement;
    expect([tick(0).checked, tick(2).checked]).toEqual([false, true]);
    await act(() => tick(0).click());
    expect(sent.at(-1)).toBe("TEST PRESS choose 0");
    await line(`${SOLENOIDS}\tchosen.0=1`);
    expect([tick(0).checked, tick(2).checked]).toEqual([true, true]);
    await act(() => ($("[data-press='FIRE TICKED']") as HTMLButtonElement).click());
    expect(sent.at(-1)).toBe("TEST PRESS fire");
    await act(() => ($("[data-press='FIRE ALL BUMPERS']") as HTMLButtonElement).click());
    expect(sent.at(-1)).toBe("TEST PRESS bumpers");
    await line(SOLENOIDS.replace("note=", "note=A coil still pulls or cools"));
    expect($("[data-note]")!.textContent).toBe("A coil still pulls or cools");
  });

  it("each open their device's station and show its values", async () => {
    const pages = [
      { Page: SeaLion, device: "sea-lion", values: "degrees=42\tturns=1\tneedle=420", shows: "[data-value=degrees]", text: "42°" },
      { Page: DrainBeam, device: "drain-beam", values: "blocked=0\tball=1\tclear=0", shows: "[data-value=beam]", text: "Ball in the beam" },
      { Page: Separator, device: "separator", values: "name.0=Start\tvalue.0=30\tunit.0=deg", shows: "[data-value='value.0']", text: "30°" },
      { Page: Lights, device: "lights", values: "mode=SINGLE\tlamp=second\tplace=2\tlamps=3", shows: "[data-value=lamp]", text: "second (2 of 3)" },
      { Page: MemoryCard, device: "card", values: "result=passed in 14 ms\tlost=0", shows: "[data-value=result]", text: "passed in 14 ms" },
      { Page: Toggle, device: "toggle", values: "position=1\tup=0", shows: "[data-value=position]", text: "1" },
    ];
    for (const { Page, device, values, shows, text } of pages) {
      sent = [];
      await act(() => render(<Page />, root));
      expect(sent).toContain(`TEST OPEN ${device}`);
      await line(`TEST ${device}-test-view\t${values}`);
      expect($(shows)!.textContent, device).toBe(text);
      await act(() => render(null, root));
    }
  });

  it("turn the sea lion inside its compass, put the ball in the drain and flash a bumper that pulls", async () => {
    machineModel.value = cutModel();
    await act(() => render(<SeaLion />, root));
    await line("TEST sea-lion-test-view\tdegrees=42\tturns=0\tneedle=420");
    expect($("[data-cutout=sea-lion] [id=sea-lion]")!.getAttribute("transform")).toBe("translate(50 50) rotate(36.6) rotate(42)");
    expect($("[data-angle]")!.getAttribute("data-angle")).toBe("42");
    await act(() => render(<DrainBeam />, root));
    await line("TEST drain-beam-test-view\tball=1\tclear=0");
    expect($("[data-cutout=drain] [data-beam]")!.getAttribute("data-beam")).toBe("broken");
    await act(() => render(<Solenoids />, root));
    await line("TEST solenoids-test-view\thits.2=4\tball.2=0\tarm_left=0");
    expect($("[data-coil-cut='2'] .flash")!.getAttribute("data-hits")).toBe("4");
    expect($("[data-coil-cut='2'] .touch")).not.toBeNull();
    expect($("[data-coil-cut='1'] .touch")).toBeNull();
    machineModel.value = null;
  });

  it("stand the servo's horn level at the start and turned by the span to the end at the end", async () => {
    await act(() => render(<Separator />, root));
    await line("TEST separator-test-view\tvalue.0=30\tvalue.1=75\tvalue.2=90\tposition=at the start");
    expect($("[data-servo-angle]")!.getAttribute("data-servo-angle")).toBe("0");
    await line("TEST separator-test-view\tvalue.0=30\tvalue.1=75\tvalue.2=9000\tposition=at the end");
    expect($("[data-servo-angle]")!.getAttribute("data-servo-angle")).toBe("45");
    // the horn turns up, which the drawing's frame with y pointing down writes as a turn against the clock
    await act(() => new Promise((r) => setTimeout(r, 100)));
    expect($("[data-servo-angle] g:not(.sweep)")!.getAttribute("transform")).toMatch(/^rotate\(-45 /);
  });

  it("count the drain beam's balls and the toggle's flips while the page shows", async () => {
    await act(() => render(<DrainBeam />, root));
    for (const ball of [0, 1, 0, 1, 0]) await line(`TEST drain-beam-test-view\tball=${ball}\tclear=${1 - ball}`);
    expect($("[data-value=passes]")!.textContent).toBe("2");
    expect($("[data-value=beam]")!.textContent).toBe("Beam clear");
    await act(() => render(<Toggle />, root));
    for (const position of [1, 0, 1]) await line(`TEST toggle-test-view\tposition=${position}`);
    expect($("[data-value=flips]")!.textContent).toBe("2");
    expect(all("[data-log=flips] li")).toHaveLength(2);
  });

  it("light the lamp or the strip a click on the drawing picks, and mark it lit alone", async () => {
    // a drawing with two lamps, the second third in the firmware's order
    machineModel.value = {
      svg: '<svg viewBox="0 0 100 100"></svg>',
      pf: {
        viewBox: [0, 0, 100, 100],
        lamps: [{ id: "lamp-a", point: [10, 10], r: 2 }, { id: "lamp-b", point: [50, 50], r: 2 }],
        strips: [
          { id: "left", label: "Perimeter left (chain A)", firmware: "perimeterLeft", leds: [{ id: "l0", point: [2, 20], hidden: false }] },
          { id: "ceiling", label: "Diorama ceiling", firmware: "ceiling", leds: [{ id: "c0", point: [40, -30], hidden: false }] },
        ],
      },
      hw: { spans: new Map([["lamp-a", { name: "first", index: 0 }], ["lamp-b", { name: "third", index: 2 }]]) },
    } as unknown as Model;
    await act(() => render(<Lights />, root));
    await line("TEST lights-test-view\tmode=single lamp\tlamp=third\tplace=3\tlamps=3");
    expect($("[data-lamp-place='3']")!.classList.contains("lit")).toBe(true);
    expect($("[data-lamp-place='1']")!.classList.contains("lit")).toBe(false);
    await act(() => {
      $("[data-lamp-place='1']")!.dispatchEvent(new MouseEvent("click", { bubbles: true }));
    });
    expect(sent.at(-1)).toBe("TEST PRESS single 1");
    // the left perimeter on the playfield, the ceiling in the diorama, each lit alone by a click
    expect($("[data-map=playfield] [data-strip='1']")).not.toBeNull();
    expect($("[data-map=diorama] [data-strip='3']")).not.toBeNull();
    await act(() => {
      $("[data-strip='3']")!.dispatchEvent(new MouseEvent("click", { bubbles: true }));
    });
    expect(sent.at(-1)).toBe("TEST PRESS strip 3");
    await line("TEST lights-test-view	mode=strip	lamp=	place=3	lamps=3	strip=3");
    expect($("[data-strip='3']")!.classList.contains("lit")).toBe(true);
    expect($("[data-lamp-place='3']")!.classList.contains("lit")).toBe(false);
    expect($("[data-value=lamp]")!.textContent).toContain("Diorama ceiling");
    machineModel.value = null;
  });

  it("light a playfield lamp by its place", async () => {
    await act(() => render(<Lights />, root));
    await line("TEST lights-test-view\tmode=OFF\tlamps=3");
    const input = $("[data-input=place]") as HTMLInputElement;
    await act(() => {
      input.value = "3";
      input.dispatchEvent(new Event("input", { bubbles: true }));
    });
    await act(() => {
      ($("[data-press='Light']") as HTMLButtonElement).click();
    });
    expect(sent.at(-1)).toBe("TEST PRESS single 3");
  });
});
