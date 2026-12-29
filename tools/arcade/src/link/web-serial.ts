// The Teensy's USB serial port, opened through the browser's Web Serial, which Chrome and Edge
// offer. The port carries the firmware's card service and the lines of whatever program runs, so
// it opens for any program, and the card service is asked for afterwards.
import { ByteReader, CardLink, LinkError, type Channel } from "./card-link";
import { PortSplitter, type PortLine } from "./port-lines";

// PJRC's USB vendor id, which every Teensy carries
export const TEENSY_VID = 0x16c0;
// the card service's answer to a greeting, which may arrive after the greeting gave up waiting
const HELLO_READY = /^CARD HELLO \S+ READY( .*)?$/;
// ignored by USB serial, required by Web Serial
const BAUD = 115200;

// The connection to the card service that the Machine view's pages use.
export interface Connection {
  link: CardLink;
  close(): Promise<void>;
}

// The open port of the Teensy.
export interface TeensyPort {
  // the link to the card service, whose hello() tells whether the program has one
  link: CardLink;
  // Writes one line to the program, with its line break.
  send(text: string): Promise<void>;
  // Writes a line with the bytes behind it, which onLine does not see, such as a frame of colors.
  sendBytes(bytes: Uint8Array): Promise<void>;
  close(): Promise<void>;
  // settles once the port is closed or the Teensy went away
  closed: Promise<void>;
  // called when the card service answers a greeting with READY, also a greeting that timed out
  onHelloReady: (() => void) | null;
}

// The part of Web Serial's SerialPort that the connection uses, so a test can stand in for it.
export type SerialPortLike = Pick<SerialPort, "open" | "close" | "setSignals" | "readable" | "writable" | "getInfo">;

export const webSerialAvailable = (): boolean => typeof navigator !== "undefined" && "serial" in navigator;

const encoder = new TextEncoder();

// Opens a port and reads it from then on. `onLine` takes every line of the program and every line
// sent to it, with the time it crossed.
export async function openPort(port: SerialPortLike, onLine: (line: PortLine) => void): Promise<TeensyPort> {
  await port.open({ baudRate: BAUD });
  // the program waits for the computer's terminal-ready signal before it greets
  await port.setSignals({ dataTerminalReady: true });
  const reader = new ByteReader();
  const splitter = new PortSplitter(
    (bytes) => reader.push(bytes),
    (text) => onLine({ t: Date.now(), dir: "in", text }),
    (text) => {
      if (HELLO_READY.test(text)) opened.onHelloReady?.();
    },
  );
  const streamReader = port.readable!.getReader();
  const pump = (async () => {
    try {
      for (;;) {
        const { value, done } = await streamReader.read();
        if (done) break;
        if (value) splitter.push(value);
      }
    } catch {
      // the port went away
    } finally {
      reader.close();
    }
  })();
  const writer = port.writable!.getWriter();
  const channel: Channel = { reader, write: (bytes) => writer.write(bytes) };
  let closing: Promise<void> | null = null;
  const close = () =>
    (closing ??= (async () => {
      await streamReader.cancel().catch(() => {});
      await pump;
      streamReader.releaseLock();
      writer.releaseLock();
      await port.close().catch(() => {});
    })());
  // A Teensy that went away closes the port as well, so it can be opened again.
  const closed = pump.then(() => close());
  const send = async (text: string) => {
    if (/[\r\n]/.test(text)) throw new LinkError("A line holds no line break");
    await writer.write(encoder.encode(`${text}\n`));
    onLine({ t: Date.now(), dir: "out", text });
  };
  const opened: TeensyPort = { link: new CardLink(channel), send, sendBytes: (bytes) => writer.write(bytes), close, closed, onHelloReady: null };
  return opened;
}

// Asks for the Teensy's port and opens it. Gets null where the picker was closed without a port.
export async function openTeensy(onLine: (line: PortLine) => void): Promise<TeensyPort | null> {
  let port: SerialPort;
  try {
    port = await navigator.serial.requestPort({ filters: [{ usbVendorId: TEENSY_VID }] });
  } catch {
    return null;
  }
  return openPort(port, onLine);
}
