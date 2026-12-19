// The replay schema beside the firmware's recorder: it accepts the replay the recorder's test expects
// and every run the Arcade writes, refuses a replay with an unknown event, a missing field, a record
// without its fields, a negative score or a setup with a choice that is no name, and names the same events, records, phases and features as
// the Arcade's reader.
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import Ajv2020 from "ajv/dist/2020";
import { describe, expect, it } from "vitest";
import { DRIVER_EVENT_TYPES } from "../src/sim/feed";
import {
  GAME_PHASES,
  MODE_OUTCOMES,
  parseRecording,
  RUN_FORMAT,
  RUN_RECORDS,
  RUN_VERSION,
  serializeRecording,
  VIRTUAL_FEATURES,
  type Recording,
} from "../src/sim/recording";

const read = (path: string) => JSON.parse(readFileSync(resolve("../..", path), "utf8"));
const schema = read("firmware/src/host/replay.schema.json");
const validate = new Ajv2020({ allErrors: true, strict: true }).compile(schema);
const replay = read("firmware/tests/test_replay-recorder/replay.run.json");

describe("the replay schema", () => {
  it("accepts the replay the firmware's recorder writes", () => {
    expect(validate(replay), JSON.stringify(validate.errors)).toBe(true);
  });

  it("accepts a run of virtual play with its records and its ball track, as the Arcade writes it", () => {
    const run = {
      ...replay,
      virtual: [{ at: 10, feature: "spinner", value: 3 }],
      ball: [{ at: 0, x: 224.4, y: 201.7, z: 4.5, left: 0, right: -0.84 }, { at: 16_667 }],
    };
    expect(validate(run), JSON.stringify(validate.errors)).toBe(true);
    const written = JSON.parse(serializeRecording((parseRecording(JSON.stringify(run)) as { run: Recording }).run));
    expect(validate(written), JSON.stringify(validate.errors)).toBe(true);
  });

  it("refuses an unknown event, a missing field, a record without its fields and a negative score", () => {
    const events = (entry: object) => ({ ...replay, events: [...replay.events, entry] });
    expect(validate(events({ at: 1, type: "flipperPressed", source: 0, payload: 0 }))).toBe(false);
    expect(validate(events({ at: 1, record: "score", player: 0 }))).toBe(false);
    expect(validate(events({ at: 1, record: "score", player: 0, score: -1 }))).toBe(false);
    expect(validate(events({ at: 1, record: "score", player: 0, score: 2 ** 40 }))).toBe(true);
    expect(validate(events({ at: 1, record: "phase", phase: "tilt" }))).toBe(false);
    const { seed: _, ...noSeed } = replay;
    expect(validate(noSeed)).toBe(false);
    expect(validate({ ...replay, setup: { options: { play: 1 }, settings: {} } })).toBe(false);
    expect(validate({ ...replay, setup: { options: {}, settings: { balls: 5, level: "hard" } } })).toBe(true);
    expect(validate({ ...replay, ball: [{ at: 0, x: 1 }] })).toBe(false);
  });

  it("names the format, the events, the records, the phases and the features the Arcade reads", () => {
    const defs = schema.$defs;
    const kinds = defs.record.oneOf as { properties: Record<string, { const?: string; enum?: string[] }> }[];
    const kind = (name: string) => kinds.find((k) => k.properties.record.const === name)!.properties;
    expect([schema.properties.format.const, schema.properties.version.const]).toEqual([RUN_FORMAT, RUN_VERSION]);
    expect(defs.driverEvent.properties.type.enum).toEqual([...DRIVER_EVENT_TYPES]);
    expect(kinds.map((k) => k.properties.record.const).sort()).toEqual([...RUN_RECORDS].sort());
    expect([...kind("phase").phase.enum!].sort()).toEqual([...GAME_PHASES].sort());
    expect(kind("mode").outcome.enum).toEqual([...MODE_OUTCOMES]);
    expect(schema.properties.virtual.items.properties.feature.enum).toEqual([...VIRTUAL_FEATURES]);
  });
});
