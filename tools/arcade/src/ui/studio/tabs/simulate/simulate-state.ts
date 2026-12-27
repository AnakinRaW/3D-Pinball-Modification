// The simulated machine of the Simulate tab: a separate instance of the WebAssembly module, which the
// power switch starts and drops. On, the machine config and the boot film go onto its card, and
// the firmware's host starts as main.cpp starts it. Off, the instance goes, so the next start
// begins from nothing, as the machine does after a power cycle. Its clock runs while Simulate shows,
// one pass of the main loop for each simulated millisecond, paused, slowed or sped up. Each run of
// passes hands the 3D view the lamps' colors, the coils that pull, the sensors that fired and the sea
// lion's turn.
//
// A game is recorded from the pass in which the host starts it, as a run of the driver events the
// host took, with what the virtual mode scored and the ball track of virtual play. A run plays back on a fresh instance: the machine starts with the run's config, the
// host starts the run's game, and the event feed publishes every recorded event at its time.
import { computed, signal } from "@preact/signals";
import { loadConfig, partOfContact, type MachineConfig } from "../../../../model/config";
import { folderFiles, folderGames } from "../../../../model/folder-games";
import { FIRMWARE_GAMES, type GameEntry } from "../../../../model/games";
import { sources } from "../../../../sources";
import { nowUs, spanUs, type LoggedEvent } from "../../../../sim/feed";
import { COIL_PARTS, ROTOR_STEPS, partEvent } from "../../../../sim/host";
import type { LayoutModule } from "../../../../sim/layouts";
import { drawingColors, loadLights, readChains, spreadSkipped } from "../../../../sim/lights";
import type { LiveClock } from "../../../../sim/live";
import { drawSeed, readSetup, settingsText, type BallPlace, type Recording, type RunSetup, type VirtualFeature } from "../../../../sim/recording";
import { CHUNK_MS, GAME_STAGES, Recorder, ballAt, runFast, runToGame, startPlayback, virtualSum, type RunModule } from "../../../../sim/run";
import { putOnCard, type CardFile } from "../../../../sim/screen";
import type { SoundModule } from "../../../../sim/sound";
import type { Model, State } from "../../../../state";
import { layoutTexts } from "../screens/layouts";

export type SimulateModule = RunModule & LayoutModule & SoundModule;
export type Power = "off" | "starting" | "on" | "missing" | "failed";

// the scene in which the firmware's host leads the screen
const HOST_SCENE = "host";
// the boot film on the card, which the host plays where host.boot_film says so
const BOOT_FILM: CardFile = { path: "/video/intro.rgb", url: sources.introRgb };
// the machine's sounds on the card: the boot film's, the game choice's music and the effects' sample
const MACHINE_SOUNDS: CardFile[] = sources.machineSounds;
// every file of the repository's games and of the loader test's, which the host reads from
// /games/<id>/ on the card. A test game that a game of the firmware shares its id with stays off.
const GAME_FILES: CardFile[] = [
  ...Object.entries(sources.repoGameFiles).flatMap(([path, url]) => {
    const inGames = /(?:^|\/)games\/(.+)$/.exec(path.split("\\").join("/"));
    return inGames ? [{ path: `/games/${inGames[1]}`, url }] : [];
  }),
  ...Object.entries(sources.testGameFiles).flatMap(([path, url]) => {
    const inTests = /(?:^|\/)test_game-loader\/(([^/]+)\/.+)$/.exec(path.split("\\").join("/"));
    return inTests && !FIRMWARE_GAMES.some((f) => f.id === inTests[2]) ? [{ path: `/games/${inTests[1]}`, url }] : [];
  }),
];

// the longest id the host keeps, CardGame::ID_BYTES without its terminating zero
const ID_LENGTH = 31;

// Gets the folder of the card each game of a folder lies in, by the game's key. A game takes its id
// where no game on the card has it yet, and otherwise its id with "-2", "-3" and on, so no game
// covers the files of another.
export function cardFolders(taken: Iterable<string>, games: GameEntry[]): Map<string, string> {
  const used = new Set(taken);
  const out = new Map<string, string>();
  for (const g of games) {
    let id = g.id;
    for (let n = 2; used.has(id); n++) id = `${g.id.slice(0, ID_LENGTH - String(n).length - 1)}-${n}`;
    used.add(id);
    out.set(g.key, id);
  }
  return out;
}

// the ids the card holds a game of before the folders' games join it: the firmware's, the
// repository's and the loader test's
const CARD_IDS = new Set([...FIRMWARE_GAMES.map((g) => g.id), ...GAME_FILES.map((f) => f.path.split("/")[2]!)]);
// the card's folder of each game of a folder, as the last start put it there
let folderIds = new Map<string, string>();

// Gets the id the simulated card holds a game under.
export const cardIdOf = (game: GameEntry): string => folderIds.get(game.key) ?? game.id;

// how long a part whose sensor fired stays lit in the views, in ms of simulated time
export const FLASH_MS = 150;

export const machine = signal<SimulateModule | null>(null);
export const power = signal<Power>("off");
// the machine whose screen the display in 3D shows, null while it is off
export const screenShown = computed(() => (power.value === "on" ? machine.value : null));
// the screen that leads the player, as the host names it
export const stage = signal("");
// the parts a coil holds pulled, until the module's time in ms given
export const pulled = signal<Map<string, number>>(new Map());
// the parts whose sensor fired, lit until the module's time in ms given
export const flashed = signal<Map<string, number>>(new Map());
// the sea lion's position in the rotary sensor's steps, as its last ROTOR_MOVED gave it
export const rotor = signal(0);
// the position the toggle switch shows, 1 or 0
export const toggle = signal(0);

// The clock: paused, and the pace as a share of real time.
export const paused = signal(false);
export const speed = signal(1);
// the run that plays back, the module's time in µs at which its game started, and for a run that
// follows the machine live the clock it plays to
export const replay = signal<{ run: Recording; startUs: number; live?: LiveClock } | null>(null);
// the run recorded while a game runs live: its game's start and the events it holds so far
export const recording = signal<{ startUs: number; events: number } | null>(null);
// the run recorded last, finished when the next game started or the machine went off
export const lastRun = signal<Recording | null>(null);
// the running game's time in µs since it started, 0 while no game runs
export const position = signal(0);
// a seek or a start of playback in flight
export const busy = signal(false);

// the points the virtual mode scored in the game that runs, or in the run that plays back up to its position
export const virtualScore = signal(0);
// where the ball track of the run that plays back has the ball at its position, null without a track
export const trackPlace = signal<BallPlace | null>(null);

// What the ball of virtual play hangs on the machine: its roll before each pass, which feeds the events
// it sets off, its showing after a run of passes, and its end when the instance goes or a run plays back.
export const passHooks: { before: ((m: SimulateModule) => void) | null; shown: (() => void) | null; gone: (() => void) | null } = {
  before: null,
  shown: null,
  gone: null,
};

// the game the clock last started from the game choice, so a return to the choice keeps it
let launched: string | null = null;
// the sea lion's position for the clicks that turn it
const turns = { position: 0 };
// a start in flight, which a power off cuts short
let starting = 0;
// the recorder of the game that runs live, and whether the last pass ran a game
let recorder: Recorder | null = null;
// the seed the game the host starts next draws from, which its run records
let nextSeed = 0;
let wasInGame = false;
// the machine config the machine started with, as text and as read
let startedConfig = "";
let machineConfig: MachineConfig | null = null;

// Reads the layout files the Screens tab holds into the module, so the host draws the views as the
// editor last left them.
function loadLayouts(m: SimulateModule): void {
  const known = new Set(m.layoutNames());
  for (const [name, text] of Object.entries(layoutTexts.value)) if (known.has(name)) m.layoutLoad(name, text);
}

// Starts a fresh instance of the module with a machine config, the card's files, the screen and
// the host. Gets the instance, or the power state that names why it did not start.
async function boot(config: string): Promise<SimulateModule | Power> {
  const m = (await loadLights().catch(() => null)) as SimulateModule | null;
  if (!m) return "missing";
  if (!m.setUp(config) || !m.screenBegin()) return "failed";
  // The film, the sounds and the games lie on the card before the host reads them.
  await Promise.all([BOOT_FILM, ...MACHINE_SOUNDS, ...GAME_FILES].map((f) => putOnCard(m, f)));
  // The games of the folders the browser opened lie on the card as their folders hold them.
  const games = folderGames.value.filter((g) => g.handle && !g.locked);
  folderIds = cardFolders(CARD_IDS, games);
  for (const g of games) {
    for (const f of await folderFiles(g.handle!).catch(() => [])) m.cardFile(`/games/${folderIds.get(g.key)}/${f.path}`, f.bytes);
  }
  loadLayouts(m);
  m.screenScene(HOST_SCENE);
  return m;
}

// Draws the seed the game the host starts next draws from.
function newSeed(m: SimulateModule): void {
  nextSeed = drawSeed();
  m.hostSeed(nextSeed);
}

// Takes a fresh instance as the machine, with everything it shows at rest.
function takeOn(m: SimulateModule, config: string): void {
  newSeed(m);
  launched = null;
  turns.position = 0;
  rotor.value = 0;
  toggle.value = 0;
  pulled.value = new Map();
  flashed.value = new Map();
  position.value = 0;
  virtualScore.value = 0;
  trackPlace.value = null;
  recorder = null;
  recording.value = null;
  wasInGame = false;
  startedConfig = config;
  machineConfig = loadConfig(config);
  passHooks.gone?.();
  machine.value = m;
  stage.value = m.hostStage();
  power.value = "on";
}

// Drops the machine after a start that threw, as a module older than the Arcade's calls into it
// does, and names the error on the console.
function failed(error: unknown): void {
  console.error("The simulated machine did not start:", error);
  machine.value = null;
  stage.value = "";
  replay.value = null;
  power.value = "failed";
}

// Switches the machine on: a fresh instance of the module, the machine config, the card's files,
// the screen and the host. The boot film plays first where the config says so.
export async function powerOn(model: Model): Promise<void> {
  if (power.value === "on" || power.value === "starting") return;
  const start = ++starting;
  power.value = "starting";
  replay.value = null;
  try {
    const m = await boot(model.hw.configText);
    if (start !== starting) return;
    if (typeof m === "string") {
      power.value = m;
      return;
    }
    takeOn(m, model.hw.configText);
  } catch (error) {
    if (start === starting) failed(error);
  }
}

// Switches the machine off. The instance goes with everything it held, and a run it recorded is
// kept as the last run.
export function powerOff(): void {
  ++starting;
  finishRun();
  passHooks.gone?.();
  machine.value = null;
  stage.value = "";
  pulled.value = new Map();
  flashed.value = new Map();
  replay.value = null;
  trackPlace.value = null;
  position.value = 0;
  power.value = "off";
}

// the longest a run that catches up holds the page, ms of the browser's clock
export const CATCH_UP_TURN_MS = 30;

// Plays a run back on a fresh instance: the machine starts with the run's config, the host starts
// the run's game, and the run's events wait in the feed for their times. Gets an error's text, or
// null once the game runs.
export async function playRun(run: Recording, atUs = 0): Promise<string | null> {
  ++starting;
  finishRun();
  passHooks.gone?.();
  const start = starting;
  busy.value = true;
  try {
    power.value = "starting";
    const m = await boot(run.config);
    if (start !== starting) return "cut short";
    if (typeof m === "string") {
      power.value = m;
      return m === "missing" ? "the module is not built" : "the machine did not start";
    }
    takeOn(m, run.config);
    const startUs = runToGame(m, run.game, run.seed, run.setup);
    if (startUs === null) return `the machine does not start ${run.game}`;
    wasInGame = true;
    if (!startPlayback(m, run, startUs)) return `the machine holds no game ${run.game}`;
    replay.value = { run, startUs };
    stage.value = m.hostStage();
    // A long run gives the page its turn between slices, so the page keeps reading the Teensy's port
    // while it catches up a game of an hour.
    let left = Math.round(atUs / 1000);
    let since = performance.now();
    while (left > 0) {
      const ms = Math.min(left, CHUNK_MS);
      advanceFast(m, ms);
      left -= ms;
      if (left > 0 && performance.now() - since >= CATCH_UP_TURN_MS) {
        await new Promise((resolve) => setTimeout(resolve, 0));
        if (start !== starting) return "cut short";
        since = performance.now();
      }
    }
    return null;
  } catch (error) {
    if (start !== starting) return "cut short";
    failed(error);
    return "the machine did not start";
  } finally {
    busy.value = false;
  }
}

// Seeks the run that plays back to a time in µs since its game started: forward by fast passes,
// back by playing the run again on a fresh instance up to that time.
export async function seek(toUs: number, model: Model, state: Pick<State, "glow" | "game">): Promise<void> {
  const r = replay.value;
  const m = machine.value;
  if (!r || !m || busy.value || r.live) return;
  const target = Math.max(0, Math.min(toUs, r.run.lengthUs));
  if (target >= position.value) {
    busy.value = true;
    advanceFast(m, Math.round((target - position.value) / 1000));
    busy.value = false;
  } else if ((await playRun(r.run, target)) !== null) return;
  show(machine.value!, model, state);
}

// Runs the machine fast for ms, following the sea lion and the run's position.
function advanceFast(m: SimulateModule, ms: number): void {
  runFast(m, ms, (events) => follow(m, events));
  flashed.value = new Map();
  pulled.value = new Map();
  m.coilPulls();
  updatePosition(m);
}

// Ends the run recorded live, which then stays as the last run.
function finishRun(): void {
  const m = machine.value;
  if (recorder && m) {
    recorder.take(m.dispatched().events);
    lastRun.value = recorder.finish(nowUs(m));
  }
  recorder = null;
  recording.value = null;
}

// Gets the run recorded so far, the last one where no game runs.
export function currentRun(): Recording | null {
  const m = machine.value;
  if (recorder && m) {
    recorder.take(m.dispatched().events);
    return recorder.finish(nowUs(m));
  }
  return lastRun.value;
}

// Notes what the virtual mode added to the game that runs live.
export function noteVirtual(feature: VirtualFeature, value: number): void {
  const m = machine.value;
  if (!recorder || !m) return;
  recorder.note(feature, value, nowUs(m));
  virtualScore.value += value;
}

// Samples the ball of virtual play into the run that records, null where it left the table.
export function noteBall(place: BallPlace | null): void {
  const m = machine.value;
  if (recorder && m) recorder.sample(place, nowUs(m));
}

// the setup Simulate starts each game in, by the game's key; a game without one plays the settings
// its card holds
export const setups = signal<Map<string, RunSetup>>(new Map());

// Sets the setup a game starts in, from its next start.
export function pickSetup(key: string, setup: RunSetup): void {
  setups.value = new Map(setups.value).set(key, setup);
  pickChanged();
}

// Starts the game picked at the top left from the game choice, once for each visit of the choice
// after a start or a new pick, so the choice stays where the player returns to it. A setup picked
// for the game goes into its settings file on the card first.
export function launchPicked(m: SimulateModule, state: Pick<State, "game">): void {
  const game = state.game.value;
  if (replay.value || stage.value !== "choice" || !game || launched === game.key) return;
  launched = game.key;
  const setup = setups.value.get(game.key);
  if (setup) m.cardFile(`/games/${cardIdOf(game)}/settings.yml`, new TextEncoder().encode(settingsText(setup)));
  m.screenPlay(cardIdOf(game));
}

// Lets the game picked next start from the game choice.
export const pickChanged = () => {
  launched = null;
};

// Takes the coils the module pulled into the parts they hold pulled, and lets go of those whose
// pull has ended.
export function followCoils(m: SimulateModule): boolean {
  const now = m.nowMs();
  const next = new Map([...pulled.value].filter(([, until]) => until > now));
  for (const p of m.coilPulls()) {
    const part = COIL_PARTS[p.coil];
    if (part) next.set(part, p.ms + p.pullMs);
  }
  const changed = next.size !== pulled.value.size || [...next.keys()].some((k) => !pulled.value.has(k));
  if (changed) pulled.value = next;
  return changed;
}

// Gets the part of the drawing whose sensor sets off an event, or null for an event no part shows. A
// contact's closure shows on the part that config places its hit target on.
export function eventPart(e: Pick<LoggedEvent, "type" | "source">, config: MachineConfig | null = null): string | null {
  if (e.type === "solenoidHit") return COIL_PARTS[e.source] ?? null;
  if (e.type === "contactClosed") return config ? partOfContact(config, e.source) : null;
  if (e.type === "ballDrained") return "drain";
  if (e.type === "rotorMoved" || e.type === "rotorStopped") return "sea-lion";
  return null;
}

// Follows the events the host took: the sea lion's position and the sensors that fired.
function follow(m: SimulateModule, events: LoggedEvent[]): void {
  if (!events.length) return;
  const now = m.nowMs();
  const lit = new Map([...flashed.value].filter(([, until]) => until > now));
  for (const e of events) {
    if (e.type === "rotorMoved" || e.type === "rotorStopped") rotor.value = e.payload % ROTOR_STEPS;
    const part = eventPart(e, machineConfig);
    if (part) lit.set(part, Math.round(e.time / 1000) + FLASH_MS);
  }
  flashed.value = lit;
}

function updatePosition(m: SimulateModule): void {
  const r = replay.value;
  const start = r?.startUs ?? recording.value?.startUs;
  position.value = start === undefined ? 0 : spanUs(start, nowUs(m));
  if (r) {
    virtualScore.value = virtualSum(r.run, "spinner", position.value);
    trackPlace.value = ballAt(r.run, position.value);
  }
  if (r && !r.live && position.value >= r.run.lengthUs && m.feedPending() === 0) paused.value = true;
}

// Hands the views what the machine shows after a run of passes.
function show(m: SimulateModule, model: Model, state: Pick<State, "glow" | "game">): void {
  stage.value = m.hostStage();
  launchPicked(m, state);
  followCoils(m);
  const now = m.nowMs();
  if ([...flashed.value.values()].some((until) => until <= now)) flashed.value = new Map([...flashed.value].filter(([, until]) => until > now));
  const { pf, hw } = model;
  state.glow.value = spreadSkipped(drawingColors(pf, hw, readChains(m)), pf, hw, m.profile().perimeterStep);
}

// Runs the machine for ms of simulated time, a pass for each millisecond, and hands the views what
// it shows. A game the host starts live begins a new run.
export function runMachine(m: SimulateModule, ms: number, model: Model, state: Pick<State, "glow" | "game">): void {
  for (let i = 0; i < ms; ++i) {
    passHooks.before?.(m);
    m.step(1);
    const inGame = GAME_STAGES.has(m.hostStage());
    if (inGame && !wasInGame && !replay.value) {
      // the events of the boot and of the pass that started the game stay out of the run
      follow(m, m.dispatched().events);
      finishRun();
      recorder = new Recorder({ firmware: m.firmwareVersion(), config: startedConfig, game: m.hostGame(), setup: readSetup(m.hostSetup()), seed: nextSeed }, nowUs(m));
      recording.value = { startUs: recorder.startUs, events: 0 };
      virtualScore.value = 0;
    }
    // a game that ended leaves the next one a new seed
    if (!inGame && wasInGame && !replay.value) newSeed(m);
    wasInGame = inGame;
  }
  const events = m.dispatched().events;
  if (recorder) {
    recorder.take(events);
    if (recording.value && recorder.count !== recording.value.events) recording.value = { startUs: recorder.startUs, events: recorder.count };
  }
  follow(m, events);
  updatePosition(m);
  show(m, model, state);
  passHooks.shown?.();
}

// Hands the machine what a click on a part sets off. Gets false for a part that sets nothing off,
// and while a run plays back, whose events come from the run.
export function clickPart(id: string): boolean {
  const m = machine.value;
  return !!m && !replay.value && partEvent(m, id, turns, machineConfig ?? undefined);
}

// Flips the toggle switch, which publishes the position it moved to.
export function flipToggle(): void {
  const m = machine.value;
  if (!m || replay.value) return;
  toggle.value = toggle.value ? 0 : 1;
  m.driverEvent("toggleSwitched", 0, toggle.value);
}
