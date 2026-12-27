// The ball of the Simulate tab: virtual play of src/sim/play.ts on the machine. Switched on, a ball lies
// on the plunger, and the keys work the flippers, the plunger and a shove of the cabinet. While the
// machine runs, the ball rolls a millisecond before every pass of the main loop, feeds the module the
// events it set off, and the run that records samples it. The flippers and the plunger are the kit's
// hand levers, so with the machine off the ball rolls on a clock of the browser's frames, its sensors
// feed nothing and the bumpers stay still, while the sea lion still turns on its rod. The kit's
// noises of noises.ts follow the ball. The views follow the ball and the flippers each frame
// through `shown`. A run that plays back takes its events from the run, so the ball leaves the machine
// for it, and the views show the ball the run's track holds, or none for a run without one, whose
// bats follow its flipper buttons.
import { computed, effect, signal } from "@preact/signals";
import flipperSvg from "../../../../../../../assets/playfield/parts/flipper.svg?raw";
import { partOfContact, placeHitTargets } from "../../../../model/config";
import { sources } from "../../../../sources";
import { FLIPPER_PIVOTS } from "../../../../sim/flippers";
import { COIL_PARTS } from "../../../../sim/host";
import { machineNoises } from "../../../../sim/noises";
import type { Side } from "../../../../sim/physics";
import type { PlayModule, PlayTarget, VirtualPlay } from "../../../../sim/play";
import type { Placement } from "../../../../model/playfield";
import type { Model } from "../../../../state";
import type { Moving, Turn } from "../../../View3D";
import { flippersAt } from "../../../../sim/run";
import { FLASH_MS, flashed, machine, noteBall, noteVirtual, passHooks, position, pulled, replay, rotor, trackPlace, type SimulateModule } from "./simulate-state";

export type BallPower = "off" | "loading" | "on" | "missing";

// the keys of the player's hands, by KeyboardEvent.code
export const KEYS: Record<"left" | "right" | "launch" | "nudge", string[]> = {
  left: ["ShiftLeft", "KeyZ", "ArrowLeft"],
  right: ["ShiftRight", "Slash", "ArrowRight"],
  launch: ["Space", "Enter", "ArrowDown"],
  nudge: ["KeyN"],
};
// the flippers' parts in the drawing, the right one mirrored
const FLIPPER_PARTS: Record<Side, string> = { left: "flipper-left-bat", right: "flipper-right-bat" };
// the sensors the ball lights as it passes, which publish no driver event yet
const LANE_PREFIX = "ir-";

export const ball = signal<BallPower>("off");
// whether the virtual mode scores what the machine cannot, such as the spinner's turns
export const virtualMode = signal(false);
// the ball and the flippers as the last pass left them
export const moving = signal<Moving>({ ball: null, turned: [] });
// how far the plunger is pulled, 0 to 1
export const plungerPull = signal(0);
// the ball's pace as a share of the full pace
export const BALL_TEMPOS = [0.3, 0.5, 0.7, 1] as const;
// the full pace as a share of real time, at which the ball feels like the machine's
const FULL_PACE = 0.75;
export const ballTempo = signal(1);
// the balls put back on the plunger after a gap of the surfaces
export const lostBalls = signal(0);

// the machine's surfaces and flippers, built once, the first time the ball goes on
let play: VirtualPlay | null = null;
let building: Promise<VirtualPlay | null> | null = null;

// the machine without power: a clock in ms, no contact armed and a feed that takes nothing
const hands = { now: 0 };
const unpowered = {
  nowMs: () => hands.now,
  contactsArmed: () => false,
  feedEvent: () => true,
} as unknown as PlayModule;
// the most a frame of the browser rolls the ball without power, as the machine's clock takes a frame
const MAX_FRAME_MS = 100;
let frame = 0;
let frameAt: number | null = null;

// Gets what the ball rolls on: the module of the machine that runs, or the machine without power.
const driver = (): PlayModule => machine.value ?? unpowered;

// Rolls the ball before a pass of the machine that runs, and samples it into the run that records.
function beforePass(m: SimulateModule): void {
  play!.pass(m);
  const [x, y, z] = play!.ball.drawing;
  const flippers = play!.table.flippers;
  noteBall({ x, y, z, left: -flippers.left.angle, right: -flippers.right.angle });
}

// Rolls the ball ms without power, and hands the views where it is. Does nothing while a machine runs.
export function rollUnpowered(ms: number): void {
  if (!play || ball.value !== "on" || machine.value) return;
  for (let i = 0; i < ms; ++i) {
    play.pass(unpowered);
    ++hands.now;
  }
  showBall();
}

// the browser's frames, which roll the ball while no machine runs
function onFrame(t: number): void {
  frame = requestAnimationFrame(onFrame);
  const ms = frameAt === null ? 0 : Math.min(MAX_FRAME_MS, Math.round(t - frameAt));
  frameAt = frameAt === null ? t : frameAt + ms;
  rollUnpowered(ms);
}

// The ball rolls before the passes of the machine that runs, and leaves for a run that plays back.
effect(() => {
  const m = machine.value;
  const on = ball.value === "on";
  if (replay.value && on) {
    ballOff();
    return;
  }
  passHooks.before = m && on ? beforePass : null;
});

// three.js and the ball's physics load with the first ball, so the app starts without them
async function build(model: Model): Promise<VirtualPlay | null> {
  if (!sources.physicsSurfaces) return null;
  const { SPINNER_POINTS, VirtualPlay, flipperOutline, readSnapshot } = await import("../../../../sim/play");
  const bytes = new Uint8Array(await (await fetch(sources.physicsSurfaces)).arrayBuffer());
  const faces = await readSnapshot(bytes);
  const outline = (side: Side) => {
    const item = model.pf.items.get(FLIPPER_PARTS[side]) as Placement | undefined;
    return flipperOutline(flipperSvg, item?.point ?? [FLIPPER_PIVOTS[side][0], FLIPPER_PIVOTS[side][1]], side === "right");
  };
  const lanes = [...model.pf.items.values()]
    .filter((i): i is Placement => i.kind === "placement" && i.id.startsWith(LANE_PREFIX))
    .map((i) => ({ id: i.id, point: i.point as [number, number] }));
  // the hit targets of the machine config on the parts of the drawing their shots name
  const targets = placeHitTargets(model.hw.config).targets.flatMap((t): PlayTarget[] => {
    const part = partOfContact(model.hw.config, t.pin - 1);
    const item = part ? model.pf.items.get(part) : undefined;
    return item?.kind === "placement" ? [{ id: item.id, point: item.point as [number, number], source: t.pin - 1 }] : [];
  });
  return new VirtualPlay(faces, { left: outline("left"), right: outline("right") }, lanes, {
    coil: (coil, pullMs) => {
      const m = machine.value;
      const part = COIL_PARTS[coil];
      if (m && part) pulled.value = new Map(pulled.value).set(part, m.nowMs() + pullMs);
    },
    lit: (part) => {
      const m = machine.value;
      if (m) flashed.value = new Map(flashed.value).set(part, m.nowMs() + FLASH_MS);
    },
    virtual: (feature, turns) => noteVirtual(feature, turns * SPINNER_POINTS),
    lost: () => ++lostBalls.value,
    noise: (noise, speed) => machineNoises.play(noise, speed),
  }, targets);
}

// Puts a ball on the plunger, which rolls with the machine on and off.
export async function ballOn(model: Model): Promise<void> {
  if (ball.value === "on" || ball.value === "loading" || replay.value) return;
  ball.value = "loading";
  building ??= build(model).catch(() => null);
  play = await building;
  if (!play) {
    building = null;
    ball.value = "missing";
    return;
  }
  if (ball.value !== "loading" || replay.value) return;
  play.reset();
  play.virtualMode = virtualMode.value;
  play.tempo = ballTempo.value * FULL_PACE;
  lostBalls.value = 0;
  ball.value = "on";
  frameAt = null;
  if (typeof requestAnimationFrame === "function") frame = requestAnimationFrame(onFrame);
  showBall();
}

// Takes the ball off the machine.
export function ballOff(): void {
  if (passHooks.before) noteBall(null);
  passHooks.before = null;
  if (typeof cancelAnimationFrame === "function") cancelAnimationFrame(frame);
  ball.value = "off";
  plungerPull.value = 0;
  moving.value = { ball: null, turned: flipperTurns(() => 0) };
  machineNoises.roll(0);
}

export function setBallTempo(tempo: number): void {
  ballTempo.value = tempo;
  if (play) play.tempo = tempo * FULL_PACE;
}

export function setVirtualMode(on: boolean): void {
  virtualMode.value = on;
  if (play) play.virtualMode = on;
}

// The flippers' turns in the drawing, each its angle in radians.
function flipperTurns(radians: (side: Side) => number): Turn[] {
  return (["left", "right"] as Side[]).map((side) => ({ id: FLIPPER_PARTS[side], pivot: [FLIPPER_PIVOTS[side][0], FLIPPER_PIVOTS[side][1]], radians: radians(side) }));
}

// Hands the views where the ball and the flippers are after a run of passes.
export function showBall(): void {
  if (!play || ball.value !== "on") return;
  // the drawing's y runs down the board, so a turn up the board turns the other way there
  const flippers = play.table.flippers;
  moving.value = { ball: play.ball.drawing, turned: flipperTurns((side) => -flippers[side].angle), spinner: play.spinner };
  plungerPull.value = play.pull(driver());
  machineNoises.roll(play.rolling);
  // The sea lion turns on its rod without power. A machine that runs shows it as its sensor reports it.
  if (!machine.value) rotor.value = play.seaLion;
}

// Gets the hand a key works, or null for a key virtual play leaves alone.
export function keyHand(code: string): keyof typeof KEYS | null {
  for (const [hand, codes] of Object.entries(KEYS)) if (codes.includes(code)) return hand as keyof typeof KEYS;
  return null;
}

// Works a hand: a flipper or the plunger while held, a shove as it goes down, with the machine on or
// off. A flipper's key also presses its flipper button, which the machine that runs takes for its
// screens and its game. Gets false where the key works nothing.
export function hand(which: keyof typeof KEYS, down: boolean): boolean {
  const m = driver();
  const flipper = which === "left" || which === "right";
  // a run that plays back brings its own presses
  const powered = replay.value ? null : machine.value;
  if (flipper && powered) powered.flipper(which === "left" ? 0 : 1, down);
  if (!play || ball.value !== "on") return flipper && powered !== null;
  if (which === "left" || which === "right") play.flipper(which, down);
  else if (which === "launch") play.plunger(m, down);
  else if (down) play.nudge();
  return true;
}

// what the views show: the ball of virtual play, or while a run plays back the ball its track holds,
// and for a run without a track no ball and the bats its flipper buttons raise
export const shown = computed<Moving>(() => {
  const r = replay.value;
  if (!r) return moving.value;
  const place = trackPlace.value;
  if (place) return { ball: [place.x, place.y, place.z], turned: flipperTurns((side) => place[side]) };
  const bats = flippersAt(r.run, position.value);
  return { ball: null, turned: flipperTurns((side) => bats[side]) };
});

// whether the ball is in play, for the controls
export const inPlay = computed(() => ball.value === "on");

// the machine shows the ball after each run of passes; the ball stays on the machine when the instance goes
passHooks.shown = showBall;
passHooks.gone = () => {
  passHooks.before = null;
};
