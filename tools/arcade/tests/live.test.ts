// The lines of the firmware's replay watch, through which the Arcade follows the game the machine runs,
// and the clock that keeps the simulated machine a little behind the machine.
import { describe, expect, it } from "vitest";
import { LIVE_DELAY_US, LIVE_STALL_US, LiveClock, liveCommands, readLiveLine } from "../src/sim/live";

describe("a line of the replay watch", () => {
  it("reads the replay being written, each entry, the game's time, its end, no replay and a refusal", () => {
    expect(liveCommands).toEqual({ watch: "REPLAY WATCH", stop: "REPLAY STOP" });
    expect(readLiveLine("REPLAY FILE /replays/free-play-000042.run.json 1234")).toEqual({ kind: "file", path: "/replays/free-play-000042.run.json", bytes: 1234 });
    expect(readLiveLine('REPLAY ENTRY {"at":5,"type":"solenoidHit","source":1,"payload":0}')).toEqual({
      kind: "entry",
      entry: { at: 5, type: "solenoidHit", source: 1, payload: 0 },
    });
    expect(readLiveLine('REPLAY ENTRY {"at":9,"record":"phase","phase":"play"}')).toEqual({ kind: "entry", entry: { at: 9, record: "phase", phase: "play" } });
    expect(readLiveLine("REPLAY TIME 250000")).toEqual({ kind: "time", us: 250_000 });
    expect(readLiveLine("REPLAY END 900000")).toEqual({ kind: "end", lengthUs: 900_000 });
    expect(readLiveLine("REPLAY IDLE")).toEqual({ kind: "idle" });
    expect(readLiveLine("REPLAY FAIL unknown command")).toEqual({ kind: "fail", reason: "unknown command" });
  });

  it("is none for another line and for one that does not read", () => {
    for (const text of [
      "STATUS\ttile.0=1",
      "REPLAY",
      "REPLAY FILE 12",
      "REPLAY FILE /replays/a.run.json x",
      "REPLAY ENTRY {",
      'REPLAY ENTRY {"at":-1,"record":"phase","phase":"play"}',
      'REPLAY ENTRY {"at":1,"type":"nothing","source":0,"payload":0}',
      'REPLAY ENTRY {"at":1,"record":"jackpot"}',
      "REPLAY TIME soon",
      "REPLAY JUMP 5",
    ])
      expect(readLiveLine(text)).toBeNull();
  });
});

describe("the live clock", () => {
  it("plays to the machine's last time less the delay, runs on with the computer's clock up to the stall, and never goes back", () => {
    const c = new LiveClock();
    expect(c.targetUs(0)).toBe(0);
    c.known(1_000_000, 100);
    expect(c.targetUs(100)).toBe(1_000_000 - LIVE_DELAY_US);
    expect(c.targetUs(200)).toBe(1_100_000 - LIVE_DELAY_US);
    // a quiet link stops the clock
    expect(c.targetUs(10_000)).toBe(1_000_000 + LIVE_STALL_US - LIVE_DELAY_US);
    // a time that comes late moves nothing back
    c.known(1_010_000, 10_000);
    expect(c.targetUs(10_000)).toBe(1_000_000 + LIVE_STALL_US - LIVE_DELAY_US);
    c.known(900_000, 10_100);
    expect(c.targetUs(10_100)).toBe(1_000_000 + LIVE_STALL_US - LIVE_DELAY_US);
    // the later time runs on from where it came
    expect(c.targetUs(10_400)).toBe(1_010_000 + LIVE_STALL_US - LIVE_DELAY_US);
    // the game's stop plays to its length
    c.end(1_500_000);
    expect(c.ended).toBe(true);
    expect(c.targetUs(10_200)).toBe(1_500_000);
  });
});
