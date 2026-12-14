// The kit's noises of virtual play: which noise a hit on each part makes, the roll that follows the
// ball's speed, and the player cutting the recordings and playing them, on a fake audio context.
import { describe, expect, it } from "vitest";
import { MachineNoises, ROLL, TAKES, noiseOf, rollLoop, rollVoice, type NoiseContext } from "../src/sim/noises";

const RATE = 8000; // Hz, the fake context's rate, low so that the tests stay quick

// A fake audio context that keeps every source it starts, with the gain it plays through.
function fakeContext() {
  const started: { buffer: { length: number } | null; rate: number; gain: number; filtered: boolean }[] = [];
  const param = (value = 0) => ({
    value,
    targets: [] as number[],
    setTargetAtTime(target: number) {
      this.targets.push(target);
    },
    cancelScheduledValues() {},
  });
  const buffer = (length: number, rate: number) => {
    const data = new Float32Array(length);
    return { length, sampleRate: rate, duration: length / rate, getChannelData: () => data };
  };
  const ctx = {
    currentTime: 0,
    sampleRate: RATE,
    state: "running",
    destination: {},
    createGain() {
      const node = { gain: param(1), into: null as unknown, connect: (to: unknown) => void (node.into = to) };
      return node;
    },
    createBiquadFilter() {
      const node = { type: "", frequency: param(), Q: param(), into: null as unknown, connect: (to: unknown) => void (node.into = to) };
      return node;
    },
    createBufferSource() {
      const source = {
        buffer: null as { length: number } | null,
        loop: false,
        playbackRate: param(1),
        into: null as { gain?: { value: number }; into?: unknown; type?: string } | null,
        connect(to: { gain?: { value: number }; into?: unknown; type?: string }) {
          source.into = to;
        },
        start() {
          const node = source.into!;
          const gain = node.type ? (node.into as { gain: { value: number } }) : node;
          started.push({ buffer: source.buffer, rate: source.playbackRate.value, gain: gain.gain!.value, filtered: !!node.type });
        },
      };
      return source;
    },
    createBuffer: (_channels: number, length: number, rate: number) => buffer(length, rate),
    // every recording decodes to ten seconds: noise, and a steady stretch of rolling in its middle
    decodeAudioData: async () => {
      const b = buffer(10 * RATE, RATE);
      const d = b.getChannelData();
      for (let i = 0; i < d.length; ++i) d[i] = Math.sin(i * 0.37) * (i > 3 * RATE && i < 7 * RATE ? 1 : 0.05);
      return b;
    },
    resume: async () => {},
  };
  return { ctx, started };
}

async function loaded() {
  const { ctx, started } = fakeContext();
  const noises = new MachineNoises(
    { roll: "roll", flipper: "flipper", clack: "clack", coil: "coil", bell: "bell" },
    () => ctx as unknown as NoiseContext,
    async () => new ArrayBuffer(0),
  );
  await noises.load();
  started.length = 0; // the roll's loop
  return { ctx, started, noises };
}

describe("the kit's noises", () => {
  it("rings the bell, clacks on steel and the sea lion's ball, thuds on rubber and knocks on wood", () => {
    expect(noiseOf("bell-foil")).toBe("bell");
    expect(noiseOf("sea-lion-ball")).toBe("metal");
    expect(noiseOf("post-screw")).toBe("metal");
    expect(noiseOf("sling-rubber")).toBe("rubber");
    expect(noiseOf("rubber")).toBe("rubber");
    expect(noiseOf("cabinet-wall")).toBe("wood");
    expect(noiseOf("arch-clear-plastic")).toBe("wood");
    expect(noiseOf("playfield")).toBe("wood");
  });

  it("rolls louder and higher the faster the ball runs, up to a top, and silent when it lies still", () => {
    expect(rollVoice(0).gain).toBe(0);
    expect(rollVoice(ROLL.quiet / 2).gain).toBe(0);
    const slow = rollVoice(ROLL.cruise / 2);
    const cruise = rollVoice(ROLL.cruise);
    const fast = rollVoice(ROLL.cruise * 2);
    expect(cruise.gain).toBeCloseTo(1);
    expect(slow.gain).toBeLessThan(cruise.gain);
    expect(fast.gain).toBeGreaterThan(cruise.gain);
    expect(slow.rate).toBeLessThan(cruise.rate);
    expect(fast.rate).toBeGreaterThan(cruise.rate);
    expect(rollVoice(ROLL.cruise * 100)).toEqual(rollVoice(ROLL.cruise * ROLL.top));
    expect(rollVoice(ROLL.cruise * 100).rate).toBeLessThanOrEqual(ROLL.rates[1]);
  });

  it("loops the recording's longest steady roll, its end faded into its start", () => {
    const { ctx } = fakeContext();
    const data = new Float32Array(10 * RATE);
    for (let i = 0; i < data.length; ++i) data[i] = Math.sin(i * 0.37) * (i > 3 * RATE && i < 7 * RATE ? 1 : 0.05);
    const rec = { length: data.length, sampleRate: RATE, duration: 10, getChannelData: () => data };
    const loop = rollLoop(ctx as unknown as NoiseContext, rec);
    // the steady four seconds, less 100 ms off each end and the fade
    expect(loop.length / RATE).toBeGreaterThan(3.5);
    expect(loop.length / RATE).toBeLessThan(4);
    const y = loop.getChannelData(0);
    let e = 0;
    for (const v of y) e += v * v;
    expect(Math.sqrt(e / y.length)).toBeCloseTo(1, 1);
  });

  it("plays a hit as loud as it is hard, nothing for a touch, and the same kind again only after a moment", async () => {
    const { ctx, started, noises } = await loaded();
    noises.play("wood", 300);
    noises.play("wood", 300);
    expect(started).toHaveLength(1);
    ctx.currentTime = 1;
    noises.play("wood", 600);
    noises.play("wood", 20_000);
    ctx.currentTime = 2;
    noises.play("wood", 1200);
    noises.play("rubber", 30);
    expect(started).toHaveLength(3);
    expect(started[0].gain * 2).toBeCloseTo(started[1].gain);
    expect(started[2].gain).toBeCloseTo(started[1].gain);
    expect(new Set(started.map((s) => s.rate)).size).toBeGreaterThan(1);
  });

  it("cuts each mechanical noise from its recording and plays the takes in turn", async () => {
    const { ctx, started, noises } = await loaded();
    for (let k = 0; k < 5; ++k) {
      ctx.currentTime = k;
      noises.play("coil");
    }
    expect(started).toHaveLength(5);
    expect(started[0].buffer!.length).toBe(Math.round(TAKES.coil.length * RATE));
    expect(started[0].buffer).not.toBe(started[1].buffer);
    expect(started[4].buffer).toBe(started[0].buffer);
    ctx.currentTime = 10;
    noises.play("plunger");
    expect(started[5].filtered).toBe(true);
  });

  it("plays nothing before the browser lets the context sound", async () => {
    const { ctx, started, noises } = await loaded();
    ctx.state = "suspended";
    noises.play("bell", 1000);
    expect(started).toHaveLength(0);
  });
});
