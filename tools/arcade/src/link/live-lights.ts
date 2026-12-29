// The lines through which the firmware's live lights take the LEDs' colors from the Arcade, as
// host/live-lights.h gives them, and the bytes of a frame for the machine's chains.

export const LIVE_LIGHTS_LIVE = "LIGHTS LIVE";
export const LIVE_LIGHTS_STOP = "LIGHTS STOP";
const LED_BYTES = 3; // red, green and blue
const ANSWER = /^LIGHTS (READY|FAIL|END) (.*)$/;
const READY = /^(\d+)((?: \d+){6})$/;

export type LiveLightsAnswer =
  | { kind: "ready"; capMa: number; leds: number[] } // the lights' cap and the LEDs of each chain
  | { kind: "fail" | "end"; why: string };

// Reads an answer of the live lights, nothing for any other line.
export function readLiveLights(text: string): LiveLightsAnswer | undefined {
  const line = ANSWER.exec(text);
  if (!line) return undefined;
  if (line[1] !== "READY") return { kind: line[1] === "END" ? "end" : "fail", why: line[2]! };
  const ready = READY.exec(line[2]!);
  if (!ready) return undefined;
  return { kind: "ready", capMa: Number(ready[1]), leds: ready[2]!.trim().split(" ").map(Number) };
}

// Gets the line of a frame with its bytes behind it, for a machine with these LEDs on each chain. An
// LED the colors lack stays dark.
export function liveFrame(chains: Uint8Array[], leds: number[]): Uint8Array {
  const total = LED_BYTES * leds.reduce((sum, n) => sum + n, 0);
  const head = new TextEncoder().encode(`LIGHTS FRAME ${total}\n`);
  const out = new Uint8Array(head.length + total);
  out.set(head);
  let at = head.length;
  leds.forEach((n, c) => {
    out.set((chains[c] ?? new Uint8Array(0)).subarray(0, LED_BYTES * n), at);
    at += LED_BYTES * n;
  });
  return out;
}

// Gets the chains, A to F, on which the machine holds another count of LEDs than the colors.
export const otherChains = (chains: Uint8Array[], leds: number[]): string[] =>
  leds.flatMap((n, c) => {
    const here = (chains[c]?.length ?? 0) / LED_BYTES;
    return here === n ? [] : [`${"ABCDEF"[c]} ${n} ≠ ${here}`];
  });
