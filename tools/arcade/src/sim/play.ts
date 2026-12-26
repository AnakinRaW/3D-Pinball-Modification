// Virtual play: the ball of physics.ts on the machine, the flippers on the player's keys, and every
// sensor the ball crosses turned into the driver event the real driver would publish, fed into the
// module at the time of the pass it happens in. The game in the module plays on these events as on
// the machine's.
//
// The machine's mechanics that no driver reports stand in here as the stock machine does them: the
// plunger shoots the ball, the drain's ball store gives the ball back at once, and the scoop holds a
// ball for a second before its kicker throws it out. The virtual mode adds what the machine cannot
// have, such as points for the spinner's turns, beside the firmware's score. The ball may run slower
// than the clock, as the trailer shows it, while the firmware keeps the clock's time.
import { laterUs, nowUs, type FeedModule } from "./feed";
import { ROTOR_STEPS } from "./host";
import { noiseOf, type Noise } from "./noises";
import { Ball, DT, R, Table, type Contact, type Side, type SnapshotFace, buildSurfaces } from "./physics";

export const PLUNGER: [number, number, number] = [224.4, 412.83, 5.69]; // the ball on the plunger's tip, runs.py: PLUNGER
export const SCOOP_SEAT: [number, number, number] = [31.47, 124.57, -1.0]; // the ball seated in the scoop, game.py: SCOOP_SEAT
const SCOOP = { reach: 4, still: 80, holdMs: 1000, pullMs: 30 }; // mm, mm/s a ball circling in the bowl stays under, the Free play hold, the kicker's pull, by eye
// the scoop throws the ball up the board toward bumper 3's lower left side, game.py: KICK_AIM; speeds
// mm/s across and up, inside the trailer's ranges
const SCOOP_KICK = { aim: [64.0, 109.9] as [number, number], speed: 450, up: 800 };
// the kicker throws a little harder or softer each time and a few degrees off its aim: a share of the
// speeds and degrees either way, by eye
const SCOOP_SPREAD = { speed: 0.1, turn: 5 };
// The crocodile's half loop at the back of its mouth. The loop's radius of 8 mm less the ball's leaves
// the ball's center a turn of 3.5 mm, which the steps of 1 ms meet as a hit each, so the ball loses its
// speed there and falls back. A ball that touches the loop fast enough to come over its top rides a
// curve over it instead and leaves on the red track, which starts in the mouth below the loop.
const CROC = {
  top: 26.4, // mm over the board, the ball's center at the loop's top: the snapshot's loop at 30.9 mm less R
  turn: 3.5, // mm, the turn of the ball's center at the top: scene.py's loop_r of 8 mm less R
  over: [187, 126, 32] as const, // the ride's control point, drawing mm and mm over the board; its curve passes 26.4 mm
  track: [178, 158, 23.8] as const, // the ball on the red track in the mouth: the snapshot's floor at 19.3 mm plus R
  keep: 0.8, // the share of the speed the loop leaves the ball, by eye
  slowest: 200, // mm/s the ride takes at least
};
const DRAIN = { y: 402, x: 205 }; // a ball past y and left of x has drained, physics.py: simulate
const LAUNCH = { min: 500, max: 1150, fullMs: 1000, reach: 6, still: 20 }; // mm/s, the pull's time to full, mm, mm/s
// the sea lion: its pivot, runs.py; the turn a hit gives the rod, steps/s for each mm/s of push the
// ball loses, how long its spin takes to fall to a third, s, and the spin under which it stands still,
// steps/s, all by eye; the steps it moves before the sensor reports it, the firmware's
// MagneticRotaryDriver::DEAD_STEPS; and how long it rests before the sensor reports its stop, ms
const SEA_LION = { pivot: [120.43, 169.65] as [number, number], spinPerMmS: 9, coast: 0.35, still: 40, dead: 12, restMs: 300 };
// a shove of the cabinet: mm/s up the board and across toward the middle, by eye
const NUDGE = { up: 400, across: 200, middle: 108 };
// the machine's box in the drawing, mm: x, y and the height under the board a ball never leaves
const MACHINE = { x: [-10, 240], y: [-10, 440], below: -10 };
const LANE_REACH = 6; // mm in the board's plane from a sensor's point that the ball passes it
// the snapshot's parts whose hit closes a hit target's contact: a target's face, a bell and its foil ring
const TARGET_FACES = ["target-face", "bell", "bell-foil"];
const TARGET_REACH = 20; // mm in the board's plane from a target's place in the drawing to a ball on it, by eye
// the spinner's flap across the left lane in the drawing, mm, scene.py: x and y of deco-spinner-flap
export const SPINNER: [number, number] = [24.69, 166.42];
const SPIN = { reach: 7, below: 20, mmSPerTurn: 150, arm: 8, still: 1, hang: 0.02 }; // mm, mm over the board, a turn for each 150 mm/s by eye, mm from the rod to the flap's middle, rad/s, share a step
// The flap coasts down from the ball's push in the time that turns it once for each SPIN.mmSPerTurn of the
// ball's speed, as the virtual mode counts its turns.
const SPIN_COAST = (2 * Math.PI * SPIN.arm) / SPIN.mmSPerTurn; // s
export const SPINNER_POINTS = 100; // the virtual mode's points for a turn of the spinner, a decision

// A hit target as virtual play finds it: its part of the drawing, the part's place there and the
// contact driver's source of its pin, 3 for E-4.
export interface PlayTarget {
  id: string;
  point: [number, number];
  source: number;
}

// What virtual play hands the views and the recorder.
export interface PlayOutputs {
  coil(coil: number, pullMs: number): void; // a coil of the machine's mechanics pulled, 3 the scoop
  lit(part: string): void; // the ball passed a sensor that publishes nothing yet, such as an IR lane
  virtual(feature: "spinner", value: number): void; // the virtual mode scored
  lost(): void; // the ball went through a gap of the surfaces and back onto the plunger
  noise?(noise: Noise, speed: number): void; // the kit made a noise, a hit at speed mm/s
}

// Gets the outline of a flipper's bat in the drawing from the flipper part's path and its
// placement, mirrored for the right bat as the drawing mirrors it.
export function flipperOutline(partSvg: string, at: [number, number], mirror: boolean): [number, number][] {
  const d = /<path[^>]*class="flipper"[^>]*d="([^"]+)"/.exec(partSvg)?.[1] ?? "";
  const nums = [...d.matchAll(/-?\d+(?:\.\d+)?/g)].map((m) => Number(m[0]));
  const out: [number, number][] = [];
  for (let i = 0; i + 1 < nums.length; i += 2) out.push([at[0] + (mirror ? -nums[i] : nums[i]), at[1] + nums[i + 1]]);
  return out;
}

// Reads the snapshot's faces from its file's bytes, gzip or plain JSON.
export async function readSnapshot(bytes: Uint8Array): Promise<SnapshotFace[]> {
  let text: string;
  if (bytes[0] === 0x1f && bytes[1] === 0x8b) {
    const stream = new Response(bytes as BodyInit).body!.pipeThrough(new DecompressionStream("gzip"));
    text = await new Response(stream).text();
  } else text = new TextDecoder().decode(bytes);
  return JSON.parse(text) as SnapshotFace[];
}

export type PlayModule = FeedModule & { nowMs(): number };
// the ball's velocity in the board's frame, mm/s
type Velocity = { x: number; y: number; length(): number };

// Gets the point at a share of the ride over the crocodile's loop: a curve from where the ball met the
// loop past CROC.over onto the red track.
function rideAt(from: readonly [number, number, number], share: number): [number, number, number] {
  const [a, b, c] = [(1 - share) ** 2, 2 * share * (1 - share), share ** 2];
  return [0, 1, 2].map((k) => a * from[k] + b * CROC.over[k] + c * CROC.track[k]) as [number, number, number];
}

export class VirtualPlay {
  readonly table: Table;
  readonly ball: Ball;
  // the scoop's hold: the module's time in ms at which the kicker throws, null while it holds nothing
  private scoopUntil: number | null = null;
  // the ride over the crocodile's loop: where it began, the s it has run and lasts, and the speed it leaves
  // the ball onto the red track with; null while the ball rolls freely
  private ride: { from: [number, number, number]; t: number; span: number; speed: number } | null = null;
  // the plunger: the module's time in ms its pull began, null while nobody pulls
  private pullFrom: number | null = null;
  private rotor = 0; // the sea lion's position in steps, as the sensor last reported it
  private rotorAt = 0; // where it stands, in steps that do not wrap
  private rotorRate = 0; // steps/s it turns at
  private rotorStill: number | null = null; // the module's time in ms its ROTOR_STOPPED is due
  private flap = 0; // rad the spinner's flap stands turned about its rod
  private flapRate = 0; // rad/s it turns at
  private near = new Set<string>(); // the sensors the ball lies at, which fire again only after it left
  virtualMode = false;
  // the ball's time for each of the clock's, 1 in real time and at most 1
  tempo = 1;

  constructor(
    faces: SnapshotFace[],
    flippers: Record<Side, [number, number][]>,
    private readonly lanes: { id: string; point: [number, number] }[],
    private readonly out: PlayOutputs,
    private readonly targets: PlayTarget[] = [],
  ) {
    this.table = new Table(buildSurfaces(faces), flippers);
    this.ball = new Ball(...PLUNGER);
  }

  // Puts the ball back on the plunger with the machine at rest, as on a machine switched on afresh.
  reset(): void {
    this.ball.place(...PLUNGER);
    this.scoopUntil = null;
    this.ride = null;
    this.pullFrom = null;
    this.rotor = 0;
    this.rotorAt = 0;
    this.rotorRate = 0;
    this.rotorStill = null;
    this.flap = 0;
    this.flapRate = 0;
    this.near.clear();
    for (const f of Object.values(this.table.flippers)) Object.assign(f, { up: 0, rate: 0, pressed: false });
  }

  // Holds a flipper up while its key is down.
  flipper(side: Side, down: boolean): void {
    const flipper = this.table.flippers[side];
    if (flipper.pressed !== down) this.out.noise?.(down ? "flipUp" : "flipDown", 0);
    flipper.pressed = down;
  }

  // Pulls the plunger while its key is down and shoots the ball resting on its tip as the key lets go,
  // the harder the longer it was pulled.
  plunger(m: PlayModule, down: boolean): void {
    const now = m.nowMs();
    if (down) {
      this.pullFrom ??= now;
      return;
    }
    if (this.pullFrom === null) return;
    const share = Math.min(1, Math.max(0, (now - this.pullFrom) / LAUNCH.fullMs));
    this.pullFrom = null;
    const [x, y] = this.ball.drawing;
    if (Math.hypot(x - PLUNGER[0], y - PLUNGER[1]) > LAUNCH.reach || this.ball.v.length() > LAUNCH.still) return;
    this.ball.push(0, -(LAUNCH.min + (LAUNCH.max - LAUNCH.min) * share));
    this.out.noise?.("plunger", 0);
  }

  // Shoves the cabinet: the ball takes NUDGE up the board and toward the middle, which frees a ball
  // the machine holds still where no flipper reaches it.
  nudge(): void {
    const [x] = this.ball.drawing;
    if (this.scoopUntil !== null || this.ride || (Math.hypot(x - PLUNGER[0], this.ball.drawing[1] - PLUNGER[1]) < LAUNCH.reach)) return;
    this.ball.shove(Math.sign(NUDGE.middle - x) * NUDGE.across, -NUDGE.up);
  }

  // Gets where the sea lion stands, in the sensor's steps, which it turns to with or without power.
  get seaLion(): number {
    return ((Math.round(this.rotorAt) % ROTOR_STEPS) + ROTOR_STEPS) % ROTOR_STEPS;
  }

  // Gets the angle in radians the spinner's flap stands turned about its rod.
  get spinner(): number {
    return this.flap;
  }

  // Gets the ball's speed along the floor it rolls on as the clock runs, mm/s, 0 while it flies.
  get rolling(): number {
    const { floor, v } = this.ball;
    if (!floor || this.scoopUntil !== null || this.ride) return 0;
    return v.clone().addScaledVector(floor, -v.dot(floor)).length() * Math.min(1, Math.max(0, this.tempo));
  }

  // Gets how far the plunger is pulled, 0 to 1.
  pull(m: PlayModule): number {
    return this.pullFrom === null ? 0 : Math.min(1, Math.max(0, (m.nowMs() - this.pullFrom) / LAUNCH.fullMs));
  }

  // Runs one millisecond of the ball before the module's next pass, and feeds that pass the events
  // the ball set off, stamped with its time.
  pass(m: PlayModule): void {
    const now = m.nowMs();
    const at = laterUs(nowUs(m), 1000);
    if (this.rotorStill !== null && now >= this.rotorStill) {
      m.feedEvent("rotorStopped", 0, this.rotor, at);
      this.rotorStill = null;
    }
    const dt = DT * Math.min(1, Math.max(0, this.tempo));
    this.coast(dt);
    this.turnSeaLion(m, dt, at, now);
    if (this.scoopUntil !== null) {
      this.table.step(null, false, dt);
      if (now < this.scoopUntil) return;
      this.scoopUntil = null;
      this.out.coil(3, SCOOP.pullMs);
      this.out.noise?.("coil", 0);
      const [ax, ay] = SCOOP_KICK.aim;
      const spread = (share: number) => 1 + (2 * this.table.random() - 1) * share;
      const angle = Math.atan2(ay - SCOOP_SEAT[1], ax - SCOOP_SEAT[0]) + ((spread(1) - 1) * SCOOP_SPREAD.turn * Math.PI) / 180;
      const speed = SCOOP_KICK.speed * spread(SCOOP_SPREAD.speed);
      this.ball.push(speed * Math.cos(angle), speed * Math.sin(angle), SCOOP_KICK.up * spread(SCOOP_SPREAD.speed));
      return;
    }
    if (this.ride) {
      this.table.step(null, false, dt);
      this.rideOn(dt);
      return;
    }
    const before = this.ball.v.clone();
    const met = this.table.step(this.ball, m.contactsArmed(), dt);
    for (const c of met) this.contact(m, c, before, at);
    const [x, y, z] = this.ball.drawing;
    if (x < MACHINE.x[0] || x > MACHINE.x[1] || y < MACHINE.y[0] || y > MACHINE.y[1] || z < MACHINE.below) {
      // a ball through a gap of the surfaces goes back onto the plunger, as a player puts it there
      this.ball.place(...PLUNGER);
      this.out.lost();
      return;
    }
    if (y > DRAIN.y && x < DRAIN.x) {
      m.feedEvent("ballDrained", 0, 0, at);
      // Free play's ball store lets the ball out at once, back onto the plunger
      this.ball.place(...PLUNGER);
      return;
    }
    if (Math.hypot(x - SCOOP_SEAT[0], y - SCOOP_SEAT[1]) < SCOOP.reach && z < R && this.ball.v.length() < SCOOP.still) {
      this.ball.place(...SCOOP_SEAT);
      this.scoopUntil = now + SCOOP.holdMs;
      return;
    }
    this.sensors(x, y, z);
  }

  // The spinner's flap turns on from the ball's push, slows down and comes to hang straight down again.
  // Turns the sea lion on with its spin, which its bearing slows, and reports it as the sensor does:
  // a position once it lies the dead band from the last, and the stop once it rests.
  private turnSeaLion(m: PlayModule, dt: number, at: number, now: number): void {
    if (this.rotorRate === 0) return;
    this.rotorAt += this.rotorRate * dt;
    this.rotorRate *= Math.exp(-dt / SEA_LION.coast);
    const stops = Math.abs(this.rotorRate) < SEA_LION.still;
    if (stops) this.rotorRate = 0;
    const steps = ((Math.round(this.rotorAt) % ROTOR_STEPS) + ROTOR_STEPS) % ROTOR_STEPS;
    const apart = Math.abs(((steps - this.rotor + ROTOR_STEPS * 1.5) % ROTOR_STEPS) - ROTOR_STEPS / 2);
    if (apart >= SEA_LION.dead || (stops && apart > 0)) {
      this.rotor = steps;
      m.feedEvent("rotorMoved", 0, this.rotor, at);
    }
    if (stops) this.rotorStill = now + SEA_LION.restMs;
  }

  private coast(dt: number): void {
    this.flap += this.flapRate * dt;
    this.flapRate *= Math.exp(-dt / SPIN_COAST);
    if (Math.abs(this.flapRate) >= SPIN.still) return;
    this.flapRate = 0;
    const turns = Math.round(this.flap / (2 * Math.PI));
    this.flap -= (this.flap - turns * 2 * Math.PI) * SPIN.hang;
  }

  private contact(m: PlayModule, c: Contact, before: Velocity, at: number): void {
    if (c.kind === "bumper") {
      if (!m.contactsArmed()) return;
      m.feedEvent("solenoidHit", Number(c.part), 0, at);
      this.out.noise?.("coil", 0);
      return;
    }
    if (c.kind === "flipper") this.out.noise?.("rubber", c.speed);
    if (c.kind !== "hit") return;
    this.out.noise?.(noiseOf(c.part), c.speed);
    if (TARGET_FACES.includes(c.part)) this.closeTarget(m, at);
    if (c.part === "crocodile-loop") this.rideOver(before);
    if (!c.part.startsWith("sea-lion")) return;
    // The rod takes the push the ball lost, about its pivot, as the trailer's runs.py turns it.
    const [x, y] = this.ball.drawing;
    const push = { x: before.x - this.ball.v.x, y: -(before.y - this.ball.v.y) };
    const r = { x: x - SEA_LION.pivot[0], y: y - SEA_LION.pivot[1] };
    const torque = r.x * push.y - r.y * push.x;
    const spin = Math.hypot(push.x, push.y) * SEA_LION.spinPerMmS * (torque > 0 ? 1 : -1);
    if (Math.abs(spin) < SEA_LION.still) return;
    this.rotorRate += spin;
    this.rotorStill = null;
  }

  // Closes the contact of the hit target nearest the ball, which publishes a closure as the contact
  // driver does. A ball on a part that no config places a target on closes nothing.
  private closeTarget(m: PlayModule, at: number): void {
    const [x, y] = this.ball.drawing;
    let near: PlayTarget | null = null;
    let nearest = TARGET_REACH;
    for (const t of this.targets) {
      const d = Math.hypot(t.point[0] - x, t.point[1] - y);
      if (d > nearest) continue;
      near = t;
      nearest = d;
    }
    if (near) m.feedEvent("contactClosed", near.source, 0, at);
  }

  // Starts the ride over the crocodile's loop for a ball that met the loop at the speed `before`, as fast
  // as coming over the loop's top needs: the climb to the top, and at the top the speed the turn needs
  // to hold the ball to the loop.
  private rideOver(before: Velocity): void {
    if (this.ride) return;
    const [x, y, z] = this.ball.drawing;
    const g = -this.table.gravity.z;
    const speed = before.length();
    // a ball falling back from the loop moves down the board, -y in the board's frame
    if (before.y <= 0 || speed * speed < 2 * g * (CROC.top - z) + g * CROC.turn) return;
    const left = Math.sqrt(Math.max(0, speed * speed - 2 * g * (CROC.track[2] - z))) * CROC.keep;
    let length = 0;
    let last: [number, number, number] = [x, y, z];
    for (let i = 1; i <= 10; i++) {
      const p = rideAt([x, y, z], i / 10);
      length += Math.hypot(p[0] - last[0], p[1] - last[1], p[2] - last[2]);
      last = p;
    }
    this.ride = { from: [x, y, z], t: 0, span: length / Math.max(CROC.slowest, (speed + left) / 2), speed: left };
  }

  // Moves the ball on along the ride by dt seconds, and sets it onto the red track running down the
  // board at the ride's end.
  private rideOn(dt: number): void {
    const ride = this.ride!;
    ride.t += dt;
    const share = Math.min(1, ride.t / ride.span);
    this.ball.place(...rideAt(ride.from, share));
    if (share < 1) return;
    this.ride = null;
    this.ball.push(0, ride.speed);
  }

  // the sensors the ball passes: the IR lanes, which publish no event yet, and the virtual spinner
  private sensors(x: number, y: number, z: number): void {
    const enter = (id: string, inside: boolean) => {
      if (!inside) {
        this.near.delete(id);
        return false;
      }
      if (this.near.has(id)) return false;
      this.near.add(id);
      return true;
    };
    for (const lane of this.lanes) if (enter(lane.id, Math.hypot(x - lane.point[0], y - lane.point[1]) < LANE_REACH)) this.out.lit(lane.id);
    if (enter("spinner", Math.hypot(x - SPINNER[0], y - SPINNER[1]) < SPIN.reach && z < SPIN.below)) {
      this.out.lit("spinner");
      // the ball pushes the flap at its speed, up the board one way and down it the other
      this.flapRate = (this.ball.v.length() / SPIN.arm) * (this.ball.v.y > 0 ? 1 : -1);
      const turns = Math.max(1, Math.round(this.ball.v.length() / SPIN.mmSPerTurn));
      if (this.virtualMode) this.out.virtual("spinner", turns);
    }
  }
}
