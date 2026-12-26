// The machine config in the format of /config.yml on the memory card, and the Arcade's map from the
// drawing's parts to the hardware. Together they place every lamp on its chain and every device on its channel.
import { parse } from "yaml";

export const CHAINS = ["A", "B", "C", "D", "E", "F"] as const;
export const SECTIONS = ["playfield_lower", "playfield_middle", "playfield_upper"] as const;
export const STRIP_GROUPS = ["perimeter_left", "perimeter_right", "ceiling"] as const;
export const CHAIN_MAX_LEDS = 160; // the lighting driver's bound: one meter of the strip

// a group of lamps.<group>: its chain and LEDs, and on a strip its hidden stretches and heights
export interface GroupSettings {
  chain: string;
  leds: number;
  gaps: [number, number][];
  heights: [number, number][]; // perimeters only: an LED and its height in mm, between them evenly
}

// a playfield lamp of lamps.<section>.lamps: its name and its LEDs on the section's chain
export interface LampSetting {
  name: string;
  section: string;
  leds: number[];
}

// a named group of lamps.groups: the names of its lamps in the order an effect runs along them
export interface LampGroup {
  name: string;
  lamps: string[];
}

export interface IrChannel {
  channel: number;
  clear_build: number;
  ball_build: number;
  order: number;
  sensor?: string;
  inverted?: boolean;
}

// an entry of hit_targets: the expander's pin a target's contact closes, 11 for E-11, and the event
// a hit raises, bell_hit or target_hit with the target's number
export interface HitTarget {
  pin: number;
  event: string;
}

// the expander's pins of the toggle switch and of the flipper buttons, 0 for one the machine lacks
export interface SwitchPins {
  toggle: number;
  flipperLeft: number;
  flipperRight: number;
}

// switch-pins.h: the pins of the switches where the config names none
export const STOCK_SWITCH_PINS: SwitchPins = { toggle: 3, flipperLeft: 9, flipperRight: 10 };
// contacts.h: FOILS, the store's foils on E-1 and E-2, and port-expander.h: PINS
const FIRST_FREE_PIN = 3;
const LAST_PIN = 16;
// hit-targets.h: TARGETS, the most targets the component takes
const TARGETS_MAX = 11;
// hit-targets.h: Settings, the stock machine's targets
export const STOCK_HIT_TARGETS: HitTarget[] = [
  { pin: 4, event: "target_hit:1" },
  { pin: 5, event: "target_hit:2" },
  { pin: 6, event: "bell_hit:1" },
  { pin: 7, event: "bell_hit:2" },
];
const TARGET_EVENT = /^(bell_hit|target_hit):([1-9][0-9]*)$/;

export interface Device {
  driver: string;
  channel?: number;
  // the IR sensor's name in ir.channels, whose entry gives its channel
  sensor?: string;
  component: string;
}

// a shot of shots: a part of the playfield a ball aims at, which every game takes by its name
export interface MachineShot {
  name: string;
  title: string;
  event: string;
  lamp: string | null;
  place: string | null; // the drawing's part the shot's arrow ends at
  from: "left" | "right" | null; // the flipper its arrow starts at
  path: string[]; // the drawing's parts its arrow passes
}

export interface MachineConfig {
  adapterA: number;
  groups: Record<string, GroupSettings>;
  lamps: LampSetting[];
  lampGroups: LampGroup[];
  irChannels: IrChannel[];
  pullMs: number[];
  shots: MachineShot[];
  shotGroups: Record<string, string[]>; // shot_groups: the groups the config suggests
  switchPins: SwitchPins; // toggle_switch and flipper_buttons as the file gives them
  hitTargets: HitTarget[]; // hit_targets as the file lists them, the stock targets where it lists none
}

// a ramp the switch bar hides: its placement, its name on the machine and its pill's color
export interface Ramp {
  id: string;
  name: string;
  color: string;
}

export interface MachineMap {
  strips: Record<string, string>; // drawing strip id → lamp group
  devices: Record<string, Device>;
  covers: Record<string, string[]>; // cover part → the parts under it
  reveals: Record<string, string[]>; // part → the balls at rest shown with it
  ramps: Ramp[]; // the ramps the switch bar hides
  shotParts: Record<string, string[]>; // a machine shot → the further parts a click on stands for it
}

// a playfield lamp the lamps component keeps: where its LEDs sit
export interface LampSpan {
  name: string;
  section: string;
  chain: string;
  index: number; // the lamp's place in the playfield, in the config's order
  leds: number[]; // its LEDs on the chain
}

// the lamps and the named groups as the lamps component takes them, and what it leaves out
export interface PlacedLamps {
  lamps: LampSpan[];
  groups: Map<string, number[]>; // a named group → its lamps' places in the playfield, in order
  problems: string[];
}

export interface Hardware {
  configText: string; // the machine config's text, which the firmware's config reads in the studio
  config: MachineConfig;
  map: MachineMap;
  lamps: LampSpan[];
  groups: Map<string, number[]>;
  spans: Map<string, LampSpan>; // the drawing's lamp id → its lamp
}

type Yaml = Record<string, unknown>;

// The drawing's id of a lamp the config names: lamp- and the name, with hyphens for underscores.
export const drawingLampId = (name: string) => `lamp-${name.replace(/_/g, "-")}`;

function group(raw: unknown): GroupSettings {
  const g = (raw ?? {}) as Yaml;
  return {
    chain: String(g.chain ?? ""),
    leds: Number(g.leds ?? 0),
    gaps: ((g.gaps as [number, number][]) ?? []).map(([a, b]) => [Number(a), Number(b)]),
    heights: ((g.heights as [number, number][]) ?? []).map(([a, b]) => [Number(a), Number(b)]),
  };
}

export function loadConfig(text: string): MachineConfig {
  const y = (parse(text) ?? {}) as Yaml;
  const lamps = (y.lamps ?? {}) as Yaml;
  const groups: Record<string, GroupSettings> = {};
  const settings: LampSetting[] = [];
  for (const name of [...STRIP_GROUPS, ...SECTIONS]) if (lamps[name]) groups[name] = group(lamps[name]);
  for (const section of SECTIONS) {
    const named = (((lamps[section] ?? {}) as Yaml).lamps ?? {}) as Record<string, unknown>;
    for (const [name, leds] of Object.entries(named)) {
      settings.push({ name, section, leds: (Array.isArray(leds) ? leds : [leds]).map(Number) });
    }
  }
  const lampGroups = Object.entries((lamps.groups ?? {}) as Record<string, unknown>).map(([name, names]) => ({
    name,
    lamps: ((names as unknown[]) ?? []).map(String),
  }));
  const lighting = (y.lighting ?? {}) as Yaml;
  const ir = (y.ir ?? {}) as Yaml;
  const solenoid = (y.solenoid ?? {}) as Yaml;
  const str = (v: unknown) => (typeof v === "string" && v ? v : null);
  const shots = Object.entries((y.shots ?? {}) as Record<string, unknown>).map(([name, raw]) => {
    const s = (raw && typeof raw === "object" ? raw : {}) as Yaml;
    const from = s.from === "left" || s.from === "right" ? s.from : null;
    return {
      name,
      title: str(s.title) ?? name,
      event: str(s.event) ?? "",
      lamp: str(s.lamp),
      place: str(s.place),
      from,
      path: Array.isArray(s.path) ? s.path.map(String) : [],
    } satisfies MachineShot;
  });
  const listed = Array.isArray(y.hit_targets) ? (y.hit_targets as unknown[]) : [];
  const hitTargets = listed.map((raw) => {
    const t = (raw && typeof raw === "object" ? raw : {}) as Yaml;
    return { pin: Number(t.pin ?? 0), event: typeof t.event === "string" ? t.event : "" };
  });
  const toggle = (y.toggle_switch ?? {}) as Yaml;
  const flippers = (y.flipper_buttons ?? {}) as Yaml;
  const switchPins = {
    toggle: Number(toggle.pin ?? STOCK_SWITCH_PINS.toggle),
    flipperLeft: Number(flippers.left_pin ?? STOCK_SWITCH_PINS.flipperLeft),
    flipperRight: Number(flippers.right_pin ?? STOCK_SWITCH_PINS.flipperRight),
  };
  const shotGroups = Object.fromEntries(
    Object.entries((y.shot_groups ?? {}) as Record<string, unknown>).map(([name, list]) => [name, Array.isArray(list) ? list.map(String) : []]),
  );
  return {
    adapterA: Number(lighting.adapter_a ?? 3),
    groups,
    lamps: settings,
    lampGroups,
    irChannels: ((ir.channels as IrChannel[]) ?? []).map((c) => ({ ...c })),
    pullMs: pullTimes(solenoid.pull_ms),
    // a shot without an event is one the firmware leaves out
    shots: shots.filter((s) => s.event),
    shotGroups,
    switchPins,
    hitTargets: hitTargets.length ? hitTargets : STOCK_HIT_TARGETS.map((t) => ({ ...t })),
  };
}

// The switches' pins the drivers take, and the warning the config's reader writes: all three take
// their defaults where two of them or a foil of the ball store share a pin.
export function placeSwitches(config: MachineConfig): { pins: SwitchPins; problems: string[] } {
  const fitted = Object.values(config.switchPins).filter((p) => p !== 0);
  const free = fitted.every((p, i) => p >= FIRST_FREE_PIN && p <= LAST_PIN && fitted.indexOf(p) === i);
  if (free) return { pins: config.switchPins, problems: [] };
  return { pins: STOCK_SWITCH_PINS, problems: ["toggle_switch and flipper_buttons clash, the default pins are taken"] };
}

// The hit targets the component takes, in the config's order, and the warnings the config's reader
// writes: an entry is left out where its pin takes no target or an earlier entry's, and where its
// event is not bell_hit or target_hit with a number from 1.
export function placeHitTargets(config: MachineConfig): { targets: HitTarget[]; problems: string[] } {
  const listed = config.hitTargets.slice(0, TARGETS_MAX);
  const switches = Object.values(placeSwitches(config).pins);
  const free = (pin: number) => pin >= FIRST_FREE_PIN && pin <= LAST_PIN && !switches.includes(pin);
  const targets: HitTarget[] = [];
  const badPins: number[] = [];
  const badEvents: number[] = [];
  listed.forEach((t, i) => {
    if (!free(t.pin) || targets.some((o) => o.pin === t.pin)) return void badPins.push(i);
    if (!TARGET_EVENT.test(t.event) || Number(TARGET_EVENT.exec(t.event)![2]) > 255) return void badEvents.push(i);
    targets.push(t);
  });
  const problems: string[] = [];
  if (config.hitTargets.length > TARGETS_MAX)
    problems.push(`hit_targets holds ${config.hitTargets.length} entries, the first ${TARGETS_MAX} are taken`);
  if (badPins.length) problems.push(`${badPins.length} entries of hit_targets, the first ${badPins[0]}, name no free contact pin`);
  if (badEvents.length)
    problems.push(`${badEvents.length} entries of hit_targets, the first ${badEvents[0]}, raise no bell_hit or target_hit`);
  return { targets, problems };
}

// The highest number of bell_hit and of target_hit that the config's hit targets raise, as the rule
// analysis takes them.
export function hitNumbers(config: MachineConfig): { bell_hit: number; target_hit: number } {
  const out = { bell_hit: 0, target_hit: 0 };
  for (const t of placeHitTargets(config).targets) {
    const [, type, n] = TARGET_EVENT.exec(t.event)!;
    const key = type as keyof typeof out;
    out[key] = Math.max(out[key], Number(n));
  }
  return out;
}

// The hit target a part of the drawing stands for: the target whose event a shot with the part as
// its place takes, such as target_left's target_hit:1 for target-left.
export function hitTargetOfPart(config: MachineConfig, part: string): HitTarget | undefined {
  const targets = placeHitTargets(config).targets;
  for (const shot of config.shots) {
    if (shot.place !== part) continue;
    const target = targets.find((t) => t.event === shot.event);
    if (target) return target;
  }
  return undefined;
}

// The part of the drawing a contact's closure lights: the place of the shot whose event the target
// on the contact's pin raises. source is the contact driver's, 0 for E-1.
export function partOfContact(config: MachineConfig, source: number): string | null {
  const target = placeHitTargets(config).targets.find((t) => t.pin === source + 1);
  if (!target) return null;
  return config.shots.find((s) => s.event === target.event && s.place)?.place ?? null;
}

// solenoid.pull_ms maps a coil's channel, counted from 0, to its pull time; a list gives them in
// channel order.
function pullTimes(raw: unknown): number[] {
  if (Array.isArray(raw)) return raw.map(Number);
  const out: number[] = [];
  for (const [channel, ms] of Object.entries((raw ?? {}) as Record<string, unknown>)) {
    out[Number(channel)] = Number(ms);
  }
  return out;
}

export function loadMachineMap(text: string): MachineMap {
  const y = (parse(text) ?? {}) as Yaml;
  return {
    strips: (y.strips ?? {}) as Record<string, string>,
    devices: (y.devices ?? {}) as Record<string, Device>,
    covers: (y.covers ?? {}) as Record<string, string[]>,
    reveals: (y.reveals ?? {}) as Record<string, string[]>,
    ramps: Object.entries((y.ramps ?? {}) as Record<string, { name?: string; color?: string }>).map(([id, r]) => ({
      id,
      name: String(r?.name ?? id),
      color: String(r?.color ?? ""),
    })),
    shotParts: (y.shots ?? {}) as Record<string, string[]>,
  };
}

// The chain each group keeps, as the lamps component places them: a group on a chain past F or on
// one an earlier group took keeps none.
function placedChains(config: MachineConfig): Map<string, string> {
  const out = new Map<string, string>();
  const taken = new Set<string>();
  for (const name of [...STRIP_GROUPS, ...SECTIONS]) {
    const g = config.groups[name];
    if (!g || !CHAINS.includes(g.chain as (typeof CHAINS)[number]) || taken.has(g.chain)) continue;
    taken.add(g.chain);
    out.set(name, g.chain);
  }
  return out;
}

// One line for a kind of mistake, with how many it concerns and the first, as the lamps component
// writes it into the log.
function counted(problems: string[], found: string[], what: string) {
  if (found.length) problems.push(`${found.length} ${what}, the first is ${found[0]}`);
}

// Takes the playfield's lamps and the named groups as the lamps component does. A lamp is left out
// where its name is empty or an earlier lamp's, where it takes no LED, an LED past its section's LEDs
// or an LED an earlier lamp takes. A group is left out where its name is empty or an earlier group's,
// and a name in it that names no lamp is left out of it.
export function placeLamps(config: MachineConfig): PlacedLamps {
  const chains = placedChains(config);
  const lamps: LampSpan[] = [];
  const byName = new Map<string, number>();
  const taken = new Map<string, Set<number>>();
  const noName: string[] = [];
  const sameName: string[] = [];
  const noLeds: string[] = [];
  const pastLeds: string[] = [];
  const takenLeds: string[] = [];
  config.lamps.forEach((l, i) => {
    if (!l.name) return noName.push(`entry ${i}`);
    if (byName.has(l.name)) return sameName.push(l.name);
    if (!l.leds.length) return noLeds.push(l.name);
    const chain = chains.get(l.section);
    const count = chain ? Math.min(config.groups[l.section]?.leds ?? 0, CHAIN_MAX_LEDS) : 0;
    if (l.leds.some((led) => !(led >= 0 && led < count))) return pastLeds.push(l.name);
    const used = taken.get(l.section) ?? new Set<number>();
    if (l.leds.some((led, k) => used.has(led) || l.leds.indexOf(led) !== k)) return takenLeds.push(l.name);
    for (const led of l.leds) used.add(led);
    taken.set(l.section, used);
    byName.set(l.name, lamps.length);
    lamps.push({ name: l.name, section: l.section, chain: chain!, index: lamps.length, leds: [...l.leds] });
  });
  const groups = new Map<string, number[]>();
  const groupNoName: string[] = [];
  const groupSameName: string[] = [];
  const unknown: string[] = [];
  config.lampGroups.forEach((g, i) => {
    if (!g.name) return groupNoName.push(`entry ${i}`);
    if (groups.has(g.name)) return groupSameName.push(g.name);
    const members: number[] = [];
    for (const name of g.lamps) {
      const at = byName.get(name);
      if (at === undefined) unknown.push(name);
      else members.push(at);
    }
    groups.set(g.name, members);
  });
  const problems: string[] = [];
  counted(problems, noName, "playfield lamps have no name");
  counted(problems, sameName, "playfield lamps take the name of an earlier one");
  counted(problems, noLeds, "playfield lamps take no LED");
  counted(problems, pastLeds, "playfield lamps take an LED past their section's LEDs");
  counted(problems, takenLeds, "playfield lamps take an LED an earlier lamp takes");
  counted(problems, groupNoName, "named groups have no name");
  counted(problems, groupSameName, "named groups take the name of an earlier one");
  counted(problems, unknown, "names in named groups name no lamp");
  return { lamps, groups, problems };
}

// The playfield's lamps the lamps component keeps, in the config's order.
export const lampSpans = (config: MachineConfig): LampSpan[] => placeLamps(config).lamps;

// The problems of a config, in the words of the lamps component's rules.
export function configProblems(config: MachineConfig): string[] {
  const problems: string[] = [];
  const used = new Map<string, string>();
  for (const [name, g] of Object.entries(config.groups)) {
    if (!CHAINS.includes(g.chain as (typeof CHAINS)[number])) problems.push(`lamps.${name}: chain ${g.chain} is not A to F`);
    const other = used.get(g.chain);
    if (other) problems.push(`lamps.${name}: chain ${g.chain} is already taken by lamps.${other}`);
    used.set(g.chain, name);
    if (g.leds < 0 || g.leds > CHAIN_MAX_LEDS) problems.push(`lamps.${name}: ${g.leds} LEDs lie outside 0 to ${CHAIN_MAX_LEDS}`);
  }
  problems.push(...placeLamps(config).problems);
  problems.push(...placeSwitches(config).problems);
  problems.push(...placeHitTargets(config).problems);
  const channels = new Set<number>();
  const sensors = new Set<string>();
  for (const c of config.irChannels) {
    if (c.channel < 0 || c.channel > 15 || channels.has(c.channel)) problems.push(`ir.channels: channel ${c.channel} is invalid or repeated`);
    channels.add(c.channel);
    if (c.sensor !== undefined) {
      if (sensors.has(c.sensor)) problems.push(`ir.channels: channel ${c.channel} names the sensor ${c.sensor} a second time`);
      sensors.add(c.sensor);
    }
    // A ball lowers an inverted channel's value and raises any other's.
    const [low, high, order] = c.inverted
      ? [c.ball_build, c.clear_build, "ball_build < clear_build"]
      : [c.clear_build, c.ball_build, "clear_build < ball_build"];
    if (!(low >= 0 && low < high && high <= 1023))
      problems.push(`ir.channels: channel ${c.channel} needs 0 <= ${order} <= 1023`);
  }
  return problems;
}

// The entry of ir.channels that names a sensor, the first where several do, as the IR driver takes it.
export function irChannelOf(config: MachineConfig, sensor: string): IrChannel | undefined {
  return config.irChannels.find((c) => c.sensor === sensor);
}

// The hardware from the machine config, the map and the Arcade's config, which adds the values the
// machine config does not hold yet, such as the IR channels' calibration.
export function loadHardware(configText: string, mapText: string, arcadeText = ""): Hardware {
  return hardware(configText, loadConfig(arcadeText), loadMachineMap(mapText));
}

// The hardware with another machine config, on the same map.
export const withConfig = (hw: Hardware, configText: string): Hardware => hardware(configText, hw.config, hw.map);

// fallback gives the values the machine config does not hold
function hardware(configText: string, fallback: MachineConfig, map: Hardware["map"]): Hardware {
  const machine = loadConfig(configText);
  const config: MachineConfig = {
    ...machine,
    irChannels: machine.irChannels.length ? machine.irChannels : fallback.irChannels,
    pullMs: machine.pullMs.length ? machine.pullMs : fallback.pullMs,
  };
  const placed = placeLamps(config);
  const spans = new Map<string, LampSpan>();
  for (const lamp of placed.lamps) spans.set(drawingLampId(lamp.name), lamp);
  return { configText, config, map, lamps: placed.lamps, groups: placed.groups, spans };
}
