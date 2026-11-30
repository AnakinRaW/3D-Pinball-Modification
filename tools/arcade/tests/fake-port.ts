// A stand-in for Web Serial's SerialPort: what the test lets the Teensy send arrives on the port's
// readable side, and what the Arcade writes is kept and, where a program is given, handed to it.
import type { ByteReader } from "../src/link/card-link";
import type { SerialPortLike } from "../src/link/web-serial";
import { bytes, FakeProgram, text } from "./fake-program";

export class FakePort implements SerialPortLike {
  readonly readable: ReadableStream<Uint8Array>;
  readonly writable: WritableStream<Uint8Array>;
  written = "";
  opened = false;
  closed = false;
  terminalReady = false;
  private controller!: ReadableStreamDefaultController<Uint8Array>;
  // what the Arcade wrote while the program was still starting, which it reads once started
  private held: Uint8Array[] | null = null;

  // `program` answers the card service's commands; without one, the port's program has none.
  // `vendor` is the USB vendor id the port reports, PJRC's by default. A `starting` program reads
  // nothing until start().
  constructor(
    private readonly program?: FakeProgram,
    { vendor = 0x16c0, starting = false } = {},
  ) {
    this.vendor = vendor;
    if (starting) this.held = [];
    this.readable = new ReadableStream<Uint8Array>({ start: (c) => (this.controller = c) });
    if (program) program.reader = { push: (b: Uint8Array) => this.controller.enqueue(b) } as unknown as ByteReader;
    this.writable = new WritableStream<Uint8Array>({
      write: async (chunk) => {
        this.written += text(chunk);
        if (this.held) this.held.push(chunk.slice());
        else await program?.write(chunk);
      },
    });
  }

  private readonly vendor: number;

  // The program has started and reads what waited for it.
  async start() {
    const held = this.held ?? [];
    this.held = null;
    for (const chunk of held) await this.program?.write(chunk);
  }

  getInfo(): SerialPortInfo {
    return { usbVendorId: this.vendor };
  }

  async open() {
    this.opened = true;
  }

  async close() {
    this.closed = true;
  }

  async setSignals(signals: SerialOutputSignals) {
    this.terminalReady = !!signals.dataTerminalReady;
  }

  // The program on the Teensy sends text or bytes.
  emit(data: string | Uint8Array) {
    this.controller.enqueue(typeof data === "string" ? bytes(data) : data);
  }

  // The Teensy goes away, as when its cable is pulled.
  goAway() {
    this.controller.close();
  }
}
