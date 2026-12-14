// The Simulate tab's machine on a module older than the Arcade: a start that throws, because the
// module lacks a function the Arcade calls, leaves the power at "failed" instead of "starting".
import { afterEach, describe, expect, it, vi } from "vitest";

// a module built before the functions the start calls existed
vi.mock("../src/sim/lights", async (importOriginal) => ({
  ...(await importOriginal<typeof import("../src/sim/lights")>()),
  loadLights: async () => ({}),
}));

const { machine, power, powerOff, powerOn, playRun } = await import("../src/ui/studio/tabs/simulate/simulate-state");
const { loadModel } = await import("../src/state");
const { sources } = await import("../src/sources");

describe("a start on a module that lacks a function the Arcade calls", () => {
  const errors = vi.spyOn(console, "error").mockImplementation(() => {});
  afterEach(() => {
    powerOff();
    errors.mockClear();
  });

  it("sets the power to failed with the switch, and names the error on the console", async () => {
    await powerOn(loadModel(sources));
    expect(power.value).toBe("failed");
    expect(machine.value).toBeNull();
    expect(errors).toHaveBeenCalledOnce();
  });

  it("sets the power to failed for a run played back, and gets the reason", async () => {
    const run = { config: "", game: "free-play", seed: 1, lengthUs: 0, events: [] };
    expect(await playRun(run as unknown as Parameters<typeof playRun>[0])).toBe("the machine did not start");
    expect(power.value).toBe("failed");
  });
});
