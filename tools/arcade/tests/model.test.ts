import { describe, expect, it } from "vitest";
import {
  configProblems,
  drawingLampId,
  hitTargetOfPart,
  irChannelOf,
  lampSpans,
  loadConfig,
  partOfContact,
  placeHitTargets,
  placeSwitches,
  placeLamps,
  STOCK_HIT_TARGETS,
  STOCK_SWITCH_PINS,
} from "../src/model/config";
import { schemaProblems } from "../src/model/config-schema";
import { LABEL_FONT, placeLabels, planHighlight, type Ring } from "../src/model/highlight";
import { card, resolveItem } from "../src/model/part-card";
import { parseFeatureTables, parseInline, parseReadmeFeatures, plain, resolvePath } from "../src/model/markdown";
import { hiddenStretches, type Led, type Placement } from "../src/model/playfield";
import { sources } from "../src/sources";
import { loadModel } from "../src/state";
import firmwareConfig from "../../../firmware/src/resources/config.yml?raw";

const model = loadModel(sources);
const { pf, hw } = model;

// every attribute set of an element of playfield.svg by id
function svgElement(id: string): string | undefined {
  return new RegExp(`<[a-z]+ [^>]*id="${id}"[^>]*>`).exec(sources.playfieldSvg)?.[0];
}
function attr(el: string, name: string): number {
  return Number(new RegExp(`\\s${name}="([^"]+)"`).exec(el)![1]);
}

describe("the sources", () => {
  // a file the checkout holds and the app finds nowhere would leave its view empty without an error
  it("find the machine in 3D and the boot film where the checkout keeps them", () => {
    expect(sources.machineGlb).toBeDefined();
    expect(sources.introRgb).toBeDefined();
  });
});

describe("markdown", () => {
  it("resolves links from the docs folder", () => {
    expect(resolvePath("docs", "firmware/components/drain.md")).toBe("docs/firmware/components/drain.md");
    expect(resolvePath("docs", "../README.md#x")).toBe("README.md#x");
  });

  it("splits bold text and links", () => {
    const t = parseInline("**Two balls** may be in play. [Drain](firmware/components/drain.md)", "docs");
    expect(t).toEqual([
      { kind: "strong", text: "Two balls" },
      { kind: "text", text: " may be in play. " },
      { kind: "link", text: "Drain", path: "docs/firmware/components/drain.md" },
    ]);
  });

  it("reads every row of features.md under its section", () => {
    const rows = parseFeatureTables(sources.featuresMd);
    expect(rows.map((r) => r.name)).toContain("Multiball");
    expect(rows.find((r) => r.name === "Scoop")?.section).toBe("Playfield");
    expect(rows.some((r) => r.name === "Feature")).toBe(false);
  });

  it("reads the README's numbered feature list", () => {
    const list = parseReadmeFeatures(sources.readmeMd);
    expect(list.length).toBeGreaterThan(0);
    expect(list[0]).toMatchObject({ n: 1, name: "Multiball" });
    expect(list[0].summary).toMatch(/^Two balls/);
  });
});

describe("features", () => {
  it("lists the README's features with their places on the machine", () => {
    const readme = parseReadmeFeatures(sources.readmeMd);
    expect(model.features.placed.map((f) => f.name)).toEqual(readme.map((r) => r.name));
  });

  it("finds a features.md row for every feature on the machine", () => {
    for (const f of model.features.placed) expect(f.rows.length, f.name).toBeGreaterThan(0);
    const screen = model.features.placed.find((f) => f.name === "Screen and touch")!;
    expect(screen.rows.map((r) => r.name)).toEqual(["Screen", "Touch"]);
  });

  it("leaves the links to the repository's documents out of the texts", () => {
    for (const f of model.all)
      for (const r of f.rows) {
        expect([...r.stock, ...r.modification].some((t) => t.kind === "link"), f.name).toBe(false);
        expect(plain(r.modification), f.name).not.toMatch(/[\s,]$/);
      }
  });

  it("uses every row of features.md exactly once", () => {
    const rows = parseFeatureTables(sources.featuresMd).map((r) => r.name);
    const used = model.all.flatMap((f) => f.rows.map((r) => r.name));
    expect([...used].sort()).toEqual([...rows].sort());
  });

  it("points every feature at parts the drawing holds", () => {
    for (const f of model.features.placed) for (const t of f.targets) expect(svgElement(t), t).toBeDefined();
  });
});

describe("playfield", () => {
  it("places every strip LED where the composed drawing has it", () => {
    for (const s of pf.strips) {
      for (const led of s.leds) {
        const el = svgElement(led.id)!;
        expect(attr(el, "cx")).toBeCloseTo(led.point[0], 2);
        expect(attr(el, "cy")).toBeCloseTo(led.point[1], 2);
        expect(el.includes("display:none"), led.id).toBe(led.hidden);
      }
    }
  });

  it("places every lamp where the composed drawing has it", () => {
    expect(pf.lamps.length).toBeGreaterThan(0);
    for (const l of pf.lamps) {
      const el = svgElement(l.id)!;
      expect(attr(el, "cx")).toBeCloseTo(l.point[0], 2);
      expect(attr(el, "cy")).toBeCloseTo(l.point[1], 2);
    }
  });

  it("anchors every placement where its transform puts it", () => {
    for (const p of pf.placements) {
      const el = svgElement(p.id)!;
      const t = /transform="([^"]*)"/.exec(el)![1];
      // the frame comes first where a placement has one, then the anchor
      const translates = [...t.matchAll(/translate\(([-\d.]+) ([-\d.]+)\)/g)];
      if (translates.length > 1) continue;
      expect(Number(translates[0][1])).toBeCloseTo(p.point[0], 2);
      expect(Number(translates[0][2])).toBeCloseTo(p.point[1], 2);
    }
  });
});

describe("config", () => {
  it("accepts the firmware config under the shared schema", () => {
    expect(schemaProblems(firmwareConfig)).toEqual([]);
  });

  it("treats null values as unset", () => {
    expect(schemaProblems("audio:\n  music_volume: null\nhost:\n  boot_film: ~\n")).toEqual([]);
  });

  it("accepts the Arcade's config under the firmware schema", () => {
    expect(schemaProblems(sources.arcadeYml)).toEqual([]);
  });

  it("reports out-of-range values and unknown keys", () => {
    const problems = schemaProblems("lighting:\n  adapter_a: 99\nunknown: true\n");
    expect(problems).toHaveLength(2);
    expect(problems).toEqual(expect.arrayContaining([
      "lighting.adapter_a: 99 lies outside 3 to 6",
      "unknown: unknown key",
    ]));
  });

  it("is valid under the lamps component's rules", () => {
    expect(configProblems(hw.config)).toEqual([]);
  });

  it("takes an inverted IR channel's figures the other way round and each sensor once", () => {
    const channels = [
      { channel: 14, clear_build: 800, ball_build: 10, order: 0, sensor: "drain", inverted: true },
      { channel: 13, clear_build: 10, ball_build: 800, order: 1, sensor: "drain", inverted: true },
      { channel: 12, clear_build: 800, ball_build: 10, order: 2, sensor: "scoop" },
    ];
    const problems = configProblems({ ...hw.config, irChannels: channels });
    expect(problems).toEqual([
      "ir.channels: channel 13 names the sensor drain a second time",
      "ir.channels: channel 13 needs 0 <= ball_build < clear_build <= 1023",
      "ir.channels: channel 12 needs 0 <= clear_build < ball_build <= 1023",
    ]);
  });

  it("gives each strip the LEDs and the hidden stretches the drawing has", () => {
    for (const [strip, group] of Object.entries(hw.map.strips)) {
      const s = pf.strips.find((x) => x.id === strip)!;
      const g = hw.config.groups[group];
      expect(g.leds, strip).toBe(s.leds.length);
      expect(g.chain, strip).toBe(s.chain);
      expect(g.gaps, strip).toEqual(hiddenStretches(s));
    }
  });

  it("gives every lamp of the drawing a lamp of the config, on the chain its lights group names", () => {
    for (const l of pf.lamps) {
      const span = hw.spans.get(l.id);
      expect(span, l.id).toBeDefined();
      expect(drawingLampId(span!.name)).toBe(l.id);
      const chain = /chain ([A-F])\b/.exec(l.groupLabel)?.[1];
      if (chain) expect(span!.chain, l.id).toBe(chain);
    }
  });

  it("takes each lamp's LEDs and each named group in the config's order", () => {
    const placed = placeLamps(loadConfig(`lamps:
  playfield_lower:
    chain: D
    leds: 6
    lamps:
      a: 4
      b: [0, 2]
  playfield_upper:
    chain: F
    leds: 2
    lamps:
      c: 1
  groups:
    ring: [c, a, b]
`));
    expect(placed.lamps).toEqual([
      { name: "a", section: "playfield_lower", chain: "D", index: 0, leds: [4] },
      { name: "b", section: "playfield_lower", chain: "D", index: 1, leds: [0, 2] },
      { name: "c", section: "playfield_upper", chain: "F", index: 2, leds: [1] },
    ]);
    expect([...placed.groups]).toEqual([["ring", [2, 0, 1]]]);
    expect(placed.problems).toEqual([]);
  });

  it("leaves out the lamps and the groups the lamps component refuses, with one problem for each kind", () => {
    const placed = placeLamps(loadConfig(`lamps:
  playfield_lower:
    chain: D
    leds: 4
    lamps:
      x: 5
      y: 9
      z: 0
      w: [0]
      v: [2, 2]
  groups:
    g: [z, q, r]
`));
    expect(lampSpans(loadConfig(""))).toEqual([]);
    expect(placed.lamps.map((l) => l.name)).toEqual(["z"]);
    expect(placed.groups.get("g")).toEqual([0]);
    expect(placed.problems).toEqual([
      "2 playfield lamps take an LED past their section's LEDs, the first is x",
      "2 playfield lamps take an LED an earlier lamp takes, the first is w",
      "2 names in named groups name no lamp, the first is q",
    ]);
  });

  it("reads the hit targets, with the stock targets where the config lists none", () => {
    expect(loadConfig("").hitTargets).toEqual(STOCK_HIT_TARGETS);
    expect(hw.config.hitTargets).toContainEqual({ pin: 11, event: "target_hit:3" });
    expect(placeHitTargets(hw.config).problems).toEqual([]);
  });

  it("leaves out a hit target on a pin that takes none or an earlier one, and one without a hit's event", () => {
    const placed = placeHitTargets(
      loadConfig(`hit_targets:
  - {pin: 11, event: "target_hit:3"}
  - {pin: 1, event: "target_hit:4"}
  - {pin: 11, event: "bell_hit:1"}
  - {pin: 6, event: "bumper_hit:1"}
  - {pin: 7, event: "bell_hit:0"}
  - {pin: 8}
  - {pin: 6, event: "bell_hit:1"}
`),
    );
    // the firmware's config reader writes the same warnings, with the entries counted from 0
    expect(placed.targets).toEqual([
      { pin: 11, event: "target_hit:3" },
      { pin: 6, event: "bell_hit:1" },
    ]);
    expect(placed.problems).toEqual(["2 entries of hit_targets, the first 1, name no free contact pin", "3 entries of hit_targets, the first 3, raise no bell_hit or target_hit"]);
    const many = loadConfig(`hit_targets:\n${[4, 5, 6, 7, 8, 11, 12, 13, 14, 15, 16, 4].map((p) => `  - {pin: ${p}, event: "target_hit:${p}"}`).join("\n")}\n`);
    expect(placeHitTargets(many).targets).toHaveLength(11);
    expect(configProblems(many)).toContain("hit_targets holds 12 entries, the first 11 are taken");
  });

  it("gives a hit target every pin no switch takes, and the switches their defaults where two clash", () => {
    const moved = loadConfig(`toggle_switch: {pin: 0}
flipper_buttons: {left_pin: 12}
hit_targets:
  - {pin: 3, event: "target_hit:1"}
  - {pin: 9, event: "bell_hit:1"}
  - {pin: 12, event: "bell_hit:2"}
`);
    expect(placeSwitches(moved)).toEqual({ pins: { toggle: 0, flipperLeft: 12, flipperRight: 10 }, problems: [] });
    expect(placeHitTargets(moved).targets.map((t) => t.pin)).toEqual([3, 9]);
    const clash = loadConfig("toggle_switch: {pin: 10}\n");
    expect(placeSwitches(clash).pins).toEqual(STOCK_SWITCH_PINS);
    expect(configProblems(clash)).toContain("toggle_switch and flipper_buttons clash, the default pins are taken");
    expect(placeSwitches(hw.config)).toEqual({ pins: STOCK_SWITCH_PINS, problems: [] });
  });

  it("finds a hit target's part through the shot whose event the target raises", () => {
    expect(hitTargetOfPart(hw.config, "target-left")).toEqual({ pin: 4, event: "target_hit:1" });
    expect(hitTargetOfPart(hw.config, "bell-top")).toEqual({ pin: 6, event: "bell_hit:1" });
    expect(hitTargetOfPart(hw.config, "bumper-1")).toBeUndefined();
    expect(partOfContact(hw.config, 6)).toBe("bell-right");
    // the test target's shot has no place, and E-9 holds the left flipper's button
    expect(partOfContact(hw.config, 10)).toBeNull();
    expect(partOfContact(hw.config, 8)).toBeNull();
  });

  it("maps devices to parts of the drawing, and each IR sensor to an entry of the config", () => {
    const named = new Set<string>();
    for (const [id, dev] of Object.entries(hw.map.devices)) {
      expect(pf.items.has(id), id).toBe(true);
      if (dev.driver === "IR sensing") expect(dev.sensor, id).toBeDefined();
      if (dev.sensor === undefined) continue;
      expect(irChannelOf(hw.config, dev.sensor), id).toBeDefined();
      expect(named.has(dev.sensor), id).toBe(false);
      named.add(dev.sensor);
    }
    expect(named).toEqual(new Set(hw.config.irChannels.map((c) => c.sensor)));
  });

});

describe("highlight", () => {
  it("lights the lamps on a feature's parts, reveals its ball and looks through the ramps above", () => {
    const h = planHighlight(pf, ["ball-scoop", "ir-scoop", "diffuser-scoop"]);
    expect(h.marks.map((m) => m.label)).toEqual(["Ball scoop", "IR scoop", "Diffuser scoop"]);
    expect(h.lit).toContain("lamp-scoop");
    expect(h.reveal).toEqual(["ball-scoop"]);
    expect(h.through).toEqual(expect.arrayContaining(["ramp-orbit-left", "cover-left"]));
  });

  it("names ramps the drawing holds, each with its name on the machine and a color", () => {
    expect(hw.map.ramps.map((r) => r.name)).toEqual(["Top ramp", "Launch track", "Ramp track", "Crocodile track"]);
    for (const r of hw.map.ramps) {
      expect(pf.items.get(r.id)?.kind, r.id).toBe("placement");
      expect(r.color, r.id).toMatch(/^#[0-9a-f]{6}$/i);
    }
  });

  it("shows the two balls in the drain's store with the store", () => {
    const h = planHighlight(pf, ["drain-ball-store"], hw.map.covers, hw.map.reveals);
    expect(h.reveal).toEqual(["ball-store-front", "ball-store-back"]);
    for (const balls of Object.values(hw.map.reveals)) for (const b of balls) expect((pf.items.get(b) as { hidden?: boolean })?.hidden, b).toBe(true);
  });

  it("leaves out the cover over a feature's parts, and only then", () => {
    const covers = hw.map.covers;
    expect(planHighlight(pf, ["drain-ball-store"], covers).hidden).toEqual(["apron"]);
    expect(planHighlight(pf, ["speaker"], covers).hidden).toEqual(["apron"]);
    expect(planHighlight(pf, ["sea-lion"], covers).hidden).toEqual([]);
    for (const [cover, under] of Object.entries(covers)) {
      expect(pf.items.has(cover), cover).toBe(true);
      for (const p of under) expect(pf.items.has(p), p).toBe(true);
    }
  });

  it("lights a whole strip for one of its LEDs and labels the strip once", () => {
    const h = planHighlight(pf, ["led-a-21", "led-b-21", "led-c-1", "led-c-24"]);
    expect(h.marks.map((m) => m.label)).toEqual(["Perimeter left", "Perimeter right", "Diorama ceiling"]);
    expect(h.lit).toEqual(expect.arrayContaining(["lights-perimeter-left", "lights-perimeter-right", "lights-ceiling"]));
  });

  it("marks a flipper's bat and button under one label", () => {
    const h = planHighlight(pf, ["flipper-left-bat", "flipper-right-bat", "flipper-button-left", "flipper-button-right"]);
    expect(h.marks.map((m) => [m.label, m.also])).toEqual([
      ["Flipper left", ["flipper-button-left"]],
      ["Flipper right", ["flipper-button-right"]],
    ]);
  });

  it("keeps labels apart and inside the drawing", () => {
    const vb = pf.viewBox;
    for (const f of model.features.placed) {
      const rings: Ring[] = planHighlight(pf, f.targets).marks.map((m) => {
        const it = pf.items.get(m.id) as Placement | Led;
        return { id: m.id, label: m.label, cx: it.point[0], cy: it.point[1], r: 6 };
      });
      const labels = placeLabels(rings, vb, 115);
      for (const a of labels) {
        const [a0, a1] = a.anchor === "end" ? [a.x - a.width, a.x] : [a.x, a.x + a.width];
        expect(a0, `${f.name}: ${a.label}`).toBeGreaterThanOrEqual(vb[0]);
        expect(a1, `${f.name}: ${a.label}`).toBeLessThanOrEqual(vb[0] + vb[2]);
        // the label's plate covers no other part's ring
        for (const g of rings) {
          if (g.id === a.id) continue;
          const coversX = a0 < g.cx + g.r && a1 > g.cx - g.r;
          const coversY = a.y - LABEL_FONT < g.cy + g.r && a.y + 2 > g.cy - g.r;
          expect(coversX && coversY, `${f.name}: ${a.label} covers ${g.label}`).toBe(false);
        }
        for (const b of labels) {
          if (a === b) continue;
          const [b0, b1] = b.anchor === "end" ? [b.x - b.width, b.x] : [b.x, b.x + b.width];
          const overlapX = !(a1 < b0 || b1 < a0);
          if (overlapX) expect(Math.abs(a.y - b.y), `${f.name}: ${a.label} / ${b.label}`).toBeGreaterThan(5);
        }
      }
    }
  });
});

describe("part card", () => {
  it("resolves a click to the nearest element the drawing names", () => {
    expect(resolveItem(pf, ["sea-lion-crossbar", "sea-lion", "layer-0"])?.id).toBe("sea-lion");
  });

  it("shows a lamp's chain and LED from the config", () => {
    const c = card(pf, hw, model.features.placed, "lamp-scoop")!;
    const f = Object.fromEntries(c.fields);
    const chain = hw.spans.get("lamp-scoop")!.chain;
    const section = Object.keys(hw.config.groups).find((g) => hw.config.groups[g]!.chain === chain);
    expect(f.Chain).toBe(chain);
    expect(f.Config).toBe(`lamps.${section}.lamps.scoop`);
    expect(f.LEDs).toBe(String(hw.spans.get("lamp-scoop")!.leds[0]));
  });

  it("shows an IR sensor's name, the channel the config gives it and its calibration", () => {
    const c = card(pf, hw, model.features.placed, "ir-top-lane-2")!;
    const f = Object.fromEntries(c.fields);
    expect(f.Driver).toBe("IR sensing");
    expect(f["IR sensor"]).toBe("top_lane_2");
    expect(f["IR channel"]).toBe(String(irChannelOf(hw.config, "top_lane_2")!.channel));
    expect(f.Calibration).toMatch(/^clear \d+, ball \d+, order \d+$/);
    // The drain's beam is inverted, and a sensor without an entry has no channel.
    const drain = Object.fromEntries(card(pf, hw, [], "drain")!.fields);
    expect(drain["IR sensor"]).toBe("drain");
    expect(drain.Calibration).toMatch(/, inverted$/);
    const bare = { ...hw, config: { ...hw.config, irChannels: [] } };
    const none = Object.fromEntries(card(pf, bare, [], "ir-scoop")!.fields);
    expect(none["IR channel"]).toBe("none in ir.channels");
    expect(none.Calibration).toBeUndefined();
  });

  it("shows a hit target's pin and event from the config", () => {
    const f = Object.fromEntries(card(pf, hw, [], "target-right")!.fields);
    expect(f.Driver).toBe("Contacts");
    expect(f.Channel).toBeUndefined();
    expect(f["Expander pin"]).toBe("E-5");
    expect(f.Event).toBe("target_hit:2");
    const bare = { ...hw, config: { ...hw.config, hitTargets: [] } };
    expect(Object.fromEntries(card(pf, bare, [], "bell-top")!.fields)["Expander pin"]).toBe("none in hit_targets");
  });

  it("shows a hidden strip LED as dark and counts the strip's lamps past a hidden stretch", () => {
    const [first, count] = hw.config.groups.perimeter_left.gaps[0];
    const dark = Object.fromEntries(card(pf, hw, [], `led-a-${first}`)!.fields);
    expect(dark["Lamp in the strip"]).toMatch(/hidden/);
    const after = Object.fromEntries(card(pf, hw, [], `led-a-${first + count}`)!.fields);
    expect(after["Lamp in the strip"]).toBe(String(first));
  });

  it("names the features a part shows and the lamps on it", () => {
    const c = card(pf, hw, model.features.placed, "diffuser-scoop")!;
    expect(c.features).toEqual(["Scoop"]);
    expect(c.lamps).toEqual(["lamp-scoop"]);
  });
});
