// Runs the firmware's YAML tree, built by "npm run wasm", against machine configs, as the Arcade
// checks one before it writes it onto the card. Skipped where the module is not built.
import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { describe, expect, it } from "vitest";
import { loadConfigCheck } from "../src/sim/config-check";
import { lightsOptions } from "../src/sim/lights";

const wasm = resolve("src/wasm/simulator.wasm");
if (existsSync(wasm)) lightsOptions.wasmBinary = readFileSync(wasm);
const module = existsSync(wasm) ? await loadConfigCheck() : null;
const built = module !== null && typeof module.checkConfig === "function";

describe.skipIf(!built)("checkConfig", () => {
  const check = (yaml: string) => module!.checkConfig(yaml);

  it("finds nothing in the repository's machine config", () => {
    expect(check(readFileSync(resolve("../../firmware/src/resources/config.yml"), "utf8"))).toEqual([]);
  });

  it("finds nothing in the Arcade's machine config", () => {
    expect(check(readFileSync(resolve("config/config.yml"), "utf8"))).toEqual([]);
  });

  it("calls a file that is no YAML broken, with its place", () => {
    const problems = check("servo:\n  end_deg: [40\n");
    expect(problems).toHaveLength(1);
    expect(problems[0].broken).toBe(true);
    expect(problems[0].line).toBeGreaterThan(0);
  });

  it("calls a file whose top is no section broken", () => {
    expect(check("- 1\n- 2\n")[0].broken).toBe(true);
  });

  it("calls a file with a key that stands twice broken, as YAML forbids it", () => {
    const problems = check("servo:\n  end_deg: 40\n  end_deg: 35\n");
    expect(problems).toHaveLength(1);
    expect(problems[0]).toMatchObject({ line: 3, broken: true });
  });

  it("names a key with a dot without calling the file broken", () => {
    const problems = check("servo:\n  \"end.deg\": 40\n  start_deg: 5\n");
    expect(problems).toHaveLength(1);
    expect(problems[0]).toMatchObject({ line: 2, broken: false });
  });

  it("calls a file past the largest size broken", () => {
    const problems = check(`# ${"x".repeat(9000)}\na: 1\n`);
    expect(problems[0]).toMatchObject({ line: 1, column: 1, broken: true });
    expect(problems[0].text).toContain("larger than");
  });

  it("names the entries past the tree's room", () => {
    const yaml = Array.from({ length: 600 }, (_, i) => `k${i}: ${i}`).join("\n");
    const problems = check(yaml);
    expect(problems.length).toBeGreaterThan(0);
    expect(problems.every((p) => !p.broken)).toBe(true);
  });
});

if (!built) it.skip("the config check needs npm run wasm", () => {});
