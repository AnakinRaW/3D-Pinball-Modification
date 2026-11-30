// The dev server's relay of the Teensy's port. The Arcade's page holds the port and hands every
// line that crosses it to the relay, which keeps the lines in memory and offers them over HTTP
// under /teensy. A line posted to the relay goes to the Teensy through the page. A tool that needs
// the port asks the relay to release it and to return it afterwards.
import type { IncomingMessage, ServerResponse } from "node:http";
import type { Plugin } from "vite";
import {
  RELAY_EVENTS,
  STATE_STALE_MS,
  type PortLine,
  type RelayAnswer,
  type RelayRequest,
  type RelayState,
  type RequestKind,
} from "../src/link/relay-protocol.ts";

// A line as the relay gives it: numbered in the order it arrived, from 1 at the dev server's start.
export interface RelayLine extends PortLine {
  seq: number;
}

// The dev server's web socket, as far as the relay uses it.
export interface Hub {
  // the socket carries any payload, which each listener reads as the event it listens for
  on(event: string, listener: (data: any) => void): void;
  send(event: string, data: unknown): void;
}

export interface RelayOptions {
  keep: number; // the lines held, the oldest going first
  answerTimeoutMs: number; // how long a request waits for the page
  staleMs: number; // how long a page counts as there after its last state
  now: () => number;
}

export const RELAY_PATH = "/teensy";
export const RELAY_DEFAULTS: RelayOptions = { keep: 20000, answerTimeoutMs: 3000, staleMs: STATE_STALE_MS, now: Date.now };
// the longest line a post may carry
export const LONGEST_SEND = 1024;

type Next = (error?: unknown) => void;

export class TeensyRelay {
  private held: RelayLine[] = [];
  private seq = 0;
  private requestId = 0;
  private readonly followers = new Set<(line: RelayLine) => void>();
  private readonly tabs = new Map<string, { state: RelayState; at: number }>();
  private readonly waiting = new Map<number, (answer: RelayAnswer) => void>();
  private readonly options: RelayOptions;

  constructor(
    private readonly hub: Hub,
    options: Partial<RelayOptions> = {},
  ) {
    this.options = { ...RELAY_DEFAULTS, ...options };
    hub.on(RELAY_EVENTS.lines, (lines: PortLine[]) => lines.forEach((l) => this.add(l)));
    hub.on(RELAY_EVENTS.state, (state: RelayState) => this.tabs.set(state.tab, { state, at: this.options.now() }));
    hub.on(RELAY_EVENTS.answer, (answer: RelayAnswer) => {
      this.waiting.get(answer.id)?.(answer);
      this.waiting.delete(answer.id);
    });
  }

  // Whether a page holds the port, whether the card service answered there, and whether a page
  // released the port to a tool.
  state(): { open: boolean; card: boolean; released: boolean; held: number; last: number } {
    const since = this.options.now() - this.options.staleMs;
    const fresh = [...this.tabs.values()].filter((t) => t.at >= since).map((t) => t.state);
    return {
      open: fresh.some((t) => t.open),
      card: fresh.some((t) => t.open && t.card),
      released: fresh.some((t) => t.released),
      held: this.held.length,
      last: this.seq,
    };
  }

  lines(since = 0, last?: number): RelayLine[] {
    let out = this.held.filter((l) => l.seq > since);
    if (last !== undefined) out = out.slice(Math.max(0, out.length - last));
    return out;
  }

  // Sends a line to the Teensy through the page that holds the port. Fails where none holds it,
  // where the page does not answer in time, or where the port refused the line.
  send(text: string): Promise<void> {
    if (!this.state().open) return Promise.reject(new RelayError(503, "no Arcade page holds the Teensy's port"));
    return this.ask("send", text);
  }

  // Closes the port in the page that holds it, so the tool `by` names can open it. Gets false where
  // no page holds the port.
  async release(by: string): Promise<boolean> {
    if (!this.state().open) return false;
    await this.ask("release", by);
    return true;
  }

  // Has the page that released the port open it again. Gets false where no page released it.
  async giveBack(): Promise<boolean> {
    if (!this.state().released) return false;
    await this.ask("return", "");
    return true;
  }

  private ask(kind: RequestKind, text: string): Promise<void> {
    const id = ++this.requestId;
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        this.waiting.delete(id);
        reject(new RelayError(504, "the Arcade page did not answer in time"));
      }, this.options.answerTimeoutMs);
      this.waiting.set(id, (answer) => {
        clearTimeout(timer);
        if (answer.error) reject(new RelayError(502, answer.error));
        else resolve();
      });
      const request: RelayRequest = { id, kind, text };
      this.hub.send(RELAY_EVENTS.request, request);
    });
  }

  private add(line: PortLine) {
    const numbered: RelayLine = { seq: ++this.seq, t: line.t, dir: line.dir, text: line.text };
    this.held.push(numbered);
    // trimmed in steps, so a full store costs one copy per thousand lines
    if (this.held.length > this.options.keep + 1000) this.held = this.held.slice(-this.options.keep);
    for (const follow of this.followers) follow(numbered);
  }

  // The HTTP side, as Connect middleware.
  handle = (req: IncomingMessage, res: ServerResponse, next: Next) => {
    const url = new URL(req.url ?? "/", "http://relay");
    if (url.pathname !== RELAY_PATH && !url.pathname.startsWith(`${RELAY_PATH}/`)) return next();
    const route = `${req.method} ${url.pathname.slice(RELAY_PATH.length)}`;
    if (route === "GET /state") return json(res, 200, this.state());
    if (route === "GET /lines") return this.serveLines(url, req, res);
    if (route === "POST /send") return void this.serveSend(req, res);
    if (route === "POST /release") {
      return void this.serve(req, res, async (by) => ({ released: await this.release(by || "a tool") }));
    }
    if (route === "POST /return") return void this.serve(req, res, async () => ({ returned: await this.giveBack() }));
    json(res, 404, {
      error: `no ${route} here; the relay offers GET /teensy/state, GET /teensy/lines, POST /teensy/send, POST /teensy/release and POST /teensy/return`,
    });
  };

  private serveLines(url: URL, req: IncomingMessage, res: ServerResponse) {
    const since = count(url.searchParams.get("since"));
    const last = count(url.searchParams.get("last"));
    if (since === null || last === null) return json(res, 400, { error: "since and last take a whole number" });
    res.writeHead(200, { "content-type": "application/x-ndjson; charset=utf-8", "cache-control": "no-store" });
    for (const line of this.lines(since, last)) res.write(`${JSON.stringify(line)}\n`);
    if (!url.searchParams.has("follow")) return void res.end();
    // headers and the held lines go out at once, so a reader sees the stream open
    const follow = (line: RelayLine) => res.write(`${JSON.stringify(line)}\n`);
    this.followers.add(follow);
    req.on("close", () => this.followers.delete(follow));
  }

  private serveSend(req: IncomingMessage, res: ServerResponse) {
    return this.serve(req, res, async (text) => {
      await this.send(text);
      return { sent: text };
    });
  }

  // Reads a body of one line and answers with what `work` makes of it.
  private async serve(req: IncomingMessage, res: ServerResponse, work: (line: string) => Promise<unknown>) {
    const tooLong = () => json(res, 413, { error: `a line holds at most ${LONGEST_SEND} characters` });
    let body = "";
    for await (const chunk of req) {
      body += chunk;
      // room for the line break at the end, so a body of any length is never read whole
      if (body.length > LONGEST_SEND + 2) return tooLong();
    }
    const line = body.replace(/\r?\n$/, "");
    if (line.length > LONGEST_SEND) return tooLong();
    if (/[\r\n]/.test(line)) return json(res, 400, { error: "send one line at a time" });
    try {
      json(res, 200, await work(line));
    } catch (e) {
      const error = e instanceof RelayError ? e : new RelayError(500, (e as Error).message);
      json(res, error.status, { error: error.message });
    }
  }
}

export class RelayError extends Error {
  constructor(
    readonly status: number,
    message: string,
  ) {
    super(message);
  }
}

// A whole number from the query, undefined where the parameter is missing, null where it is no
// whole number.
function count(value: string | null): number | undefined | null {
  if (value === null) return undefined;
  return /^\d+$/.test(value) ? Number(value) : null;
}

function json(res: ServerResponse, status: number, body: unknown) {
  res.writeHead(status, { "content-type": "application/json; charset=utf-8", "cache-control": "no-store" });
  res.end(`${JSON.stringify(body)}\n`);
}

// The relay as a plugin of the dev server. The built page has no server, so the plugin runs only
// under "npm run dev".
export function teensyRelay(options: Partial<RelayOptions> = {}): Plugin {
  return {
    name: "teensy-relay",
    apply: "serve",
    configureServer(server) {
      const relay = new TeensyRelay(server.ws, options);
      server.middlewares.use(relay.handle);
    },
  };
}
