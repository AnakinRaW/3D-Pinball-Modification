// The Teensy's USB serial port, opened through the browser's Web Serial, which Chrome and Edge
// offer, as the channel of a CardLink.
import { ByteReader, CardLink, type Channel } from "./card-link";

// PJRC's USB vendor id, which every Teensy carries
const TEENSY_VID = 0x16c0;
// ignored by USB serial, required by Web Serial
const BAUD = 115200;

export interface Connection {
  link: CardLink;
  close(): Promise<void>;
}

export const webSerialAvailable = (): boolean => typeof navigator !== "undefined" && "serial" in navigator;

// Asks for the Teensy's port, opens it and greets the firmware's card service. Gets null where the
// picker was closed without a port.
export async function connectTeensy(): Promise<Connection | null> {
  let port: SerialPort;
  try {
    port = await navigator.serial.requestPort({ filters: [{ usbVendorId: TEENSY_VID }] });
  } catch {
    return null;
  }
  await port.open({ baudRate: BAUD });
  // the program waits for the computer's terminal-ready signal before it greets
  await port.setSignals({ dataTerminalReady: true });
  const reader = new ByteReader();
  const streamReader = port.readable!.getReader();
  const pump = (async () => {
    try {
      for (;;) {
        const { value, done } = await streamReader.read();
        if (done) break;
        if (value) reader.push(value);
      }
    } catch {
      // the port went away
    } finally {
      reader.close();
    }
  })();
  const writer = port.writable!.getWriter();
  const channel: Channel = { reader, write: (bytes) => writer.write(bytes) };
  const link = new CardLink(channel);
  const close = async () => {
    await streamReader.cancel().catch(() => {});
    await pump;
    streamReader.releaseLock();
    writer.releaseLock();
    await port.close().catch(() => {});
  };
  try {
    await link.hello();
  } catch (e) {
    await close();
    throw e;
  }
  return { link, close };
}
