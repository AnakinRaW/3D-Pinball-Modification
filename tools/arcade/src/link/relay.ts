// The page's half of the relay: hands the lines of the Teensy's port to the dev server, and sends a
// line, releases the port or takes it back where the relay asks. Only the dev server offers the
// channel, so a built page relays nothing.
import type { PortLine } from "./port-lines";
import { RELAY_EVENTS, STATE_EVERY_MS, type RelayAnswer, type RelayRequest, type RelayState } from "./relay-protocol";

// The part of Vite's import.meta.hot the relay uses.
export interface HotChannel {
  send(event: string, data: unknown): void;
  // the socket carries any payload, which each listener reads as the event it listens for
  on(event: string, listener: (data: any) => void): void;
}

// What the page does with the port. Each action gets null where it is not this page's to do, so
// another page may take the request.
export interface RelaySource {
  // Sends a line to the Teensy, where the page holds the port.
  send(text: string): Promise<void> | null;
  // Closes the port for the tool `by` names, where the page holds the port.
  release(by: string): Promise<void> | null;
  // Opens the port again, where the page released it.
  takeBack(): Promise<void> | null;
  state(): Omit<RelayState, "tab">;
}

// The lines wait this long, so a program that sends a line every millisecond costs the socket a
// message every 50 ms.
export const BATCH_MS = 50;

export class RelayClient {
  private batch: PortLine[] = [];
  private timer: ReturnType<typeof setTimeout> | null = null;
  private readonly beat: ReturnType<typeof setInterval>;
  private readonly tab = Math.random().toString(36).slice(2, 10);

  constructor(
    private readonly hot: HotChannel,
    private readonly source: RelaySource,
  ) {
    hot.on(RELAY_EVENTS.request, (request: RelayRequest) => void this.carryOut(request));
    this.beat = setInterval(() => this.stateChanged(), STATE_EVERY_MS);
    this.stateChanged();
  }

  line(line: PortLine) {
    this.batch.push(line);
    this.timer ??= setTimeout(() => this.flush(), BATCH_MS);
  }

  flush() {
    if (this.timer) clearTimeout(this.timer);
    this.timer = null;
    if (this.batch.length === 0) return;
    this.hot.send(RELAY_EVENTS.lines, this.batch);
    this.batch = [];
  }

  stateChanged() {
    const state: RelayState = { tab: this.tab, ...this.source.state() };
    this.hot.send(RELAY_EVENTS.state, state);
  }

  stop() {
    this.flush();
    clearInterval(this.beat);
  }

  private async carryOut(request: RelayRequest) {
    const doing =
      request.kind === "send"
        ? this.source.send(request.text)
        : request.kind === "release"
          ? this.source.release(request.text)
          : this.source.takeBack();
    if (!doing) return;
    const answer: RelayAnswer = { id: request.id };
    try {
      await doing;
    } catch (e) {
      answer.error = (e as Error).message;
    }
    this.flush();
    this.stateChanged();
    this.hot.send(RELAY_EVENTS.answer, answer);
  }
}
