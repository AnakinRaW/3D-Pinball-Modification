// Reads the machine's log as the firmware's logger writes it, and filters it.
import { describe, expect, it } from "vitest";
import { filterLog, formatMs, readLog, writers, type LogFilter } from "../src/model/log";

const banner = (ms: number, firmware: string) =>
  [
    `${ms} I logger ====================================`,
    `${ms} I logger AnakinRaW's PINBALL Modification`,
    `${ms} I logger firmware ${firmware}`,
    `${ms} I logger ====================================`,
  ].join("\n");

// The older file holds the first start, the newer one the second.
const older = [
  "314 I logger file 6",
  banner(314, "0.1.0 debug build"),
  "17412 I main the display module answers again, so the display restarts",
  "18000 W lamps no lamp 12",
  "",
].join("\n");
const newer = [
  "0 I logger file 7",
  "20000 W logger 3 lines lost",
  banner(319, "0.1.0 release build"),
  "322 W config /config.yml:19:1: solenoid: unknown key",
  "575 I config touch.left_edge missing, 327 taken",
  "11564 I main the boot film has ended",
  "11570 I main a line cut off at the end of the fi",
].join("\n");

const all: LogFilter = { levels: ["I", "W", "D"], who: null, start: null, search: "" };

describe("readLog", () => {
  it("puts the older file first, whichever comes first", () => {
    const log = readLog([newer, older]);
    expect(log.lines.map((l) => l.text)[0]).toBe("the display module answers again, so the display restarts");
    expect(log.lines.at(-1)!.text).toBe("a line cut off at the end of the fi");
  });

  it("turns each banner into a start with its firmware and leaves banners and head lines out", () => {
    const log = readLog([older, newer]);
    expect(log.starts).toEqual([
      { number: 1, firmware: "0.1.0 debug build" },
      { number: 2, firmware: "0.1.0 release build" },
    ]);
    expect(log.lines.some((l) => l.who === "logger" && /^=+$|file \d+|PINBALL/.test(l.text))).toBe(false);
    expect(log.lines.find((l) => l.who === "config")!.start).toBe(2);
    expect(log.lines.find((l) => l.who === "lamps")!.start).toBe(1);
  });

  it("reads time, level, writer and text, and marks lost lines", () => {
    const log = readLog([older, newer]);
    expect(log.lines.find((l) => l.who === "lamps")).toEqual({
      ms: 18000,
      level: "W",
      who: "lamps",
      text: "no lamp 12",
      start: 1,
      lost: false,
    });
    expect(log.lines.find((l) => l.lost)!.text).toBe("3 lines lost");
  });

  it("counts what is no log line and keeps lines before the first banner", () => {
    const log = readLog(["garbage\n5 I main early line\n"]);
    expect(log.unread).toBe(1);
    expect(log.lines).toEqual([{ ms: 5, level: "I", who: "main", text: "early line", start: 0, lost: false }]);
  });

  it("reads an empty card as an empty log", () => {
    expect(readLog(["", ""])).toEqual({ lines: [], starts: [], unread: 0 });
  });
});

describe("filterLog", () => {
  const lines = readLog([older, newer]).lines;

  it("lets through the levels, the writer and the start asked for", () => {
    expect(filterLog(lines, { ...all, levels: ["W"] })!.map((l) => l.who)).toEqual(["lamps", "logger", "config"]);
    expect(filterLog(lines, { ...all, who: "main" })!).toHaveLength(3);
    expect(filterLog(lines, { ...all, start: 2 })!.map((l) => l.who)).toEqual(["config", "config", "main", "main"]);
  });

  it("searches writer and text in any case, and as a regular expression between slashes", () => {
    expect(filterLog(lines, { ...all, search: "TOUCH" })!.map((l) => l.ms)).toEqual([575]);
    expect(filterLog(lines, { ...all, search: "/lamp \\d+$/" })!.map((l) => l.ms)).toEqual([18000]);
    expect(filterLog(lines, { ...all, search: "/[/" })).toBeNull();
  });
});

describe("formatMs and writers", () => {
  it("writes the time since the start", () => {
    expect(formatMs(575)).toBe("0:00.575");
    expect(formatMs(62003)).toBe("1:02.003");
    expect(formatMs(3723456)).toBe("1:02:03.456");
  });

  it("counts the lines of each writer, most first", () => {
    expect(writers(readLog([older, newer]).lines)[0]).toEqual({ who: "main", count: 3 });
  });
});
