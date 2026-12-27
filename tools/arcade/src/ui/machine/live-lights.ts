// The connected machine's LEDs in the colors of a page of the Arcade, through the firmware's live
// lights. While live, every new frame of the page's colors goes out, and the machine's lighting
// driver keeps its cap. A frame waits until the one before it has left, and the newest one goes next.
import { effect, signal } from "@preact/signals";
import { LIVE_LIGHTS_LIVE, LIVE_LIGHTS_STOP, liveFrame, readLiveLights } from "../../link/live-lights";
import { linkState, port, sendLine, watchLines } from "./connection";

// a standing picture goes out this often, well within the firmware's LiveLights::SILENCE_US
export const REPEAT_MS = 1000;

export interface LiveSource {
  colors: () => Uint8Array[]; // red, green and blue of every LED of the chains A to F, read from signals
  prepare?: () => Promise<void>; // runs before the machine is asked
  ready?: (capMa: number) => void; // takes the lights' cap of the machine's adapter
  misfit?: (leds: number[]) => string; // why the colors do not fit the machine's chains, empty where they do
}

export const live = signal<"off" | "asking" | "on">("off");
export const liveSaid = signal(""); // why the machine does not show the page's colors
export const liveLeds = signal<number[]>([]); // the LEDs of the machine's chains while live

let source: LiveSource | null = null;
let sending = false;
let due = false; // a newer frame waits for the one on its way
let stop: (() => void)[] = [];

function end(why: string): void {
  stop.forEach((s) => s());
  stop = [];
  source = null;
  due = false;
  live.value = "off";
  liveLeds.value = [];
  liveSaid.value = why;
}

async function sendFrame(): Promise<void> {
  if (live.peek() !== "on" || !source) return;
  if (sending) {
    due = true;
    return;
  }
  const why = source.misfit?.(liveLeds.peek());
  if (why) {
    void stopLive();
    liveSaid.value = why;
    return;
  }
  sending = true;
  try {
    await port.peek()?.sendBytes(liveFrame(source.colors(), liveLeds.peek()));
  } catch (error) {
    end(error instanceof Error ? error.message : String(error));
  } finally {
    sending = false;
  }
  if (due) {
    due = false;
    void sendFrame();
  }
}

function take(text: string): void {
  const answer = readLiveLights(text);
  if (!answer) return;
  if (answer.kind !== "ready") {
    // a firmware without the live lights answers as to any line it does not know
    end(answer.why === "unknown command" ? "The machine's firmware takes no live lights yet" : answer.why);
    return;
  }
  if (live.peek() !== "asking" || !source) return;
  const from = source;
  liveLeds.value = answer.leds;
  from.ready?.(answer.capMa);
  live.value = "on";
  const timer = setInterval(() => void sendFrame(), REPEAT_MS);
  stop.push(() => clearInterval(timer));
  stop.push(
    effect(() => {
      from.colors();
      // sending may end Live, which stops this effect
      queueMicrotask(() => void sendFrame());
    }),
  );
}

// Asks the machine for its LEDs, which then show the source's colors.
export async function startLive(from: LiveSource): Promise<void> {
  if (live.peek() !== "off" || linkState.peek() !== "firmware") return;
  source = from;
  live.value = "asking";
  liveSaid.value = "";
  stop.push(watchLines((line) => take(line.text)));
  // a link that goes away takes the lights with it
  stop.push(
    effect(() => {
      if (linkState.value !== "firmware") queueMicrotask(() => live.peek() !== "off" && end(""));
    }),
  );
  await from.prepare?.();
  // Live may have ended while the source prepared
  if (source === from) await sendLine(LIVE_LIGHTS_LIVE);
}

// Gives the LEDs back to the machine.
export async function stopLive(): Promise<void> {
  if (live.peek() === "off") return;
  end("");
  await sendLine(LIVE_LIGHTS_STOP);
}
