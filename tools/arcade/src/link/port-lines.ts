// The bytes of the Teensy's port, split into the answers of the firmware's card service and the
// lines of whatever program runs. A card answer starts with CARD, and the chunk of a file follows
// its DATA line as raw bytes, which may hold line breaks. Every other line belongs to the program.

// A line that crossed the port, with the time it crossed.
export interface PortLine {
  t: number; // milliseconds since 1970, as Date.now() counts them
  dir: "in" | "out"; // in: the Teensy sent it; out: the Arcade sent it to the Teensy
  text: string; // without its line break
}

const CARD_PREFIX = "CARD ";
// the line ahead of a chunk: its bytes, its checksum and, from GET, its place in the file
const CARD_DATA = /^CARD DATA (\d+) [0-9a-f]{8}(?: \d+)?$/;
// A run of bytes this long without a line break is passed on as a line, so a program that never
// ends its lines, or one that sends binary, cannot fill the memory.
export const LONGEST_LINE_BYTES = 4096;

export class PortSplitter {
  private buffer = new Uint8Array(0);
  // the bytes of a card chunk that are still to come
  private chunkLeft = 0;
  private readonly decoder = new TextDecoder();

  // `card` takes the card service's answers with their line breaks and the chunks after them,
  // `line` every other line without its line break. `cardLine` sees each answer as text as well.
  constructor(
    private readonly card: (bytes: Uint8Array) => void,
    private readonly line: (text: string) => void,
    private readonly cardLine: (text: string) => void = () => {},
  ) {}

  push(bytes: Uint8Array) {
    const joined = new Uint8Array(this.buffer.length + bytes.length);
    joined.set(this.buffer);
    joined.set(bytes, this.buffer.length);
    this.buffer = joined;
    for (;;) {
      if (this.chunkLeft > 0) {
        if (this.buffer.length === 0) return;
        const n = Math.min(this.chunkLeft, this.buffer.length);
        this.card(this.buffer.slice(0, n));
        this.buffer = this.buffer.slice(n);
        this.chunkLeft -= n;
        continue;
      }
      const end = this.buffer.indexOf(10);
      if (end < 0 || end > LONGEST_LINE_BYTES) {
        if (this.buffer.length < LONGEST_LINE_BYTES) return;
        this.line(this.decoder.decode(this.buffer.subarray(0, LONGEST_LINE_BYTES)));
        this.buffer = this.buffer.slice(LONGEST_LINE_BYTES);
        continue;
      }
      const text = this.decoder.decode(this.buffer.subarray(0, end)).replace(/\r$/, "");
      if (text.startsWith(CARD_PREFIX)) {
        this.card(this.buffer.slice(0, end + 1));
        this.cardLine(text);
        const chunk = CARD_DATA.exec(text);
        if (chunk) this.chunkLeft = Number(chunk[1]);
      } else {
        this.line(text);
      }
      this.buffer = this.buffer.slice(end + 1);
    }
  }
}
