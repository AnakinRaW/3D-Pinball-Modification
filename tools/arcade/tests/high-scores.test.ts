// The lists of high scores of a game's highscores.yml: one for each setup under lists, or one at the
// file's top, each in the order it names, and the times written as the machine's screens write them.
import { describe, expect, it } from "vitest";
import { entryValue, formatTime, readHighScores } from "../src/model/high-scores";

describe("the lists of high scores", () => {
  it("are read for each setup under lists", () => {
    const lists = readHighScores(
      "lists:\n  play.challenge level.hard:\n    order: time\n    entries:\n      - {name: MAXI, time: 48200}\n" +
        "  play.standard level.hard:\n    entries:\n      - {name: LEA, score: 1250000}\n",
    );
    expect(lists).toEqual([
      { setup: "play.challenge level.hard", order: "time", entries: [{ name: "MAXI", value: 48200 }] },
      { setup: "play.standard level.hard", order: "score", entries: [{ name: "LEA", value: 1250000 }] },
    ]);
    expect(entryValue(lists[0]!, lists[0]!.entries[0]!)).toBe("0:48.2");
    expect(entryValue(lists[1]!, lists[1]!.entries[0]!)).toBe("1,250,000");
  });

  it("are one list at the top of a game that splits none, and none of a broken file", () => {
    expect(readHighScores("entries:\n  - {name: ANNA, score: 900}\n")).toEqual([{ setup: "", order: "score", entries: [{ name: "ANNA", value: 900 }] }]);
    expect(readHighScores(undefined)).toEqual([]);
    expect(readHighScores("lists: [\n")).toEqual([]);
    expect(readHighScores("title: no list\n")).toEqual([]);
  });

  it("write a time in minutes, seconds and tenths", () => {
    expect(formatTime(0)).toBe("0:00.0");
    expect(formatTime(42_799)).toBe("0:42.7");
    expect(formatTime(125_300)).toBe("2:05.3");
  });
});
