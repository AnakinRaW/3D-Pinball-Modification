// The config's editor against the firmware's schema: the problems at their places and the keys and
// values it offers.
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import { CompletionContext, type CompletionResult } from "@codemirror/autocomplete";
import { EditorState } from "@codemirror/state";
import { describe, expect, it } from "vitest";
import { configCompletions, schemaProblemsAt } from "../src/model/config-schema";

const repoConfig = readFileSync(resolve("../../firmware/src/resources/config.yml"), "utf8");

function completions(text: string) {
  const state = EditorState.create({ doc: text });
  const result = configCompletions(new CompletionContext(state, state.doc.length, true)) as CompletionResult | null;
  return result?.options ?? [];
}

describe("the schema's problems at their places", () => {
  it("finds none in the repository's config", () => {
    expect(schemaProblemsAt(repoConfig, true)).toEqual([]);
  });

  it("names an unknown key at its line, with the closest key", () => {
    const [problem] = schemaProblemsAt("servo:\n  start_deg: 0\n  strt_deg: 4\n", true);
    expect(problem).toMatchObject({ line: 3, column: 3, broken: false });
    expect(problem.text).toBe('servo.strt_deg: unknown key; did you mean "start_deg"?');
  });

  it("names a value outside its range at its line", () => {
    const [problem] = schemaProblemsAt("servo:\n  start_deg: 61\n", true);
    expect(problem).toMatchObject({ line: 2, text: "servo.start_deg: 61 lies outside 0 to 60" });
  });

  it("names an unknown section and a refused value as warnings, as the firmware skips them", () => {
    const problems = schemaProblemsAt("ir:\n  channels: 4\nservo:\n  start_deg: 61\n  end_deg: 40\n", true);
    expect(problems.map((p) => p.line).sort()).toEqual([1, 4]);
    expect(problems.every((p) => !p.broken)).toBe(true);
  });

  it("names a value of the wrong type", () => {
    expect(schemaProblemsAt("servo:\n  start_deg: fast\n", true)[0].text).toContain("servo.start_deg");
    expect(schemaProblemsAt("host:\n  boot_film: perhaps\n", true)[0].text).toContain("host.boot_film");
  });

  it("gives the YAML syntax only where asked for it", () => {
    const text = "servo:\n  start_deg: [\n";
    expect(schemaProblemsAt(text, true).some((problem) => problem.broken)).toBe(true);
    expect(schemaProblemsAt(text, false)).toEqual([]);
  });
});

describe("the keys and values offered", () => {
  it("offers the top's sections and the fields of the current section", () => {
    expect(completions("").map((option) => option.label)).toContain("lighting");
    expect(completions("servo:\n  ").map((option) => option.label)).toEqual(["start_deg", "end_deg", "speed_deg_s"]);
  });

  it("leaves out the fields a section already holds", () => {
    expect(completions("servo:\n  start_deg: 0\n  ").map((option) => option.label)).toEqual(["end_deg", "speed_deg_s"]);
  });

  it("offers a switch's values and a number's default", () => {
    expect(completions("host:\n  boot_film: ").map((option) => option.label)).toEqual(["true", "false"]);
    expect(completions("servo:\n  end_deg: ").map((option) => option.label)).toEqual(["40"]);
  });
});
