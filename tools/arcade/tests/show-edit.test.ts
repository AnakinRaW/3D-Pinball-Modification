// The Lights tab's edits of a .lights file as changes to its text: a step moved, stretched, given a
// key, added and taken out, each keeping the file's comments, its order and a step's flow style.
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import { describe, expect, it } from "vitest";
import {
  addStep,
  applyChange,
  moveStep,
  removeStep,
  resizeStep,
  setStepKey,
  setStepKeys,
  showOf,
  stepValue,
  written,
  type Change,
} from "../src/ui/studio/tabs/lights/show-edit";

const SHOW = `# a show
name: demo
loop: false
steps:
  # the background
  - {at: 0, track: 0, lamps: stars, effect: set, a: red}
  - {at: "+100", track: 1, lamps: [scoop, drain], effect: blink, a: blue, on: 50, off: 50, for: 400}   # blinks
  - {at: "+200", track: 1, strip: ambient, effect: pulse, a: {palette: rainbow, by: position}, period: 900}
`;

const BLOCK = `name: block
steps:
  - at: 0
    lamps: stars
    effect: set
    a: red
  # the second
  - at: 500
    strip: ceiling
    effect: fade
    a: black
    ms: 300
`;

const apply = (text: string, c: Change | null) => {
  expect(c).not.toBeNull();
  return applyChange(text, c!);
};
const lines = (text: string) => text.split("\n");

describe("reading a show", () => {
  it("works out each step's time, its length and its targets", () => {
    const show = showOf(SHOW);
    expect(show.name).toBe("demo");
    expect(show.loop).toBe(false);
    expect(show.steps.map((s) => [s.atMs, s.forMs, s.track, s.effect])).toEqual([
      [0, null, 0, "set"],
      [100, 400, 1, "blink"],
      [300, null, 1, "pulse"],
    ]);
    expect(show.steps[1].lamps).toEqual(["scoop", "drain"]);
    expect(show.steps[2].strip).toBe("ambient");
    expect(show.lengthMs).toBe(500);
  });

  it("reads every show of the Arcade", () => {
    const attract = showOf(readFileSync(resolve("lights/attract.lights"), "utf8"));
    expect(attract.lengthMs).toBe(8000);
    expect(attract.steps.length).toBe(25);
    expect(attract.steps[4].atMs).toBe(620);
  });

  it("reads a palette, a list and a plain value of a step", () => {
    expect(stepValue(SHOW, 2, "a")).toEqual({ palette: "rainbow", by: "position" });
    expect(stepValue(SHOW, 1, "lamps")).toEqual(["scoop", "drain"]);
    expect(stepValue(SHOW, 1, "on")).toBe(50);
    expect(stepValue(SHOW, 1, "period")).toBeUndefined();
  });

  it("quotes a color, a relative time and a text with a comma", () => {
    expect(written("#ff0000")).toBe('"#ff0000"');
    expect(written("+120")).toBe('"+120"');
    expect(written("a,b")).toBe('"a,b"');
    expect(written("amber")).toBe("amber");
    expect(written(["scoop", "drain"])).toBe("[scoop, drain]");
    expect(written({ palette: "lava", by: "time" })).toBe("{palette: lava, by: time}");
  });
});

describe("editing a show", () => {
  it("moves a step and keeps the step after it at its time", () => {
    const out = apply(SHOW, moveStep(SHOW, 1, 150));
    expect(showOf(out).steps.map((s) => s.atMs)).toEqual([0, 150, 300]);
    expect(lines(out)[6]).toBe('  - {at: "+150", track: 1, lamps: [scoop, drain], effect: blink, a: blue, on: 50, off: 50, for: 400}   # blinks');
    expect(lines(out)[7]).toContain('{at: "+150", track: 1, strip: ambient');
    expect(lines(out).slice(0, 6)).toEqual(lines(SHOW).slice(0, 6));
  });

  it("writes the time of a step moved before the step it counted from", () => {
    const first = apply(SHOW, moveStep(SHOW, 0, 50));
    expect(lines(first)[6]).toContain('{at: "+50",');
    const out = apply(first, moveStep(first, 1, 20));
    expect(showOf(out).steps.map((s) => s.atMs)).toEqual([50, 20, 300]);
    expect(lines(out)[6]).toContain("{at: 20,");
    expect(lines(out)[7]).toContain('{at: "+280",');
  });

  it("moves a step of a block style and writes only its time", () => {
    const out = apply(BLOCK, moveStep(BLOCK, 1, 750));
    expect(out).toBe(BLOCK.replace("at: 500", "at: 750"));
  });

  it("changes a step's length, gives it one and takes it out", () => {
    let out = apply(SHOW, resizeStep(SHOW, 1, 250));
    expect(lines(out)[6]).toContain("for: 250}   # blinks");
    out = apply(out, resizeStep(out, 0, 600));
    expect(lines(out)[5]).toBe("  - {at: 0, track: 0, lamps: stars, effect: set, a: red, for: 600}");
    out = apply(out, resizeStep(out, 0, null));
    expect(lines(out)[5]).toBe(lines(SHOW)[5]);
  });

  it("sets a key in place, adds a key and takes one out, keeping comments and flow style", () => {
    let out = apply(SHOW, setStepKey(SHOW, 1, "a", "#00ff00"));
    expect(lines(out)[6]).toContain('a: "#00ff00", on: 50');
    out = apply(out, setStepKey(out, 1, "lamps", ["scoop"]));
    expect(lines(out)[6]).toContain("lamps: [scoop], effect");
    out = apply(out, setStepKey(out, 1, "off", undefined));
    expect(lines(out)[6]).toContain("on: 50, for: 400}   # blinks");
    out = apply(out, setStepKey(out, 2, "a", "white"));
    expect(lines(out)[7]).toContain("effect: pulse, a: white, period: 900}");
    expect(lines(out)[0]).toBe("# a show");
    expect(lines(out)[4]).toBe("  # the background");
  });

  it("sets keys of a block step on their lines", () => {
    let out = apply(BLOCK, setStepKeys(BLOCK, 1, [["ms", 600], ["track", 2], ["a", undefined]]));
    expect(out).toBe(BLOCK.replace("ms: 300", "ms: 600\n    track: 2").replace("    a: black\n", ""));
    out = apply(out, setStepKey(out, 0, "lamps", ["stars", "scoop"]));
    expect(lines(out)[3]).toBe("    lamps: [stars, scoop]");
  });

  it("adds a step in the style of the last one and names its place", () => {
    const added = addStep(SHOW, [["at", 900], ["track", 1], ["lamps", "playfield"], ["effect", "set"], ["a", "white"], ["for", 1000]])!;
    const out = applyChange(SHOW, added.change);
    expect(added.index).toBe(3);
    expect(lines(out)[8]).toBe("  - {at: 900, track: 1, lamps: playfield, effect: set, a: white, for: 1000}");
    expect(showOf(out).steps[3].atMs).toBe(900);
    const block = addStep(BLOCK, [["at", 10], ["lamps", "drain"], ["effect", "off"]])!;
    expect(applyChange(BLOCK, block.change)).toBe(`${BLOCK}  - at: 10\n    lamps: drain\n    effect: off\n`);
  });

  it("adds the first step to a file without one", () => {
    const added = addStep("name: empty\n", [["at", 0], ["lamps", "playfield"], ["effect", "set"], ["a", "white"]])!;
    expect(applyChange("name: empty\n", added.change)).toBe("name: empty\nsteps:\n  - {at: 0, lamps: playfield, effect: set, a: white}\n");
  });

  it("takes a step out and keeps the step after it at its time", () => {
    const out = apply(SHOW, removeStep(SHOW, 1));
    expect(showOf(out).steps.map((s) => s.atMs)).toEqual([0, 300]);
    expect(lines(out)[6]).toContain('{at: "+300", track: 1, strip: ambient');
    expect(lines(out).length).toBe(lines(SHOW).length - 1);
  });
});
