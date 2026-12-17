// The Teensy's port: its bytes split into the card service's answers and the program's lines, and
// the port opened for a program with and without the card service, over the fake of fake-port.ts.
import { describe, expect, it } from "vitest";
import { LONGEST_LINE_BYTES, PortSplitter, type PortLine } from "../src/link/port-lines";
import { openPort } from "../src/link/web-serial";
import { crc32 } from "../src/link/card-link";
import { FakePort } from "./fake-port";
import { bytes, FakeProgram, text } from "./fake-program";

function split() {
  const card: Uint8Array[] = [];
  const lines: string[] = [];
  const splitter = new PortSplitter(
    (b) => card.push(b),
    (t) => lines.push(t),
  );
  const cardText = () => card.map(text).join("");
  return { splitter, card, lines, cardText };
}

// waits until `ready` holds, or a second has passed
async function until(ready: () => boolean) {
  for (let i = 0; i < 100 && !ready(); i++) await new Promise((r) => setTimeout(r, 10));
}

describe("the port's bytes", () => {
  it("become lines without their line breaks, also where a line arrives in pieces", () => {
    const { splitter, lines } = split();
    splitter.push(bytes("ir 12 34\r\nir 1"));
    expect(lines).toEqual(["ir 12 34"]);
    splitter.push(bytes("3 35\n\n"));
    expect(lines).toEqual(["ir 12 34", "ir 13 35", ""]);
  });

  it("give the card service's answers to the card, with a chunk whose bytes hold line breaks", () => {
    const { splitter, lines, card, cardText } = split();
    const chunk = bytes("a\nb\nCARD FAIL x\n");
    const head = `CARD DATA ${chunk.length} ${crc32(chunk).toString(16).padStart(8, "0")} 0\n`;
    splitter.push(bytes(`73021 D a debug line\nCARD SIZE ${chunk.length}\n${head}`));
    splitter.push(chunk.subarray(0, 3));
    splitter.push(new Uint8Array([...chunk.subarray(3), ...bytes("CARD DONE 16\nafter\n")]));
    expect(lines).toEqual(["73021 D a debug line", "after"]);
    expect(cardText()).toBe(`CARD SIZE ${chunk.length}\n${head}${text(chunk)}CARD DONE 16\n`);
    expect(card.length).toBeGreaterThan(3);
  });

  it("pass a run without a line break on as a line once it reaches the longest line", () => {
    const { splitter, lines } = split();
    splitter.push(new Uint8Array(LONGEST_LINE_BYTES - 1).fill(65));
    expect(lines).toEqual([]);
    splitter.push(bytes("AB\n"));
    expect(lines).toEqual(["A".repeat(LONGEST_LINE_BYTES), "B"]);
  });
});

describe("a program without the card service", () => {
  async function opened() {
    const fake = new FakePort();
    const lines: PortLine[] = [];
    const port = await openPort(fake, (l) => lines.push(l));
    return { fake, lines, port };
  }

  it("opens the port and passes every line on with the time it arrived", async () => {
    const { fake, lines } = await opened();
    expect(fake.opened && fake.terminalReady).toBe(true);
    const before = Date.now();
    fake.emit("ir 0 512 498\r\nir 1 ");
    fake.emit("513 497\n");
    await until(() => lines.length === 2);
    expect(lines.map((l) => [l.dir, l.text])).toEqual([
      ["in", "ir 0 512 498"],
      ["in", "ir 1 513 497"],
    ]);
    for (const l of lines) expect(l.t).toBeGreaterThanOrEqual(before);
  });

  it("does not answer the card service's greeting, which then fails in its time", async () => {
    const { fake, port, lines } = await opened();
    await expect(port.link.hello(50)).rejects.toThrow("did not answer in time");
    expect(fake.written).toMatch(/^CARD HELLO \w+\n$/);
    // the greeting is the Arcade's, so the lines leave it out
    expect(lines).toEqual([]);
  });

  it("sends a line with its line break and passes it on as going out", async () => {
    const { fake, port, lines } = await opened();
    await port.send("rate 100");
    expect(fake.written).toBe("rate 100\n");
    expect(lines.map((l) => [l.dir, l.text])).toEqual([["out", "rate 100"]]);
  });

  it("refuses a line that holds a line break", async () => {
    const { fake, port } = await opened();
    await expect(port.send("a\nb")).rejects.toThrow("no line break");
    expect(fake.written).toBe("");
  });

  it("calls on the card service's READY to a greeting, also one nobody waits for any more", async () => {
    const { fake, port, lines } = await opened();
    let heard = 0;
    port.onHelloReady = () => heard++;
    fake.emit("CARD HELLO abc FAIL no card answers\nCARD HELLO abc READY\n");
    await until(() => heard === 1);
    expect(heard).toBe(1);
    expect(lines).toEqual([]);
  });

  it("settles and closes the port when the Teensy goes away", async () => {
    const { fake, port } = await opened();
    fake.goAway();
    await port.closed;
    expect(fake.closed).toBe(true);
  });

  it("closes the port once, however often it is closed", async () => {
    const { fake, port } = await opened();
    await Promise.all([port.close(), port.close()]);
    await port.closed;
    expect(fake.closed).toBe(true);
  });
});

describe("a program with the card service", () => {
  it("answers the greeting and reads a file while its lines go on to the lines", async () => {
    const program = new FakeProgram();
    const file = bytes("line 1\nline 2\nCARD DONE 3\n");
    program.files.set("/notes.txt", file);
    const fake = new FakePort(program);
    const lines: PortLine[] = [];
    const port = await openPort(fake, (l) => lines.push(l));
    fake.emit("1200 I main booted\n");
    await port.link.hello(1000);
    expect(await port.link.get("/notes.txt")).toEqual(file);
    fake.emit("1300 I main still running\n");
    await until(() => lines.length === 2);
    expect(lines.map((l) => l.text)).toEqual(["1200 I main booted", "1300 I main still running"]);
  });
});
