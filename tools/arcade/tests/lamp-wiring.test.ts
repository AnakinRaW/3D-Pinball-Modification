// The lamps of the machine config as the lamp editor changes them: their order on the wire, the
// chains, the shares and the named groups, and the text of the file, which keeps what did not change.
import { mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import type { IncomingMessage, ServerResponse } from "node:http";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { Readable } from "node:stream";
import { describe, expect, it } from "vitest";
import { MACHINE_CONFIG_PATH, writeMachineConfig } from "../server/machine-config";
import { configProblems, loadConfig } from "../src/model/config";
import { schemaProblems } from "../src/model/config-schema";
import {
  alongWire, configLampName, lampOf, putBefore, putInGroup, removeGroup, sectionOf, setChain, setCount, setGroup, setLeds, setShare, takeOff, wiringOf, writeWiring,
  gapBetween, inGap, lit3a, litLeds, setLit3a, setGaps, setStripCount, type Wiring,
} from "../src/model/lamp-wiring";
import { sources } from "../src/sources";
import { loadModel } from "../src/state";

const text = sources.configYml.replace(/\r\n/g, "\n");
const SMALL = `lamps:
  ceiling: { chain: C, leds: 4 }
  playfield_lower:
    chain: D # the lower strip
    leds: 5
    lamps:
      # the first insert
      a: 0
      b: [1, 2] # a wide one
      c: 4
  playfield_middle:
    chain: E
    leds: 1
    lamps:
      d: 0
  # the shares
  led_shares:
    b: 1
  groups:
    all: [a, b, c]
audio:
  music_volume: 0.5
`;
const small = wiringOf(SMALL);
const lower = (w: Wiring) => Object.fromEntries(w.lamps.playfield_lower.map((l) => [l.name, l.leds]));

describe("the lamps along the wire", () => {
  it("move up behind a lamp taken off, and keep an LED no lamp takes", () => {
    const w = takeOff(small, "b");
    expect(lower(w)).toEqual({ a: [0], c: [2] });
    expect(w.counts.playfield_lower).toBe(3);
    expect(takeOff(w, "b")).toBe(w);
  });
  it("move on behind a lamp put before another, on the same chain or on another", () => {
    expect(lower(putBefore(small, "c", "playfield_lower", "a"))).toEqual({ c: [0], a: [1], b: [2, 3] });
    const w = putBefore(small, "b", "playfield_middle", "d");
    expect(lower(w)).toEqual({ a: [0], c: [2] });
    expect(w.lamps.playfield_middle).toEqual([{ name: "b", leds: [0, 1] }, { name: "d", leds: [2] }]);
    expect(w.counts).toMatchObject({ playfield_lower: 3, playfield_middle: 3 });
    expect(sectionOf(w, "b")).toBe("playfield_middle");
    expect(putBefore(small, "a", "playfield_lower", "a")).toBe(small);
  });
  it("take a lamp without LEDs at the chain's end, and wire a chain anew in the order given", () => {
    const w = putBefore(small, "new", "playfield_lower", null);
    expect(lampOf(w, "new")!.leds).toEqual([5]);
    const order = ["c", "a", "b"];
    const again = order.reduce((x, n) => putBefore(x, n, "playfield_lower", null), takeOff(w, "new"));
    expect(alongWire(again, "playfield_lower").map((l) => l.name)).toEqual(order);
  });
  it("move with a lamp's count of LEDs, and stay where a lamp takes the LEDs named", () => {
    const w = setCount(small, "a", 3);
    expect(lower(w)).toEqual({ a: [0, 1, 2], b: [3, 4], c: [6] });
    expect(w.counts.playfield_lower).toBe(7);
    const last = setCount(small, "c", 2);
    expect(lower(last)).toEqual({ a: [0], b: [1, 2], c: [4, 5] });
    expect(last.counts.playfield_lower).toBe(6);
    expect(setCount(small, "c", 0)).toBe(small);
    expect(lower(setLeds(small, "a", [3, 7]))).toEqual({ a: [3, 7], b: [1, 2], c: [4] });
    expect(setLeds(small, "a", [3, 7]).counts.playfield_lower).toBe(8);
  });
});

describe("the chains, the shares and the groups", () => {
  it("swap two groups' chains, so no chain is taken twice", () => {
    expect(setChain(small, "ceiling", "D").chains).toMatchObject({ ceiling: "D", playfield_lower: "C" });
    expect(setChain(small, "ceiling", "F").chains).toMatchObject({ ceiling: "F", playfield_lower: "D" });
  });
  it("set and take away a share, and order a group's lamps", () => {
    expect(setShare(small, "a", 0.5).shares).toEqual({ b: 1, a: 0.5 });
    expect(setShare(small, "b", null).shares).toEqual({});
    expect(putInGroup(small, "all", "c", "a").groups.all).toEqual(["c", "a", "b"]);
    expect(putInGroup(small, "all", "d", null).groups.all).toEqual(["a", "b", "c", "d"]);
    expect(removeGroup(small, "all").groups).toEqual({});
  });
});

describe("the LEDs lit with the 3 A adapter", () => {
  it("are every second one from three LEDs on, or the ones set, and share the color", () => {
    expect([1, 2, 3, 4, 5].map((n) => lit3a(setCount(small, "c", n), "c"))).toEqual([[0], [0, 1], [0, 2], [0, 2], [0, 2, 4]]);
    const three = setCount(small, "c", 3);
    expect(litLeds(three, "c", 3)).toEqual({ leds: [4, 6], value: 128 });
    expect(litLeds(three, "c", 6)).toEqual({ leds: [4, 5, 6], value: 85 });
    expect(litLeds(setLit3a(small, "b", [1]), "b", 3)).toEqual({ leds: [2], value: 255 });
    // the ones the count gives need no entry
    expect(setLit3a(three, "c", [2, 0]).leds3a).toEqual({});
  });
  it("stand in the file by their numbers, move along the wire with their lamp, and go with another count", () => {
    const set = setLit3a(small, "b", [1]);
    const out = writeWiring(SMALL, set);
    expect(out).toContain("  leds_3a:\n    b: [2]\n");
    expect(wiringOf(out)).toEqual(set);
    expect(schemaProblems(out)).toEqual([]);
    expect(writeWiring(out, wiringOf(out))).toBe(out);
    expect(writeWiring(out, putBefore(wiringOf(out), "b", "playfield_lower", null))).toContain("    b: [4]\n");
    expect(writeWiring(out, setCount(wiringOf(out), "b", 3))).not.toContain("leds_3a");
    expect(writeWiring(out, takeOff(wiringOf(out), "b"))).not.toContain("leds_3a");
  });
});

describe("the file", () => {
  it("stays as it is without a change", () => {
    expect(writeWiring(text, wiringOf(text))).toBe(text);
    expect(writeWiring(SMALL, small)).toBe(SMALL);
  });
  it("changes only the entries that changed, with every comment kept", () => {
    const w = setGroup(setShare(setChain(putBefore(small, "c", "playfield_lower", "b"), "ceiling", "F"), "c", 0.5), "pair", ["a", "c"]);
    expect(writeWiring(SMALL, w)).toBe(
      SMALL.replace("chain: C", "chain: F")
        .replace("      b: [1, 2] # a wide one\n      c: 4\n", "      c: 1\n      b: [2, 3] # a wide one\n")
        .replace("    b: 1\n", "    b: 1\n    c: 0.5\n")
        .replace("[a, b, c]\n", "[a, b, c]\n    pair: [a, c]\n"),
    );
  });
  it("loses the key of a map that ran empty, and gains it again", () => {
    const none = writeWiring(SMALL, removeGroup(setShare(small, "b", null), "all"));
    expect(none).not.toMatch(/led_shares|groups/);
    expect(wiringOf(none)).toMatchObject({ shares: {}, groups: {} });
    const back = writeWiring(none, small);
    expect(wiringOf(back)).toEqual(small);
    expect(back).toContain("audio:\n  music_volume: 0.5\n");
    const empty = [..."abc"].reduce((w, n) => takeOff(w, n), small);
    const emptied = writeWiring(SMALL, empty);
    expect(wiringOf(emptied)).toEqual(empty);
    expect(wiringOf(writeWiring(emptied, small))).toEqual(small);
  });
  it("holds a new wiring of the machine's config that the firmware's rules take", () => {
    let w = wiringOf(text);
    w = putBefore(w, "scoop", "playfield_upper", "insert_2", 3);
    w = setCount(w, "star_100", 2);
    w = setChain(w, "ceiling", "F");
    const out = writeWiring(text, w);
    expect(wiringOf(out)).toEqual(w);
    expect(schemaProblems(out)).toEqual([]);
    expect(configProblems(loadConfig(out))).toEqual([]);
    // nothing outside the lamps moved
    expect(out.slice(out.indexOf("\naudio:"))).toBe(text.slice(text.indexOf("\naudio:")));
    expect(out.slice(0, out.indexOf("\nlamps:"))).toBe(text.slice(0, text.indexOf("\nlamps:")));
  });
  it("names the drawing's lamps as the config does", () => {
    const { pf } = loadModel(sources);
    const wired = wiringOf(text);
    for (const l of pf.lamps) expect(lampOf(wired, configLampName(l.id)), l.id).toBeDefined();
  });
});

describe("a strip's gaps", () => {
  it("keep the order of the LEDs, join where they touch, and leave the file alone where nothing changed", () => {
    const w = setGaps(small, "ceiling", [gapBetween(9, 8), [2, 2], [4, 1], [20, 0]]);
    expect(w.gaps.ceiling).toEqual([[2, 3], [8, 2]]);
    expect([1, 2, 4, 5, 8].map((led) => inGap(w, "ceiling", led))).toEqual([false, true, true, false, true]);
    const out = writeWiring(SMALL, setStripCount(w, "ceiling", 6));
    expect(out).toContain("  ceiling: { chain: C, leds: 6, gaps: [[2, 3], [8, 2]] }\n");
    expect(writeWiring(out, wiringOf(out))).toBe(out);
    expect(writeWiring(SMALL, setGaps(small, "ceiling", []))).toBe(SMALL);
    expect(writeWiring(out, setGaps(wiringOf(out), "ceiling", []))).toContain("gaps: [] }");
    expect(wiringOf(text).gaps.perimeter_left).toEqual(loadConfig(text).groups.perimeter_left!.gaps);
  });
});

describe("the dev server's writer of the machine config", () => {
  const post = (file: string, body: string, url = MACHINE_CONFIG_PATH) =>
    new Promise<[number, string]>((done) => {
      const request = Object.assign(Readable.from([Buffer.from(body)]), { url, method: "POST" }) as unknown as IncomingMessage;
      const response = { statusCode: 200, setHeader() {}, end: (said: string) => done([response.statusCode, said]) };
      if (!writeMachineConfig(file, request, response as unknown as ServerResponse)) done([0, ""]);
    });

  it("writes the file with its line ends, and refuses what holds no lamps", async () => {
    const file = join(mkdtempSync(join(tmpdir(), "lamps-")), "config.yml");
    writeFileSync(file, SMALL.replace(/\n/g, "\r\n"));
    const next = writeWiring(SMALL, setChain(small, "ceiling", "A"));
    expect((await post(file, next))[0]).toBe(200);
    expect(readFileSync(file, "utf8")).toBe(next.replace(/\n/g, "\r\n"));
    expect((await post(file, "audio: 1\n"))[0]).toBe(400);
    expect((await post(file, "lamps: ["))[0]).toBe(400);
    expect(await post(file, next, "/elsewhere")).toEqual([0, ""]);
    expect(readFileSync(file, "utf8")).toBe(next.replace(/\n/g, "\r\n"));
  });
});
