// The steel ball of virtual play, rolling on the machine as the trailer's ball does. This is the
// trailer's ball model of assets/videos/trailer/blender/physics.py in TypeScript, on the surfaces that
// file solved its game on, physics-surfaces.json.gz: the ball is its center, kept a radius off every
// surface near it, which a bounding volume tree of three-mesh-bvh finds. Gravity pulls it down the
// board tilted 4°, it rolls with 5/7 of the slope's pull, rolling resistance slows it, friction at a
// wall takes speed off it along the wall, the bumpers kick it and the flippers turn
// about their pivots and push it with their speed. A step is one millisecond, one pass of the
// firmware's main loop, or a shorter span of the ball's time where the ball runs slower than the clock.
//
// Positions are millimeters in the board's frame of the trailer: x across, y up the board, z off the
// board. A point of the drawing (x, y) lies at (x, -y) there.
import * as THREE from "three";
import { MeshBVH, SAH } from "three-mesh-bvh";
import { FLIPPER_PIVOTS } from "./flippers";

export const R = 4.5; // mm, the ball's radius: a 9 mm steel ball, parts/ball.svg
const TILT_DEG = 4; // the playfield's tilt toward the flippers, scene.py: TILT_DEG
const G = 9810; // mm/s², gravity
const ROLL = 5 / 7; // a rolling ball takes 5/7 of the slope's pull
// Rolling resistance slows a rolling ball on a floor by share of the floor's pressure, about 100 mm/s² on
// the playfield, an estimate for a steel ball on the kit's wood. It stays well under the pull down an
// inlane, where the board falls at about a third of its tilt. Below fade mm/s it falls with the speed,
// so a ball balanced on a post rolls off it.
const RESIST = { share: 0.01, fade: 50 };
export const DT = 0.001; // s, one step
const E = { rubber: 0.8, hard: 0.35, floor: 0.15, guide: 0.2, flipper: 0.4 }; // restitution of a slow hit
const SOFTEN = 3000; // mm/s: a rubber returns 1 / (1 + speed / SOFTEN) of its restitution, less the harder it is hit
// The share of a hit's push that friction at the wall takes off the ball's speed along it. A rubber grips,
// wood slips and the kit's smooth plastic slips more. All three are estimates.
const GRIP = { rubber: 0.5, hard: 0.2, plastic: 0.1 };
// The green track's walls are rough. A ball pressed against them in a curve scrubs: the wall takes up to
// share of its push off the ball's speed along it, nothing below from mm/s and all of share from twice
// that. It slows a fast ball and leaves a slow one to roll over the track's level crest. An estimate.
const SCRUB = { part: "ramp-orbit-left-wall", share: 0.2, from: 300 };
const STICK = 2 / 7; // friction slows a ball along a wall by at most this share, where it starts rolling on it
const FLOOR_NZ = 0.35; // a surface whose normal leans up more than this is a floor, a slope up to 70°
const SETTLE = 30; // mm/s: a ball meeting a floor slower than this stays on it
const SLIDE = 120; // mm/s: a ball meeting any surface slower than this slides along it
// A ball rolling faster than from mm/s over a bend in the floor of more than min and up to max keeps
// the speed it had along the floor it left.
const BEND = { min: Math.cos((0.5 * Math.PI) / 180), max: Math.cos((35 * Math.PI) / 180), from: 150 };
const HIT = 50; // mm/s: a contact faster than this is a hit
const NEAREST_PASSES = 4; // the surfaces are pushed off this often a step, for corners
const SEPARATE = 1e-4; // mm: a surface this close to a radius away has let go of the ball
const BUMPER = { kick: 700, ready: 0.03, reach: 16.2, below: 12 }; // mm/s, s, mm from the axis, mm over the board
// A bumper's coil kicks a little harder or softer each time and a few degrees off the line through
// its axis, as the ring tips on its plunger. A ball the scoop throws into a bumper and the bumper
// throws back into the scoop would otherwise run the same path for ever. Shares of the kick and
// degrees either way, by eye.
const BUMPER_SPREAD = { kick: 0.15, turn: 10 };
// the bumpers' axes in the drawing, mm, as the trailer's physics.py: BUMPER
export const BUMPERS: [number, number][] = [
  [69.634, 55.664],
  [104.979, 74.788],
  [71.218, 95.647],
];
// the flippers: their pivots in flippers.ts, and how fast and how far each turns up, physics.py: FLIPPER
export { FLIPPER_PIVOTS };
const FLIP = { up: 0.028, down: 0.08, angle: (64 * Math.PI) / 180, top: 8 }; // s, s, rad, mm high

export type Side = "left" | "right";

// A face of the machine as the snapshot holds it: the part it belongs to and its corners in the
// trailer's units, 10 mm, in the frame of machine-tilt.
export type SnapshotFace = [string, [number, number, number][]];
const BU = 10; // mm to a Blender unit of the snapshot

// Faces the snapshot lacks, as corners in the drawing's mm: x, y and the height over the board. The
// shooter lane's floor rises from the plunger to 21.9 mm under its top end, where the kit's lane stands
// on wood, and the snapshot leaves the space under it open: a ball coming down the bell's side would
// roll in and wedge. Beside it, between the bell and the cabinet's right wall, the snapshot leaves a
// pocket that holds a ball at the lane's top end; a guide from the cabinet's wall over the post at the
// rubber's top leads the ball past the post onto the playfield, as the kit's corner block does. The guide
// reaches down to the rubber, since the gap between them is narrower than the ball. Under the guide,
// the playfield's cut for the shooter lane runs on up to it; a floor sloping off the cabinet's wall
// fills the cut, so a ball that falls in from the launch ramp rolls out. Above the
// top bell, the U lane's fence leaves the bell a gap narrower than the ball, in which the ball would
// wedge; a guide along the bell's top, closing on the fence beyond it, keeps it out. The
// blue ramp climbs into its crest at 25° and runs on almost level, its walls
// 6 mm over its floor, so a flipper's shot leaves the floor there and flies out of the machine; a lid
// 11.5 mm over the floor's top face, 2.5 mm over the ball, keeps it on the ramp as the kit's hoops do. The
// left orbit's outer wall stands 4.5 mm over its floor along the cabinet's left side, where a fast ball
// rides over it into the slot beside the cabinet; a rim RIM_RISE over the wall's top keeps it in.
// The clear arch ends 2.4 mm off the cabinet's left wall, an edge across the lane from the spinner up the
// left side; a guide from the wall onto the arch leads the ball along it. Below, the left guide's tip
// stands 4.5 mm off the same wall, where a ball coming down would wedge; a guide from the wall to the
// tip closes the gap. At the top, the arch meets the cabinet's top wall at 36° on the left and leaves
// it at 23° on the right, behind a step where the wall moved out; each corner throws a ball across the
// U lane. A guide on each bends the ball round on an arc, 46 mm on the left and 69 mm on the right.
// The spinner's side plates stand inside the left lane, 2.6 mm off its left wall and 6 mm off the green
// track's wall, and their lower ends caught every ball off the lane's middle square on. The ball leaves
// them out of what it meets and runs between the lane's walls there. Below the spinner, the green
// track's left wall ends in a face 5 mm wide, square to a shot up the left lane; a nose on it parts the
// shots into the lane and onto the track. Under the red track, the right inlane's rail ends up the board
// in a face 3.7 mm wide, square to the board's fall, on which a ball coming down came to rest; a nose
// on it rolls the ball off to one side.
const IGNORED = ["deco-spinner-side"];
const RIM_RISE = 9; // mm
// the outer face of the left orbit's wall at its top, x, y and height, read off the snapshot
const ORBIT_LEFT_RIM: [number, number, number][] = [
  [32.4, 10, 30.9], [20.4, 20, 31.1], [13.0, 30, 31.1], [9.1, 40, 31.0], [6.9, 50, 30.5], [5.6, 60, 29.4],
  [5.4, 70, 28.3], [6.1, 80, 26.9], [8.0, 90, 25.0], [10.2, 100, 23.3], [13.5, 110, 21.2], [16.9, 120, 18.7],
];
const rim = (name: string, line: [number, number, number][]) =>
  line.slice(1).map(([x1, y1, z1], i) => {
    const [x0, y0, z0] = line[i];
    return { name, corners: [[x0, y0, z0 - 1], [x1, y1, z1 - 1], [x1, y1, z1 + RIM_RISE], [x0, y0, z0 + RIM_RISE]] as [number, number, number][] };
  });
const GUIDE_HIGH = 14; // mm, how high a closing guide stands over the board
// the faces of a guide standing on the board along a line of drawing points
const wall = (name: string, line: [number, number][]) =>
  line.slice(1).map(([x1, y1], i) => {
    const [x0, y0] = line[i];
    return { name, corners: [[x0, y0, 0], [x1, y1, 0], [x1, y1, GUIDE_HIGH], [x0, y0, GUIDE_HIGH]] as [number, number, number][] };
  });
const CLOSURES: { name: string; corners: [number, number, number][] }[] = [
  ...rim("guide-rim-orbit-left", ORBIT_LEFT_RIM),
  { name: "guide-bell-corner", corners: [[230, 105, 0], [206, 121, 0], [206, 121, 14], [230, 105, 14]] },
  { name: "guide-bell-corner", corners: [[206, 121, 0], [208, 127.5, 0], [208, 127.5, 14], [206, 121, 14]] },
  { name: "guide-pocket-floor", corners: [[230, 105, 10], [216, 114.3, 0], [216, 136.4, 0], [230, 136.4, 10]] },
  ...wall("guide-arch-left", [[0, 92], [1.6, 76], [4.43, 60.85]]),
  ...wall("guide-arch-top", [[42.9, 6.32], [46.95, 3.68], [51.25, 1.49], [55.76, -0.24], [60.43, -1.49], [65.21, -2.25], [70.03, -2.5]]),
  ...wall("guide-arch-top", [[142.49, -2.5], [147.09, -2.35], [151.67, -1.88], [156.21, -1.12], [160.68, -0.05], [165.08, 1.31], [169.37, 2.97]]),
  ...wall("guide-green-nose", [[52.6, 198.3], [58.5, 204.3], [57.2, 196.0]]),
  ...wall("guide-rail-nose", [[196.6, 292.6], [198.9, 289.6], [201.2, 292.6]]),
  { name: "guide-tip-left", corners: [[0, 100, 0], [4.6, 109.3, 0], [4.6, 109.3, 14], [0, 100, 14]] },
  { name: "guide-bell-top", corners: [[74, 17, 0], [106, 17, 0], [106, 17, 14], [74, 17, 14]] },
  { name: "guide-bell-top", corners: [[106, 17, 0], [118, 11, 0], [118, 11, 14], [106, 17, 14]] },
  { name: "shooter-floor-end", corners: [[218.8, 136.4, 0], [230.0, 136.4, 0], [230.0, 136.4, 21.9], [218.8, 136.4, 21.9]] },
  { name: "guide-lid-ramp-blue", corners: [[126, 95, 37], [153, 95, 37], [153, 80, 42], [126, 80, 42]] },
  { name: "guide-lid-ramp-blue", corners: [[100, 80, 42], [153, 80, 42], [153, 25, 45.5], [100, 25, 45.5]] },
];

// The U lane's fence stands 8 mm from the cabinet's top wall along the top of the drawing, which the
// 9 mm ball cannot pass, while the kit's ball runs the lane round. The top wall's faces move up the
// board by TOP_WALL_SHIFT, out of the machine, so the lane is that much wider; moving the fence instead
// would close the gap between the fence and the top bell.
const TOP_WALL_SHIFT = 2.5; // mm
const TOP_WALL_REACH = 2; // mm: the cabinet's points less far down the drawing than this belong to the top wall
// At the right top lane the fence passes the rubber on the top post of top lane guide 3 at the ball's
// width, where the ball wedges. The fence's faces right of FENCE_END.from move out along the fence's
// normal there, growing to FENCE_END.shift at FENCE_END.full, which leaves the lane's entry that much wider.
const FENCE_END = { from: 160, full: 170, shift: 1.5, normal: [0.75, -0.66] }; // mm across, mm across, mm, drawing x and y
const widen = (name: string, [x, y, z]: [number, number, number]): [number, number, number] => {
  const part = partName(name);
  if (part.startsWith("cabinet-wall") && -y * BU < TOP_WALL_REACH) return [x, y + TOP_WALL_SHIFT / BU, z];
  if (part === "fence") {
    const share = Math.min(1, Math.max(0, (x * BU - FENCE_END.from) / (FENCE_END.full - FENCE_END.from)));
    const [nx, ny] = FENCE_END.normal;
    return [x + (share * FENCE_END.shift * nx) / BU, y - (share * FENCE_END.shift * ny) / BU, z];
  }
  return [x, y, z];
};

// The surfaces the ball meets: their tree and the part each triangle belongs to.
export interface Surfaces {
  bvh: MeshBVH;
  owner: Int32Array; // for each vertex, the part's index in names
  names: string[];
  positions: Float32Array;
  index: ArrayLike<number>;
}

// Splits a planar face into triangles by its corners' indices. A face may be concave, as a floor
// around the hole the red track drops its ball through, so it is cut by ear clipping in the plane
// that faces it most, as Blender's own triangulation does for the trailer.
function triangulate(cs: [number, number, number][]): number[][] {
  if (cs.length === 3) return [[0, 1, 2]];
  const n = [0, 0, 0];
  cs.forEach((a, i) => {
    const b = cs[(i + 1) % cs.length];
    n[0] += (a[1] - b[1]) * (a[2] + b[2]);
    n[1] += (a[2] - b[2]) * (a[0] + b[0]);
    n[2] += (a[0] - b[0]) * (a[1] + b[1]);
  });
  const drop = n.map(Math.abs).indexOf(Math.max(...n.map(Math.abs)));
  const [u, v] = [0, 1, 2].filter((a) => a !== drop);
  const flat = cs.map((c) => new THREE.Vector2(c[u], c[v]));
  return THREE.ShapeUtils.triangulateShape(flat, []);
}

// Builds the surfaces from the faces of the snapshot.
export function buildSurfaces(snapshot: SnapshotFace[]): Surfaces {
  const faces: SnapshotFace[] = [
    ...snapshot.filter(([name]) => !IGNORED.includes(partName(name))),
    ...CLOSURES.map(({ name, corners }): SnapshotFace => [name, corners.map(([x, y, z]) => [x / BU, -y / BU, z / BU])]),
  ];
  const names: string[] = [];
  const nameIndex = new Map<string, number>();
  const cuts = faces.map(([, cs]) => (cs.length < 3 ? [] : triangulate(cs)));
  let triangles = 0;
  for (const cut of cuts) triangles += cut.length;
  const positions = new Float32Array(triangles * 9);
  const owner = new Int32Array(triangles * 3);
  let k = 0;
  faces.forEach(([name, cs], f) => {
    let n = nameIndex.get(name);
    if (n === undefined) nameIndex.set(name, (n = names.push(name) - 1));
    for (const t of cuts[f])
      for (const c of t.map((i) => widen(name, cs[i]))) {
        positions.set([c[0] * BU, c[1] * BU, c[2] * BU], k * 3);
        owner[k++] = n;
      }
  });
  const geometry = new THREE.BufferGeometry();
  geometry.setAttribute("position", new THREE.BufferAttribute(positions, 3));
  geometry.setIndex(new THREE.BufferAttribute(Uint32Array.from({ length: k }, (_, i) => i), 1));
  const bvh = new MeshBVH(geometry, { strategy: SAH });
  return { bvh, owner, names, positions, index: geometry.index!.array };
}

// The part a name of the snapshot belongs to, without the number Blender adds to a copy.
const partName = (name: string) => name.replace(/\.\d+$/, "");

// Gets a wall's restitution for a hit at speed mm/s across it.
function restitution(name: string, speed: number): number {
  if (name.startsWith("guide-")) return E.guide;
  return name.includes("rubber") ? E.rubber / (1 + speed / SOFTEN) : E.hard;
}

const grip = (name: string) => (name.includes("rubber") ? GRIP.rubber : name.includes("plastic") ? GRIP.plastic : GRIP.hard);

// A flipper: the convex outline of its bat in the board's plane, turning about its pivot.
export class Flipper {
  readonly pivot: THREE.Vector2;
  readonly outline: THREE.Vector2[];
  readonly length: number;
  readonly turn: number; // +1 for the left flipper, which turns counterclockwise up the board
  up = 0; // how far up it stands, 0 at rest to 1 at the stop
  rate = 0; // rad/s it turns at
  pressed = false;

  // outline: the bat's outline in the drawing, mm
  constructor(side: Side, outline: [number, number][]) {
    const [px, py] = FLIPPER_PIVOTS[side];
    this.pivot = new THREE.Vector2(px, -py);
    this.turn = side === "left" ? 1 : -1;
    this.outline = hull(outline.map(([x, y]) => new THREE.Vector2(x, -y)));
    this.length = Math.max(...this.outline.map((q) => q.distanceTo(this.pivot)));
  }

  get angle(): number {
    return this.up * FLIP.angle * this.turn;
  }

  // Moves the flipper on by dt seconds: up while its key is held, down after.
  step(dt = DT): void {
    const before = this.angle;
    this.up = this.pressed ? Math.min(1, this.up + dt / FLIP.up) : Math.max(0, this.up - dt / FLIP.down);
    this.rate = (this.angle - before) / dt;
  }

  // Gets the point of the turned outline nearest p, and whether p lies inside it.
  nearest(p: THREE.Vector2): { q: THREE.Vector2; inside: boolean } {
    const pts = this.outline.map((o) => o.clone().sub(this.pivot).rotateAround(new THREE.Vector2(), this.angle).add(this.pivot));
    let best: THREE.Vector2 | null = null;
    let inside = true;
    for (let i = 0; i < pts.length; ++i) {
      const a = pts[i];
      const b = pts[(i + 1) % pts.length];
      const ab = b.clone().sub(a);
      const t = Math.max(0, Math.min(1, p.clone().sub(a).dot(ab) / Math.max(ab.lengthSq(), 1e-12)));
      const q = a.clone().addScaledVector(ab, t);
      if (!best || p.distanceTo(q) < p.distanceTo(best)) best = q;
      if (ab.x * (p.y - a.y) - ab.y * (p.x - a.x) < 0) inside = false;
    }
    return { q: best!, inside };
  }
}

// Gets the convex hull of points, counterclockwise.
function hull(points: THREE.Vector2[]): THREE.Vector2[] {
  const pts = [...new Map(points.map((p) => [`${p.x.toFixed(3)},${p.y.toFixed(3)}`, p])).values()].sort((a, b) => a.x - b.x || a.y - b.y);
  if (pts.length < 3) return pts;
  const cross = (o: THREE.Vector2, a: THREE.Vector2, b: THREE.Vector2) => (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
  const lo: THREE.Vector2[] = [];
  const hi: THREE.Vector2[] = [];
  for (const p of pts) {
    while (lo.length >= 2 && cross(lo[lo.length - 2], lo[lo.length - 1], p) <= 0) lo.pop();
    lo.push(p);
  }
  for (const p of [...pts].reverse()) {
    while (hi.length >= 2 && cross(hi[hi.length - 2], hi[hi.length - 1], p) <= 0) hi.pop();
    hi.push(p);
  }
  return [...lo.slice(0, -1), ...hi.slice(0, -1)];
}

// What the ball met in a step: a part it hit, a bumper it touched and whether its contact fired.
export interface Contact {
  kind: "hit" | "bumper" | "flipper";
  part: string; // the snapshot's part, the bumper's index or the flipper's side
  speed: number; // mm/s the ball met it with
  before?: THREE.Vector3; // the ball's velocity before a hit
}

export class Ball {
  p: THREE.Vector3;
  v: THREE.Vector3;
  floor: THREE.Vector3 | null = null;
  ground = ""; // the part it rolls on
  // drawing point (x, y) mm, z mm over the board
  constructor(x: number, y: number, z: number) {
    this.p = new THREE.Vector3(x, -y, z);
    this.v = new THREE.Vector3();
  }

  // Gets the ball's place in the drawing: x, y down the board, and z over the board, mm.
  get drawing(): [number, number, number] {
    return [this.p.x, -this.p.y, this.p.z];
  }

  // Puts the ball at a drawing point at rest.
  place(x: number, y: number, z: number): void {
    this.p.set(x, -y, z);
    this.v.set(0, 0, 0);
    this.floor = null;
  }

  // Sets the velocity from mm/s in the drawing: x, y down the board, z off it.
  push(vx: number, vy: number, vz = 0): void {
    this.v.set(vx, -vy, vz);
  }

  // Adds mm/s in the drawing to the velocity, as a shove of the cabinet does.
  shove(vx: number, vy: number): void {
    this.v.x += vx;
    this.v.y -= vy;
    this.floor = null;
  }
}

// The machine the ball rolls on: its surfaces, its flippers, and the bumpers' contacts, which kick
// the ball only where armed() says the host has armed them.
export class Table {
  readonly gravity: THREE.Vector3;
  readonly flippers: Record<Side, Flipper>;
  private cool = new Map<string, number>(); // the time each kicker may kick again
  t = 0; // s since the table was made
  // gets a number from 0 up to 1 for the kickers' spread, Math.random unless a test needs a fixed run
  random: () => number = Math.random;

  constructor(
    readonly surfaces: Surfaces,
    flipperOutlines: Record<Side, [number, number][]>,
  ) {
    const a = (TILT_DEG * Math.PI) / 180;
    // the board tips toward the flippers, down the board's y
    this.gravity = new THREE.Vector3(0, -G * Math.sin(a), -G * Math.cos(a));
    this.flippers = { left: new Flipper("left", flipperOutlines.left), right: new Flipper("right", flipperOutlines.right) };
  }

  // Moves the flippers and the ball on by dt seconds, a step at most. Gets what the ball met.
  step(ball: Ball | null, armed: boolean, dt = DT): Contact[] {
    this.t += dt;
    this.flippers.left.step(dt);
    this.flippers.right.step(dt);
    if (!ball) return [];
    const met: Contact[] = [];
    this.move(ball, met, dt);
    this.bumpers(ball, armed, met);
    this.flip(ball, met);
    return met;
  }

  // gravity, rolling on the floor under it, the surfaces it meets: physics.py's _step
  private move(ball: Ball, met: Contact[], dt: number): void {
    const a = this.gravity.clone();
    if (ball.floor) {
      const an = ball.floor.clone().multiplyScalar(a.dot(ball.floor));
      a.sub(an).multiplyScalar(ROLL).add(an);
    }
    ball.v.addScaledVector(a, dt);
    if (ball.floor) {
      // rolling resistance, which stops a ball that rolls slower than it takes in a step
      const along = ball.v.clone().addScaledVector(ball.floor, -ball.v.dot(ball.floor));
      const speed = along.length();
      const slow = RESIST.share * -this.gravity.dot(ball.floor) * Math.min(1, speed / RESIST.fade) * dt;
      if (speed > 0) ball.v.addScaledVector(along, -Math.min(speed, slow) / speed);
    }
    ball.p.addScaledVector(ball.v, dt);
    const rolled = ball.floor;
    ball.floor = null;
    const { bvh, owner, names, index } = this.surfaces;
    const hit = { point: new THREE.Vector3(), distance: 0, faceIndex: 0 };
    for (let i = 0; i < NEAREST_PASSES; ++i) {
      // a surface the ball already rests a radius off moves it no further
      if (!bvh.closestPointToPoint(ball.p, hit, 0, R) || hit.distance > R - SEPARATE) break;
      const n = ball.p.clone().sub(hit.point);
      const len = n.length();
      if (len > 1e-9) n.divideScalar(len);
      else n.copy(this.faceNormal(hit.faceIndex));
      ball.p.copy(hit.point).addScaledVector(n, R);
      const vn = ball.v.dot(n);
      const name = names[owner[index[hit.faceIndex * 3]]];
      if (n.z > FLOOR_NZ) {
        ball.floor = n;
        ball.ground = name;
      }
      if (vn < 0) {
        const floor = n.z > FLOOR_NZ;
        let e = floor ? E.floor : restitution(partName(name), -vn);
        if ((floor && vn > -SETTLE) || vn > -SLIDE) e = 0;
        const before = ball.v.clone();
        ball.v.addScaledVector(n, -(1 + e) * vn);
        if (!floor && vn < -SLIDE) {
          // friction at the wall slows the ball along it in a hit; a ball rolling along a wall keeps its speed
          const along = ball.v.clone().addScaledVector(n, -ball.v.dot(n));
          const speed = along.length();
          if (speed > 0) ball.v.addScaledVector(along, -Math.min(STICK * speed, grip(name) * (1 + e) * -vn) / speed);
        } else if (!floor && partName(name) === SCRUB.part) {
          const along = ball.v.clone().addScaledVector(n, -ball.v.dot(n));
          const speed = along.length();
          const share = SCRUB.share * Math.min(1, Math.max(0, speed / SCRUB.from - 1));
          if (speed > 0) ball.v.addScaledVector(along, -Math.min(STICK * speed, share * -vn) / speed);
        }
        // over a bend of a floor it rolls on, as over the kit's rounded ramp entries, the ball turns
        // onto the new floor at the speed it had along the old one; a slow ball settles in a crease
        const bend = rolled ? rolled.dot(n) : 1;
        if (floor && rolled && bend < BEND.min && bend > BEND.max && ball.v.lengthSq() > 0) {
          const speed = before.clone().addScaledVector(rolled, -before.dot(rolled)).length();
          if (speed > BEND.from) ball.v.setLength(speed);
        }
        if (vn < -HIT) met.push({ kind: "hit", part: partName(name), speed: -vn, before });
      }
    }
  }

  private faceNormal(face: number): THREE.Vector3 {
    const { positions, index } = this.surfaces;
    const v = (k: number) => new THREE.Vector3().fromArray(positions, index[face * 3 + k] * 3);
    const [a, b, c] = [v(0), v(1), v(2)];
    return b.sub(a).cross(c.sub(a)).normalize();
  }

  // the bumpers' skirts: a ball inside a skirt closes its contact, and an armed coil kicks it out
  private bumpers(ball: Ball, armed: boolean, met: Contact[]): void {
    BUMPERS.forEach(([bx, by], i) => {
      const d = new THREE.Vector2(ball.p.x - bx, ball.p.y + by);
      const key = `bumper-${i}`;
      if (d.length() >= BUMPER.reach || ball.p.z >= BUMPER.below || this.t < (this.cool.get(key) ?? 0)) return;
      this.cool.set(key, this.t + BUMPER.ready);
      met.push({ kind: "bumper", part: String(i), speed: ball.v.length() });
      if (!armed) return;
      const n = new THREE.Vector3(d.x, d.y, 0).normalize();
      const vt = ball.v.clone().addScaledVector(n, -ball.v.dot(n));
      const turn = ((2 * this.random() - 1) * BUMPER_SPREAD.turn * Math.PI) / 180;
      n.applyAxisAngle(new THREE.Vector3(0, 0, 1), turn);
      const kick = BUMPER.kick * (1 + (2 * this.random() - 1) * BUMPER_SPREAD.kick);
      ball.v.copy(vt.multiplyScalar(0.4).addScaledVector(n, kick));
    });
  }

  // the flippers: physics.py's flipper part of _step
  private flip(ball: Ball, met: Contact[]): void {
    if (ball.p.z >= FLIP.top + R) return;
    const p2 = new THREE.Vector2(ball.p.x, ball.p.y);
    for (const side of ["left", "right"] as const) {
      const fl = this.flippers[side];
      if (p2.distanceTo(fl.pivot) > fl.length + R + 5) continue;
      const { q, inside } = fl.nearest(p2);
      const d2 = p2.clone().sub(q);
      if (!inside && d2.length() >= R) continue;
      let n2 = d2.length() > 1e-9 ? d2.clone().normalize() : p2.clone().sub(fl.pivot).normalize();
      if (inside) n2 = n2.negate();
      const at = q.clone().addScaledVector(n2, R);
      ball.p.x = at.x;
      ball.p.y = at.y;
      const w = fl.rate;
      const r = q.clone().sub(fl.pivot);
      const vs = new THREE.Vector3(-w * r.y, w * r.x, 0);
      const n = new THREE.Vector3(n2.x, n2.y, 0);
      const vrel = ball.v.clone().sub(vs).dot(n);
      if (vrel < 0) {
        // a slow hit slides along the bat as along a wall, so a ball rolling out of an inlane onto the
        // bat's round end does not hop off it
        const e = vrel > -SLIDE ? 0 : E.flipper;
        ball.v.addScaledVector(n, -(1 + e) * vrel);
        if (vrel < -HIT || Math.abs(w) > 1) met.push({ kind: "flipper", part: side, speed: -vrel });
      }
    }
  }
}
