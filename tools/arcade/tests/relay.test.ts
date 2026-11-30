// The relay of the Teensy's lines: the page's half over a fake of the dev server's socket, the
// relay's HTTP interface over a node server, and both through a running Vite dev server, there also
// with the Python helper of firmware/tools that hands the port to a tool.
import { createServer as createHttpServer, type Server } from "node:http";
import type { AddressInfo } from "node:net";
import { mkdtempSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { spawn, spawnSync } from "node:child_process";
import { afterEach, describe, expect, it, vi } from "vitest";
import { createServer as createViteServer, type ViteDevServer } from "vite";
import type { PortLine } from "../src/link/port-lines";
import { BATCH_MS, RelayClient, type RelaySource } from "../src/link/relay";
import { RELAY_EVENTS, STATE_EVERY_MS, type RelayRequest, type RelayState } from "../src/link/relay-protocol";
import {
  LONGEST_SEND,
  RELAY_DEFAULTS,
  teensyRelay,
  TeensyRelay,
  type RelayLine,
  type RelayOptions,
} from "../server/teensy-relay";

// The dev server's socket, with the page's side played by the test.
class FakeHub {
  sent: { event: string; data: unknown }[] = [];
  private listeners = new Map<string, ((data: never) => void)[]>();

  on(event: string, listener: (data: never) => void) {
    this.listeners.set(event, [...(this.listeners.get(event) ?? []), listener]);
  }

  send(event: string, data: unknown) {
    this.sent.push({ event, data });
  }

  // A message arrives from the other side.
  emit(event: string, data: unknown) {
    for (const l of this.listeners.get(event) ?? []) l(data as never);
  }

  of(event: string) {
    return this.sent.filter((m) => m.event === event).map((m) => m.data);
  }
}

const line = (text: string, t = 1000, dir: "in" | "out" = "in"): PortLine => ({ t, dir, text });
const pageState = (open: boolean, card = false, released = false, tab = "page"): RelayState => ({ tab, open, card, released });

describe("the page's half", () => {
  afterEach(() => vi.useRealTimers());

  function page(actions: Partial<RelaySource> = {}) {
    const hub = new FakeHub();
    const client = new RelayClient(hub, {
      send: () => null,
      release: () => null,
      takeBack: () => null,
      state: () => ({ open: true, card: false, released: false }),
      ...actions,
    });
    return { hub, client };
  }

  it("hands the lines over together once per batch", () => {
    vi.useFakeTimers();
    const { hub, client } = page();
    client.line(line("a"));
    client.line(line("b"));
    expect(hub.of(RELAY_EVENTS.lines)).toEqual([]);
    vi.advanceTimersByTime(BATCH_MS);
    expect(hub.of(RELAY_EVENTS.lines)).toEqual([[line("a"), line("b")]]);
    client.stop();
  });

  it("tells its state at once and again in its period", () => {
    vi.useFakeTimers();
    const { hub, client } = page();
    expect(hub.of(RELAY_EVENTS.state)).toHaveLength(1);
    vi.advanceTimersByTime(STATE_EVERY_MS * 2);
    const states = hub.of(RELAY_EVENTS.state) as RelayState[];
    expect(states).toHaveLength(3);
    expect(states.every((s) => s.open && !s.card && !s.released && s.tab === states[0].tab)).toBe(true);
    client.stop();
  });

  it("sends a line the relay asks for and says so", async () => {
    const sent: string[] = [];
    const { hub, client } = page({ send: async (t) => void sent.push(t) });
    hub.emit(RELAY_EVENTS.request, { id: 7, kind: "send", text: "rate 100" });
    await vi.waitFor(() => expect(hub.of(RELAY_EVENTS.answer)).toEqual([{ id: 7 }]));
    expect(sent).toEqual(["rate 100"]);
    client.stop();
  });

  it("releases the port for a tool and takes it back, telling its state after each", async () => {
    const done: string[] = [];
    const { hub, client } = page({
      release: async (by) => void done.push(`release ${by}`),
      takeBack: async () => void done.push("take back"),
    });
    hub.emit(RELAY_EVENTS.request, { id: 1, kind: "release", text: "PlatformIO upload" });
    hub.emit(RELAY_EVENTS.request, { id: 2, kind: "return", text: "" });
    await vi.waitFor(() => expect(hub.of(RELAY_EVENTS.answer)).toEqual([{ id: 1 }, { id: 2 }]));
    expect(done).toEqual(["release PlatformIO upload", "take back"]);
    expect(hub.of(RELAY_EVENTS.state)).toHaveLength(3);
    client.stop();
  });

  it("passes the port's refusal back", async () => {
    const { hub, client } = page({ send: () => Promise.reject(new Error("the port refused")) });
    hub.emit(RELAY_EVENTS.request, { id: 3, kind: "send", text: "x" });
    await vi.waitFor(() => expect(hub.of(RELAY_EVENTS.answer)).toEqual([{ id: 3, error: "the port refused" }]));
    client.stop();
  });

  it("leaves a request alone that is not the page's to do", async () => {
    const { hub, client } = page();
    for (const kind of ["send", "release", "return"]) hub.emit(RELAY_EVENTS.request, { id: 1, kind, text: "x" });
    await new Promise((r) => setTimeout(r, 10));
    expect(hub.of(RELAY_EVENTS.answer)).toEqual([]);
    client.stop();
  });
});

describe("the relay over HTTP", () => {
  let server: Server | null = null;
  afterEach(async () => {
    server?.closeAllConnections();
    await new Promise((r) => server?.close(r));
    server = null;
  });

  async function relay(options: Partial<RelayOptions> = {}) {
    const hub = new FakeHub();
    const r = new TeensyRelay(hub, options);
    server = createHttpServer((req, res) =>
      r.handle(req, res, () => {
        res.statusCode = 418;
        res.end();
      }),
    );
    await new Promise<void>((resolve) => server!.listen(0, "127.0.0.1", resolve));
    const base = `http://127.0.0.1:${(server.address() as AddressInfo).port}`;
    return { hub, relay: r, base };
  }

  const ndjson = (body: string): RelayLine[] =>
    body
      .split("\n")
      .filter(Boolean)
      .map((l) => JSON.parse(l) as RelayLine);

  it("numbers the lines in their order and lists them with their time and direction", async () => {
    const { hub, base } = await relay();
    hub.emit(RELAY_EVENTS.lines, [line("a", 5), line("b", 6, "out")]);
    hub.emit(RELAY_EVENTS.lines, [line("c", 7)]);
    const res = await fetch(`${base}/teensy/lines`);
    expect(res.headers.get("content-type")).toContain("application/x-ndjson");
    expect(ndjson(await res.text())).toEqual([
      { seq: 1, t: 5, dir: "in", text: "a" },
      { seq: 2, t: 6, dir: "out", text: "b" },
      { seq: 3, t: 7, dir: "in", text: "c" },
    ]);
  });

  it("lists the lines after a number, and the last ones", async () => {
    const { hub, base } = await relay();
    hub.emit(RELAY_EVENTS.lines, ["a", "b", "c", "d"].map((t) => line(t)));
    const texts = async (query: string) => ndjson(await (await fetch(`${base}/teensy/lines?${query}`)).text()).map((l) => l.text);
    expect(await texts("since=2")).toEqual(["c", "d"]);
    expect(await texts("last=1")).toEqual(["d"]);
    expect(await texts("since=1&last=2")).toEqual(["c", "d"]);
    expect((await fetch(`${base}/teensy/lines?since=x`)).status).toBe(400);
  });

  it("streams the lines that come after the held ones while the request stays open", async () => {
    const { hub, base } = await relay();
    hub.emit(RELAY_EVENTS.lines, [line("held")]);
    const res = await fetch(`${base}/teensy/lines?follow`);
    const reader = res.body!.getReader();
    const decoder = new TextDecoder();
    let got = "";
    const read = async (lines: number) => {
      while (got.split("\n").filter(Boolean).length < lines) got += decoder.decode((await reader.read()).value);
    };
    await read(1);
    hub.emit(RELAY_EVENTS.lines, [line("new 1"), line("new 2")]);
    await read(3);
    expect(ndjson(got).map((l) => [l.seq, l.text])).toEqual([
      [1, "held"],
      [2, "new 1"],
      [3, "new 2"],
    ]);
    await reader.cancel();
  });

  it("keeps the newest lines it holds room for", async () => {
    const { hub, relay: r } = await relay({ keep: 10 });
    hub.emit(RELAY_EVENTS.lines, Array.from({ length: 2000 }, (_, i) => line(`${i}`)));
    const held = r.lines();
    expect(held.length).toBeLessThanOrEqual(10 + 1000);
    expect(held.at(-1)).toMatchObject({ seq: 2000, text: "1999" });
    expect(r.state().last).toBe(2000);
  });

  it("tells whether a page holds the port, until the page goes quiet", async () => {
    let now = 0;
    const { hub, base } = await relay({ now: () => now, staleMs: 6000 });
    const state = async () => (await fetch(`${base}/teensy/state`)).json();
    expect(await state()).toEqual({ open: false, card: false, released: false, held: 0, last: 0 });
    hub.emit(RELAY_EVENTS.state, pageState(true, true));
    expect(await state()).toMatchObject({ open: true, card: true });
    now = 6001;
    expect(await state()).toMatchObject({ open: false, card: false });
  });

  it("refuses to send where no page holds the port", async () => {
    const { hub, base } = await relay();
    hub.emit(RELAY_EVENTS.state, pageState(false));
    const res = await fetch(`${base}/teensy/send`, { method: "POST", body: "rate 100" });
    expect(res.status).toBe(503);
    expect(hub.of(RELAY_EVENTS.request)).toEqual([]);
  });

  it("sends a line through the page and answers once the page sent it", async () => {
    const { hub, base } = await relay();
    hub.emit(RELAY_EVENTS.state, pageState(true));
    const posted = fetch(`${base}/teensy/send`, { method: "POST", body: "rate 100\r\n" });
    await vi.waitFor(() => expect(hub.of(RELAY_EVENTS.request)).toHaveLength(1));
    const request = hub.of(RELAY_EVENTS.request)[0] as { id: number; text: string };
    expect(request.text).toBe("rate 100");
    hub.emit(RELAY_EVENTS.answer, { id: request.id });
    const res = await posted;
    expect(res.status).toBe(200);
    expect(await res.json()).toEqual({ sent: "rate 100" });
  });

  it("releases the port for a tool through the page, and has the page take it back", async () => {
    const { hub, base, relay: r } = await relay();
    hub.emit(RELAY_EVENTS.state, pageState(true));
    const releasing = fetch(`${base}/teensy/release`, { method: "POST", body: "PlatformIO upload\n" });
    await vi.waitFor(() => expect(hub.of(RELAY_EVENTS.request)).toHaveLength(1));
    const release = hub.of(RELAY_EVENTS.request)[0] as RelayRequest;
    expect(release).toMatchObject({ kind: "release", text: "PlatformIO upload" });
    hub.emit(RELAY_EVENTS.state, pageState(false, false, true));
    hub.emit(RELAY_EVENTS.answer, { id: release.id });
    expect(await (await releasing).json()).toEqual({ released: true });
    expect(r.state()).toMatchObject({ open: false, released: true });

    const returning = fetch(`${base}/teensy/return`, { method: "POST" });
    await vi.waitFor(() => expect(hub.of(RELAY_EVENTS.request)).toHaveLength(2));
    const back = hub.of(RELAY_EVENTS.request)[1] as RelayRequest;
    expect(back.kind).toBe("return");
    hub.emit(RELAY_EVENTS.answer, { id: back.id });
    expect(await (await returning).json()).toEqual({ returned: true });
  });

  it("answers at once where no page holds the port or released it, so a tool runs without the Arcade", async () => {
    const { hub, base } = await relay();
    const post = async (path: string) => (await fetch(`${base}/teensy/${path}`, { method: "POST" })).json();
    expect(await post("release")).toEqual({ released: false });
    expect(await post("return")).toEqual({ returned: false });
    expect(hub.of(RELAY_EVENTS.request)).toEqual([]);
  });

  it("passes the port's refusal on, and answers in time where the page does not", async () => {
    const { hub, base } = await relay({ answerTimeoutMs: 50 });
    hub.emit(RELAY_EVENTS.state, pageState(true));
    const refused = fetch(`${base}/teensy/send`, { method: "POST", body: "x" });
    await vi.waitFor(() => expect(hub.of(RELAY_EVENTS.request)).toHaveLength(1));
    hub.emit(RELAY_EVENTS.answer, { id: (hub.of(RELAY_EVENTS.request)[0] as { id: number }).id, error: "the port refused" });
    const res = await refused;
    expect(res.status).toBe(502);
    expect(await res.json()).toEqual({ error: "the port refused" });
    expect((await fetch(`${base}/teensy/send`, { method: "POST", body: "y" })).status).toBe(504);
  });

  it("takes one line at a time", async () => {
    const { hub, base } = await relay();
    hub.emit(RELAY_EVENTS.state, pageState(true));
    expect((await fetch(`${base}/teensy/send`, { method: "POST", body: "a\nb" })).status).toBe(400);
    expect((await fetch(`${base}/teensy/send`, { method: "POST", body: "x".repeat(2000) })).status).toBe(413);
    expect((await fetch(`${base}/teensy/send`, { method: "POST", body: "x".repeat(LONGEST_SEND + 1) })).status).toBe(413);
  });

  it("names its routes for an unknown one and leaves every other path to the app", async () => {
    const { base } = await relay();
    const res = await fetch(`${base}/teensy/nothing`);
    expect(res.status).toBe(404);
    expect((await res.json()).error).toContain("GET /teensy/lines");
    expect((await fetch(`${base}/teensyish`)).status).toBe(418);
    expect((await fetch(`${base}/index.html`)).status).toBe(418);
  });
});

describe("the README's Relay section", () => {
  const readme = readFileSync("README.md", "utf8");
  const section = readme.slice(readme.indexOf("## Relay"), readme.indexOf("## Sources"));
  const grouped = (n: number) => n.toLocaleString("en-US").replace(/,/g, " ");

  it("states the relay's figures as the code holds them", () => {
    expect(section).toContain(`newest ${grouped(RELAY_DEFAULTS.keep)} lines`);
    expect(section).toContain(`every ${STATE_EVERY_MS / 1000} s`);
    expect(section).toContain(`for ${RELAY_DEFAULTS.staleMs / 1000} s as gone`);
    expect(section).toContain(`within ${RELAY_DEFAULTS.answerTimeoutMs / 1000} s`);
    expect(section).toContain(`longer than ${LONGEST_SEND} characters`);
  });

  it("names every route the relay offers", () => {
    for (const route of ["GET /teensy/lines", "POST /teensy/send", "POST /teensy/release", "POST /teensy/return", "GET /teensy/state"]) expect(section).toContain(`\`${route}`);
  });
});

describe("the relay in the dev server", () => {
  let vite: ViteDevServer | null = null;
  let socket: WebSocket | null = null;
  let root = "";
  afterEach(async () => {
    socket?.close();
    socket = null;
    await vite?.close();
    vite = null;
    if (root) rmSync(root, { recursive: true, force: true });
  });

  // Starts a dev server with the relay and plays a page that holds the port. The page answers every
  // request and tells the state each one leaves.
  async function served() {
    root = mkdtempSync(join(tmpdir(), "relay-"));
    vite = await createViteServer({
      configFile: false,
      root,
      logLevel: "silent",
      plugins: [teensyRelay()],
      server: { port: 0, host: "127.0.0.1", strictPort: false },
    });
    await vite.listen();
    const port = (vite.httpServer!.address() as AddressInfo).port;
    // the page's side of the socket, as Vite's client speaks it
    const ws = new WebSocket(`ws://127.0.0.1:${port}/?token=${vite.config.webSocketToken}`, "vite-hmr");
    socket = ws;
    await new Promise((resolve, reject) => {
      ws.onopen = resolve;
      ws.onerror = reject;
    });
    const custom = (event: string, data: unknown) => ws.send(JSON.stringify({ type: "custom", event, data }));
    const requests: RelayRequest[] = [];
    ws.onmessage = (m) => {
      const message = JSON.parse(String(m.data));
      if (message.event !== RELAY_EVENTS.request) return;
      const request = message.data as RelayRequest;
      requests.push(request);
      if (request.kind === "release") custom(RELAY_EVENTS.state, pageState(false, false, true));
      if (request.kind === "return") custom(RELAY_EVENTS.state, pageState(true));
      custom(RELAY_EVENTS.answer, { id: request.id });
    };
    custom(RELAY_EVENTS.state, pageState(true));
    return { base: `http://127.0.0.1:${port}`, custom, requests };
  }

  it("relays a page's lines and sends a line back through its socket", async () => {
    const { base, custom } = await served();
    custom(RELAY_EVENTS.lines, [line("ir 0 512")]);
    await vi.waitFor(async () => expect(await (await fetch(`${base}/teensy/lines`)).text()).toContain("ir 0 512"));
    const res = await fetch(`${base}/teensy/send`, { method: "POST", body: "rate 100" });
    expect(await res.json()).toEqual({ sent: "rate 100" });
  });

  // firmware/tools/arcade_port.py, which the uploads and the Python tools use
  const tools = resolve("../../firmware/tools");
  const python = ["python", "python3"].find((p) => spawnSync(p, ["--version"]).status === 0);

  it.skipIf(!python)("hands the port to a Python tool and back through firmware/tools/arcade_port.py", async () => {
    const { base, requests } = await served();
    await vi.waitFor(async () => expect((await (await fetch(`${base}/teensy/state`)).json()).open).toBe(true));
    const script = [
      "import arcade_port",
      "with arcade_port.released('the Teensy tests') as took:",
      "    print('took', took)",
      "print('again', arcade_port.give_back())",
    ].join("\n");
    const run = await new Promise<{ status: number | null; out: string }>((done) => {
      const child = spawn(python!, ["-c", script], { cwd: tools, env: { ...process.env, ARCADE_URL: base } });
      let out = "";
      child.stdout.on("data", (d) => (out += d));
      child.on("close", (status) => done({ status, out }));
    });
    expect(run.status).toBe(0);
    expect(run.out).toContain("took True");
    // the port is back with the page, so a second return finds nothing released
    expect(run.out).toContain("again False");
    expect(requests.map((r) => [r.kind, r.text])).toEqual([
      ["release", "the Teensy tests"],
      ["return", ""],
    ]);
  });

  it.skipIf(!python)("lets a Python tool run on where no dev server listens", () => {
    const script = "import arcade_port\nprint(arcade_port.release('x'), arcade_port.give_back())";
    // a port nothing listens on, since the dev servers of these tests are closed
    const run = spawnSync(python!, ["-c", script], { cwd: tools, env: { ...process.env, ARCADE_URL: "http://localhost:9" } });
    expect(run.status).toBe(0);
    expect(String(run.stdout)).toContain("False False");
  });
});
