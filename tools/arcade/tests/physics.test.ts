// The ball of virtual play on the trailer's surfaces: the plunger, the bumpers' contacts, the drain,
// the scoop, the crocodile, the sea lion, the spinner, the hit targets and a long game that the machine
// keeps in play.
import { ROTOR_STEPS } from "../src/sim/host";
import { readFileSync } from "node:fs";
import { gunzipSync } from "node:zlib";
import { beforeAll, describe, expect, it } from "vitest";
import flipperSvg from "../../../assets/playfield/parts/flipper.svg?raw";
import { BUMPERS, type SnapshotFace } from "../src/sim/physics";
import { PLUNGER, SCOOP_SEAT, SPINNER, VirtualPlay, flipperOutline, readSnapshot, type PlayModule } from "../src/sim/play";

const SNAPSHOT = new URL("../../../assets/videos/trailer/blender/physics-surfaces.json.gz", import.meta.url);
const LANES = [
  { id: "ir-top-lane-1", point: [134.3, 38.3] as [number, number] },
  { id: "ir-top-lane-2", point: [159.7, 44.6] as [number, number] },
  { id: "ir-top-lane-3", point: [185.3, 51.4] as [number, number] },
];

// the left target on E-4 and the right bell on E-7, at their places in the drawing
const TARGETS = [
  { id: "target-left", point: [29.46, 232.4] as [number, number], source: 3 },
  { id: "bell-right", point: [196.063, 88.37] as [number, number], source: 6 },
];

let faces: SnapshotFace[];
// the outputs of the one machine the tests share, which every rig empties
const out = { coils: [] as number[], lit: [] as string[], virtual: 0, lost: 0, noises: [] as string[] };
let play: VirtualPlay;
beforeAll(() => {
  faces = JSON.parse(gunzipSync(readFileSync(SNAPSHOT)).toString()) as SnapshotFace[];
  play = new VirtualPlay(
    faces,
    { left: flipperOutline(flipperSvg, [85.046, 371.46], false), right: flipperOutline(flipperSvg, [132.029, 371.46], true) },
    LANES,
    { noise: (n) => out.noises.push(n), coil: (c) => out.coils.push(c), lit: (p) => out.lit.push(p), virtual: (_, turns) => (out.virtual += turns), lost: () => ++out.lost },
    TARGETS,
  );
}, 60_000);

// Gets numbers from 0 up to 1 that repeat from a seed, so the kickers' spread runs the same each time.
function seeded(seed: number): () => number {
  return () => {
    seed = (seed * 1664525 + 1013904223) >>> 0;
    return seed / 2 ** 32;
  };
}

// The shared machine of virtual play at rest, on a module that only takes the fed events, with a
// clock in ms and the kickers' spread from a fixed seed.
function rig(armed = true) {
  const fed: { type: string; source: number; payload: number; at: number }[] = [];
  Object.assign(out, { coils: [], lit: [], virtual: 0, lost: 0, noises: [] });
  const clock = { now: 0 };
  const m = {
    nowMs: () => clock.now,
    contactsArmed: () => armed,
    feedEvent: (type: string, source: number, payload: number, at: number) => (fed.push({ type, source, payload, at }), true),
  } as unknown as PlayModule;
  play.reset();
  play.table.random = seeded(1);
  play.virtualMode = false;
  play.tempo = 1;
  const run = (ms: number, each?: (i: number) => void) => {
    for (let i = 0; i < ms; ++i) {
      each?.(i);
      play.pass(m);
      ++clock.now;
    }
  };
  const launch = (pullMs: number) => {
    play.plunger(m, true);
    run(pullMs);
    play.plunger(m, false);
  };
  return { play, m, fed, out, clock, run, launch };
}

describe("virtual play", { timeout: 30_000 }, () => {
  it("reads the snapshot gzipped and plain", async () => {
    const gz = new Uint8Array(readFileSync(SNAPSHOT));
    const plain = new TextEncoder().encode(JSON.stringify(faces.slice(0, 3)));
    expect((await readSnapshot(gz)).length).toBe(faces.length);
    expect(await readSnapshot(plain)).toEqual(faces.slice(0, 3));
  });

  it("keeps the ball on the plunger until it is shot, and shoots it to the top lanes", () => {
    const { play, run, launch, out } = rig();
    run(500);
    expect(play.ball.drawing[0]).toBeCloseTo(PLUNGER[0], 0);
    expect(play.ball.drawing[1]).toBeCloseTo(PLUNGER[1], 0);
    launch(1000);
    run(1500);
    expect(out.lit.some((p) => p.startsWith("ir-top-lane"))).toBe(true);
    expect(play.ball.drawing[1]).toBeLessThan(PLUNGER[1] - 50);
  });

  it("lets a ball shot with a short pull roll back down the shooter lane onto the plunger", () => {
    const { play, run, launch, out } = rig();
    run(500);
    launch(150);
    let top = PLUNGER[1];
    run(3000, () => (top = Math.min(top, play.ball.drawing[1])));
    expect(top).toBeLessThan(PLUNGER[1] - 50);
    expect(out.lit.some((p) => p.startsWith("ir-top-lane"))).toBe(false);
    expect(play.ball.drawing[1]).toBeCloseTo(PLUNGER[1], 0);
  });

  it("feeds a bumper's contact only while the host arms the contacts", () => {
    for (const armed of [true, false]) {
      const { play, run, fed } = rig(armed);
      const [x, y] = BUMPERS[0];
      play.ball.place(x + 14, y - 14, 4.5);
      play.ball.push(-300, 300);
      run(300);
      expect(fed.some((e) => e.type === "solenoidHit" && e.source === 0)).toBe(armed);
    }
  });

  it("closes a hit target's contact when the ball hits it, armed or not, and no other contact", () => {
    for (const [from, to, source] of [
      [[60, 262], [29.46, 232.4], 3],
      [[150, 60], [196.063, 88.37], 6],
    ] as const) {
      for (const armed of [true, false]) {
        const { play, run, fed } = rig(armed);
        play.ball.place(from[0], from[1], 4.6);
        const d = Math.hypot(to[0] - from[0], to[1] - from[1]);
        play.ball.push(((to[0] - from[0]) / d) * 500, ((to[1] - from[1]) / d) * 500);
        run(300);
        const closed = fed.filter((e) => e.type === "contactClosed");
        expect(closed.length, `${source} armed ${armed}`).toBeGreaterThan(0);
        expect(closed.every((e) => e.source === source)).toBe(true);
      }
    }
  });

  it("kicks a ball off a bumper and out of the scoop a little differently each time", () => {
    const after = (random: number) => {
      const { play, run } = rig();
      play.table.random = () => random;
      const [x, y] = BUMPERS[0];
      play.ball.place(x + 14, y - 14, 4.5);
      play.ball.push(-300, 300);
      run(60);
      const bumper = play.ball.drawing;
      play.ball.place(SCOOP_SEAT[0] + 1, SCOOP_SEAT[1], 4.5);
      run(1300);
      return [bumper, play.ball.drawing];
    };
    const [low, high] = [after(0), after(0.99)];
    for (const k of [0, 1]) expect(Math.hypot(low[k][0] - high[k][0], low[k][1] - high[k][1])).toBeGreaterThan(1);
  });

  it("carries a ball shot hard into the crocodile over its loop onto the red track, and lets a slow one fall back", () => {
    for (const [speed, over] of [[1100, true], [600, false]] as const) {
      let track = false;
      let end = false;
      shoot([112, 345], [176, 160], speed, 3000, (x, y) => {
        const z = play.ball.drawing[2];
        track ||= z > 14 && y > 200 && x > 168;
        end ||= track && z < 8 && y > 305;
      });
      expect(track).toBe(over);
      expect(end).toBe(over);
    }
  });

  it("reports a flipper's snap and fall once, the plunger's shot, a bumper's coil only while armed and the ball's knocks", () => {
    for (const armed of [true, false]) {
      const { play, run, out, launch } = rig(armed);
      play.flipper("left", true);
      play.flipper("left", true);
      play.flipper("left", false);
      expect(out.noises).toEqual(["flipUp", "flipDown"]);
      run(10);
      launch(800);
      expect(out.noises).toContain("plunger");
      out.noises.length = 0;
      const [x, y] = BUMPERS[0];
      play.ball.place(x + 14, y - 14, 4.5);
      play.ball.push(-300, 300);
      run(300);
      expect(out.noises.includes("coil")).toBe(armed);
      expect(out.noises.some((n) => n === "rubber" || n === "wood")).toBe(true);
    }
  });

  // Shoots the ball from a drawing point toward another at speed mm/s, and runs it for ms.
  function shoot(from: [number, number], to: [number, number], speed: number, ms: number, each: (x: number, y: number, v: number) => void) {
    const { play, run } = rig();
    const d = Math.hypot(to[0] - from[0], to[1] - from[1]);
    play.ball.place(from[0], from[1], 4.6);
    play.ball.push(((to[0] - from[0]) / d) * speed, ((to[1] - from[1]) / d) * speed);
    run(ms, () => each(play.ball.drawing[0], play.ball.drawing[1], play.ball.v.length()));
  }

  it("runs a ball shot up the left lane through the spinner round the top to the right bell, and one too slow back", () => {
    for (const [speed, round] of [[650, true], [500, false]] as const) {
      let there = false;
      shoot([60, 262], [27, 166], speed, 3000, (x, y) => (there ||= x > 200 && y > 60 && y < 100));
      expect(there).toBe(round);
    }
  });

  it("slows a fast ball on the green track's walls, while a ball fast enough still crosses its crest", () => {
    for (const [speed, most] of [[1200, 600], [900, 600]]) {
      let over = false;
      let fastest = 0;
      shoot([125, 325], [63, 188], speed, 2000, (x, y, v) => {
        if (x > 180 && y < 60) fastest = Math.max(fastest, v);
        over ||= x > 195 && y > 60 && y < 80;
      });
      expect(over).toBe(true);
      expect(fastest).toBeLessThan(most);
    }
  });

  it("stamps a fed event with the time of the pass it happens in", () => {
    const { play, run, fed, clock } = rig();
    play.ball.place(100, 404, 4.5);
    clock.now = 7;
    run(1);
    expect(fed).toEqual([{ type: "ballDrained", source: 0, payload: 0, at: 8000 }]);
  });

  it("rolls at half the clock's pace a quarter of the way in the same time, the ball's time running at a half", () => {
    const { play, run } = rig();
    const from = 250;
    const fall = (tempo: number) => {
      play.reset();
      play.tempo = tempo;
      play.ball.place(108, from, 4.5);
      run(150);
      return play.ball.drawing[1] - from;
    };
    const full = fall(1);
    const half = fall(0.5);
    expect(full).toBeGreaterThan(2);
    expect(half / full).toBeCloseTo(0.25, 1);
  });

  it("drains a ball past the flippers and lets it out again on the plunger", () => {
    const { play, run, fed } = rig();
    play.ball.place(108, 390, 4.5);
    play.ball.push(0, 400);
    run(400);
    expect(fed.filter((e) => e.type === "ballDrained")).toHaveLength(1);
    expect(play.ball.drawing[0]).toBeCloseTo(PLUNGER[0], 0);
  });

  it("holds a ball in the scoop for a second and throws it out with coil 3", () => {
    const { play, run, out } = rig();
    play.ball.place(SCOOP_SEAT[0] + 1, SCOOP_SEAT[1], 4.5);
    run(900);
    expect(out.coils).toEqual([]);
    expect(play.ball.drawing[0]).toBeCloseTo(SCOOP_SEAT[0], 1);
    run(400);
    expect(out.coils).toEqual([3]);
    run(300);
    expect(Math.hypot(play.ball.drawing[0] - SCOOP_SEAT[0], play.ball.drawing[1] - SCOOP_SEAT[1])).toBeGreaterThan(10);
  });

  it("scores the spinner's turns only in the virtual mode", () => {
    for (const mode of [true, false]) {
      const { play, run, out } = rig();
      play.virtualMode = mode;
      play.ball.place(SPINNER[0], SPINNER[1] + 15, 4.5);
      play.ball.push(0, -600);
      run(100);
      expect(out.lit).toContain("spinner");
      expect(out.virtual > 0).toBe(mode);
    }
  });

  it("spins the sea lion with a hit, which coasts on and slows, reported as the sensor reports it", () => {
    const { play, run, fed } = rig();
    play.ball.place(120.43, 195, 4.5);
    play.ball.push(0, -500);
    run(3000);
    const moved = fed.filter((e) => e.type === "rotorMoved");
    expect(moved.length).toBeGreaterThan(2);
    // the rod turns on for a while after the hit, each report the sensor's dead band past the last
    expect(moved.at(-1)!.at - moved[0]!.at).toBeGreaterThan(200_000);
    const apart = (a: number, b: number) => Math.abs((((b - a) % ROTOR_STEPS) + ROTOR_STEPS * 1.5) % ROTOR_STEPS - ROTOR_STEPS / 2);
    for (let i = 1; i < moved.length - 1; ++i) expect(apart(moved[i - 1]!.payload, moved[i]!.payload)).toBeGreaterThanOrEqual(12);
    // the reports lie farther apart as the spin slows
    expect(moved[2]!.at - moved[1]!.at).toBeLessThan(moved.at(-1)!.at - moved.at(-2)!.at);
    const stopped = fed.filter((e) => e.type === "rotorStopped");
    expect(stopped).toHaveLength(1);
    expect(stopped[0]!.payload).toBe(moved.at(-1)!.payload);
    expect(stopped[0]!.at).toBeGreaterThan(moved.at(-1)!.at);
    expect(play.seaLion).toBe(stopped[0]!.payload);
  });

  it("spins the sea lion without power as well", () => {
    const { play, run } = rig(false);
    play.ball.place(120.43, 195, 4.5);
    play.ball.push(0, -500);
    run(3000);
    expect(play.seaLion).not.toBe(0);
  });

  it("frees a ball with a shove of the cabinet, never one on the plunger", () => {
    const { play } = rig();
    play.nudge();
    expect(play.ball.v.length()).toBe(0);
    play.ball.place(150, 300, 4.5);
    play.nudge();
    expect(play.ball.v.y).toBeGreaterThan(0);
    expect(play.ball.v.x).toBeLessThan(0);
  });

  it("puts a ball that leaves the machine back onto the plunger", () => {
    const { play, run, out } = rig();
    play.ball.place(100, -40, 60);
    run(1);
    expect(out.lost).toBe(1);
    expect(play.ball.drawing[1]).toBeCloseTo(PLUNGER[1], 0);
  });

  it("keeps the ball in play for five minutes of flips, with no ball stuck and none lost", () => {
    const { play, run, launch, out, fed } = rig();
    // a player flips up to 40 ms late, so the shots go elsewhere than straight into the crocodile
    const late = seeded(7);
    const flip = () => 250 + Math.floor(late() * 40);
    let left = 0;
    let right = 0;
    let still = 0;
    let stuck = 0;
    run(300_000, () => {
      const [x, y] = play.ball.drawing;
      const v = play.ball.v.length();
      if (x > 220 && y > 405 && v < 5) launch(1000);
      const falling = play.ball.v.y < 0 && y > 345 && y < 368;
      if (left <= 0 && falling && x < 108) left = flip();
      if (right <= 0 && falling && x > 108 && x < 150) right = flip();
      play.flipper("left", left <= 250 && left-- > 120);
      play.flipper("right", right <= 250 && right-- > 120);
      if (left > 250) --left;
      if (right > 250) --right;
      still = v < 2 ? still + 1 : 0;
      if (still === 3000) ++stuck;
    });
    expect(out.lost).toBe(0);
    expect(stuck).toBe(0);
    expect(fed.filter((e) => e.type === "ballDrained").length).toBeGreaterThan(3);
    expect(fed.filter((e) => e.type === "solenoidHit").length).toBeGreaterThan(20);
  }, 60_000);
});
