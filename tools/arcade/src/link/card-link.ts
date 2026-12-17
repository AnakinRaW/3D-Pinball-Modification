// The link to the firmware's card service, which reads and writes the files of the Teensy's memory
// card while the machine runs. The commands and the answers are the ones its card-service.h gives:
// every line starts with CARD, and a chunk of a file follows its DATA line with its CRC-32.

// the largest chunk the program takes, its CHUNK_BYTES
export const CHUNK_BYTES = 32768;
// the chunk the program sends for GET, its SEND_BYTES
export const SEND_BYTES = 4096;
// longer than any write of a chunk takes on the card, as card-upload.py waits
export const ANSWER_TIMEOUT_MS = 10000;
// the times a chunk whose checksum failed is sent again, as card-upload.py sends it
const RETRIES = 3;
// the times a get takes a file up again where it broke off, with no whole chunk between two
export const RESUMES = 3;
// the wait before a get takes up a file whose read the card failed, while the card starts anew
export const RESUME_PAUSE_MS = 200;
const PREFIX = "CARD ";
// the line ahead of a chunk GET sends: its bytes, its checksum and its place in the file, which
// older firmware leaves out
const DATA_LINE = /^DATA (\d+) ([0-9a-f]{8})(?: (\d+))?$/;

// the machine config on the card, and the files a write passes through
export const CONFIG_PATH = "/config.yml";
export const CONFIG_PART = "/config.yml.part";
export const CONFIG_BACKUP = "/config.yml.bak";

// the longest the firmware takes to read one resource whole for CHECK, the boot film's 40 MB
// included; an estimate with a wide margin, since the card's read speed is not measured
export const CHECK_TIMEOUT_MS = 120000;

export class LinkError extends Error {}

// How a file the firmware takes from the card stands there.
export type ResourceState = "OK" | "MISSING" | "OUTDATED";

export interface ResourceCheck {
  path: string;
  state: ResourceState;
}

// What a get takes besides the path: a function that takes the bytes received after each chunk and the
// bytes the answer holds, and one that takes the buffer the file arrives in, before its first chunk,
// so a player reads the file while it arrives.
export interface GetOptions {
  progress?: (bytes: number, total: number) => void;
  begin?: (buffer: Uint8Array) => void;
}

// an entry of a directory on the card
export interface CardEntry {
  name: string;
  dir: boolean;
  bytes: number; // 0 for a directory
}

// Gets a size in bytes as the card's pages show it.
export function formatBytes(n: number): string {
  if (n < 1024) return `${n} B`;
  if (n < 1024 * 1024) return `${(n / 1024).toFixed(1)} KB`;
  return `${(n / 1024 / 1024).toFixed(1)} MB`;
}

// Joins a directory of the card and a name below it.
export const joinPath = (dir: string, name: string): string => (dir.endsWith("/") ? dir : `${dir}/`) + name;

const crcTable = (() => {
  const table = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    table[n] = c >>> 0;
  }
  return table;
})();

// The CRC-32 of IEEE 802.3, which Python's zlib.crc32() and the program compute.
export function crc32(data: Uint8Array): number {
  let crc = 0xffffffff;
  for (const byte of data) crc = crcTable[(crc ^ byte) & 0xff] ^ (crc >>> 8);
  return (crc ^ 0xffffffff) >>> 0;
}

// The bytes the Teensy sent, read as lines and as runs of raw bytes.
export class ByteReader {
  private buffer = new Uint8Array(0);
  private wake: (() => void) | null = null;
  private closed = false;

  push(bytes: Uint8Array) {
    const joined = new Uint8Array(this.buffer.length + bytes.length);
    joined.set(this.buffer);
    joined.set(bytes, this.buffer.length);
    this.buffer = joined;
    this.wake?.();
  }

  close() {
    this.closed = true;
    this.wake?.();
  }

  // Waits until the buffer holds what `ready` looks for, then takes it.
  private async take<T>(ready: () => T | undefined, timeoutMs: number): Promise<T> {
    const deadline = Date.now() + timeoutMs;
    for (;;) {
      const found = ready();
      if (found !== undefined) return found;
      if (this.closed) throw new LinkError("the Teensy went away");
      const left = deadline - Date.now();
      if (left <= 0) throw new LinkError("the Teensy did not answer in time");
      await new Promise<void>((resolve) => {
        const timer = setTimeout(resolve, left);
        this.wake = () => {
          clearTimeout(timer);
          resolve();
        };
      });
      this.wake = null;
    }
  }

  // Gets the next line without its line break.
  line(timeoutMs: number): Promise<string> {
    return this.take(() => {
      const end = this.buffer.indexOf(10);
      if (end < 0) return undefined;
      const text = new TextDecoder().decode(this.buffer.subarray(0, end)).replace(/\r$/, "");
      this.buffer = this.buffer.slice(end + 1);
      return text;
    }, timeoutMs);
  }

  // Gets the next `count` bytes.
  bytes(count: number, timeoutMs: number): Promise<Uint8Array> {
    return this.take(() => {
      if (this.buffer.length < count) return undefined;
      const out = this.buffer.slice(0, count);
      this.buffer = this.buffer.slice(count);
      return out;
    }, timeoutMs);
  }
}

// What the link sends through and reads from: a serial port, or a fake in the tests.
export interface Channel {
  write(bytes: Uint8Array): Promise<void>;
  reader: ByteReader;
}

const encoder = new TextEncoder();

export class CardLink {
  // the command under way, which the next one waits for
  private queue: Promise<unknown> = Promise.resolve();

  constructor(private readonly channel: Channel) {}

  // Runs one command after the one before has ended, so the answers of two never mix.
  private exclusive<T>(command: () => Promise<T>): Promise<T> {
    const next = this.queue.then(command, command);
    this.queue = next.catch(() => {});
    return next;
  }

  // The commands, one at a time. What each does stands at the method below that carries it out.
  hello(timeoutMs = ANSWER_TIMEOUT_MS): Promise<string> {
    return this.exclusive(() => this.helloNow(timeoutMs));
  }

  restart(): Promise<void> {
    return this.exclusive(() => this.restartNow());
  }

  get(path: string, options: GetOptions = {}): Promise<Uint8Array> {
    return this.exclusive(() => this.getNow(path, options));
  }

  put(path: string, data: Uint8Array, progress?: (bytes: number) => void): Promise<void> {
    return this.exclusive(() => this.putNow(path, data, progress));
  }

  list(path: string): Promise<CardEntry[]> {
    return this.exclusive(() => this.listNow(path));
  }

  move(from: string, to: string): Promise<void> {
    return this.exclusive(() => this.moveNow(from, to));
  }

  delete(path: string): Promise<void> {
    return this.exclusive(() => this.deleteNow(path));
  }

  check(): Promise<ResourceCheck[]> {
    return this.exclusive(() => this.checkNow());
  }

  private send(text: string, after?: Uint8Array) {
    const head = encoder.encode(text);
    if (!after) return this.channel.write(head);
    const both = new Uint8Array(head.length + after.length);
    both.set(head);
    both.set(after, head.length);
    return this.channel.write(both);
  }

  // Gets the next answer of the program without its CARD, past every other line.
  private async answer(timeoutMs = ANSWER_TIMEOUT_MS): Promise<string> {
    for (;;) {
      const text = await this.channel.reader.line(timeoutMs);
      if (text.startsWith(PREFIX)) return text.slice(PREFIX.length);
    }
  }

  // Greets the card service and gets the firmware's version and build, such as "0.1.0 debug", empty
  // for a firmware that names none. Fails where it does not answer within `timeoutMs` or its card
  // has failed. Whatever the port held before is passed over.
  private async helloNow(timeoutMs: number): Promise<string> {
    const word = Math.random().toString(36).slice(2, 10);
    await this.send(`${PREFIX}HELLO ${word}\n`);
    const deadline = Date.now() + timeoutMs;
    for (;;) {
      const text = await this.answer(Math.max(0, deadline - Date.now()));
      if (!text.startsWith(`HELLO ${word} `)) continue;
      const result = text.slice(`HELLO ${word} `.length);
      const ready = /^READY(?: (.*))?$/.exec(result);
      if (!ready) throw new LinkError(result.replace(/^FAIL /, ""));
      return ready[1] ?? "";
    }
  }

  // Restarts the Teensy, which then reads the files of the card anew. The port goes away with it.
  private async restartNow(): Promise<void> {
    await this.send(`${PREFIX}RESTART\n`);
    const answer = await this.answer();
    if (answer !== "RESTARTING") throw new LinkError(answer);
  }

  // Gets a file of the card. A missing file comes as empty. A file that breaks off, with a damaged
  // chunk or a read the card failed, is taken up again from its last whole chunk, RESUMES times
  // without a whole chunk between.
  private async getNow(path: string, { progress, begin }: GetOptions): Promise<Uint8Array> {
    let out: Uint8Array | null = null;
    let at = 0;
    let misses = 0;
    for (;;) {
      await this.send(out ? `${PREFIX}GET ${path}\t${at}\n` : `${PREFIX}GET ${path}\n`);
      const head = await this.answer();
      const size = /^SIZE (\d+)$/.exec(head);
      if (!size) {
        if (out && misses < RESUMES && head.startsWith("FAIL the card")) {
          misses++;
          await new Promise((r) => setTimeout(r, RESUME_PAUSE_MS));
          continue;
        }
        throw new LinkError(`${path}: ${head}`);
      }
      if (!out) {
        out = new Uint8Array(Number(size[1]));
        begin?.(out);
      } else if (Number(size[1]) !== out.length) {
        throw new LinkError(`${path}: the file changed while it came`);
      }
      const broke = await this.receive(path, out, at, (n) => {
        at = n;
        misses = 0;
        progress?.(n, out!.length);
      });
      if (broke === null) return out;
      if (misses >= RESUMES) throw new LinkError(`${path}: ${broke}`);
      misses++;
      if (broke.startsWith("FAIL")) await new Promise((r) => setTimeout(r, RESUME_PAUSE_MS));
    }
  }

  // Takes the chunks of a get into `out` from byte `at` on, handing the bytes received after each
  // chunk to `took`. Gets null once the file is whole, or why it broke off. After a damaged chunk
  // the rest of the answer is passed over, so the next command finds the link in step.
  private async receive(path: string, out: Uint8Array, at: number, took: (bytes: number) => void): Promise<string | null> {
    for (;;) {
      const text = await this.answer();
      if (text === `DONE ${out.length}` && at === out.length) return null;
      if (text.startsWith("FAIL the card")) return text;
      const chunk = DATA_LINE.exec(text);
      if (!chunk) throw new LinkError(`${path}: ${text}`);
      const bytes = await this.channel.reader.bytes(Number(chunk[1]), ANSWER_TIMEOUT_MS);
      if (crc32(bytes) !== parseInt(chunk[2], 16)) {
        await this.passAnswer();
        return "a chunk came damaged";
      }
      // A chunk whose place differs from the bytes received follows one that went missing on the
      // way. Older firmware names no place.
      if (chunk[3] !== undefined && Number(chunk[3]) !== at) {
        await this.passAnswer();
        return "a chunk went missing";
      }
      if (at + bytes.length > out.length) throw new LinkError(`${path}: more bytes than the file holds`);
      out.set(bytes, at);
      at += bytes.length;
      took(at);
    }
  }

  // Passes over the rest of a get's answer up to its DONE or its failure, each chunk by its length.
  // Stray bytes may stand ahead of an answer on its line, so an answer is looked for anywhere in it.
  private async passAnswer(): Promise<void> {
    for (;;) {
      const line = await this.channel.reader.line(ANSWER_TIMEOUT_MS);
      const start = line.lastIndexOf(PREFIX);
      if (start < 0) continue;
      const text = line.slice(start + PREFIX.length);
      if (/^DONE \d+$/.test(text) || text.startsWith("FAIL")) return;
      const chunk = DATA_LINE.exec(text);
      if (chunk) await this.channel.reader.bytes(Number(chunk[1]), ANSWER_TIMEOUT_MS);
    }
  }

  // Writes a file onto the card, replacing a file of that path. `progress` takes the bytes on the
  // card after each chunk.
  private async putNow(path: string, data: Uint8Array, progress?: (bytes: number) => void): Promise<void> {
    await this.send(`${PREFIX}PUT ${path} ${data.length}\n`);
    const opened = await this.answer();
    if (data.length === 0) {
      if (opened !== "DONE 0") throw new LinkError(`${path}: ${opened}`);
      return;
    }
    if (opened !== "OPEN") throw new LinkError(`${path}: ${opened}`);
    let at = 0;
    while (at < data.length) {
      const chunk = data.subarray(at, at + CHUNK_BYTES);
      const line = `${PREFIX}DATA ${chunk.length} ${crc32(chunk).toString(16).padStart(8, "0")}\n`;
      let answer = "";
      for (let i = 0; i < RETRIES; i++) {
        await this.send(line, chunk);
        answer = await this.answer();
        if (answer !== "FAIL checksum") break;
      }
      at += chunk.length;
      const wanted = at === data.length ? `DONE ${at}` : `OK ${at}`;
      if (answer !== wanted) throw new LinkError(`${path}: ${answer}`);
      progress?.(at);
    }
  }

  // Gets the entries of a directory of the card, directories first, each by name.
  private async listNow(path: string): Promise<CardEntry[]> {
    await this.send(`${PREFIX}LIST ${path}\n`);
    const out: CardEntry[] = [];
    for (;;) {
      const text = await this.answer();
      const entry = /^ENTRY ([DF]) (\d+) (.+)$/.exec(text);
      if (entry) {
        out.push({ name: entry[3], dir: entry[1] === "D", bytes: Number(entry[2]) });
        continue;
      }
      if (/^END \d+$/.test(text)) break;
      throw new LinkError(`${path}: ${text.replace(/^FAIL /, "")}`);
    }
    return out.sort((a, b) => Number(b.dir) - Number(a.dir) || a.name.localeCompare(b.name));
  }

  // Puts the file `from` in the place of `to`, which it removes first. Fails for a missing file.
  private async moveNow(from: string, to: string): Promise<void> {
    await this.send(`${PREFIX}MOVE ${from}\t${to}\n`);
    const answer = await this.answer();
    if (answer !== "MOVED") throw new LinkError(`${from}: ${answer.replace(/^FAIL /, "")}`);
  }

  // Deletes a file, or a directory that holds no entry. Fails for a missing path, a directory
  // that holds entries and the root.
  private async deleteNow(path: string): Promise<void> {
    await this.send(`${PREFIX}DELETE ${path}\n`);
    const answer = await this.answer();
    if (answer !== "DELETED") throw new LinkError(`${path}: ${answer.replace(/^FAIL /, "")}`);
  }

  // Asks the firmware how each of its resources stands on the card. It reads every resource
  // whole for its checksum, so an answer may take seconds.
  private async checkNow(): Promise<ResourceCheck[]> {
    await this.send(`${PREFIX}CHECK\n`);
    const out: ResourceCheck[] = [];
    for (;;) {
      const answer = await this.answer(CHECK_TIMEOUT_MS);
      if (answer.startsWith("END ")) return out;
      const r = /^RESOURCE (OK|MISSING|OUTDATED) (\/.+)$/.exec(answer);
      if (!r) throw new LinkError(answer.replace(/^FAIL /, ""));
      out.push({ state: r[1] as ResourceState, path: r[2] });
    }
  }
}

// Writes a file onto the card through a part file, so a pulled card or cable never leaves half a
// file in the place of the one it replaces.
export async function upload(link: CardLink, path: string, data: Uint8Array, progress?: (bytes: number) => void): Promise<void> {
  const part = `${path}.part`;
  await link.put(part, data, progress);
  await link.move(part, path);
}

// Gets every file below a directory of the card, each with its path below that directory.
export async function listTree(link: CardLink, dir: string, below = ""): Promise<{ path: string; bytes: number }[]> {
  const out: { path: string; bytes: number }[] = [];
  for (const e of await link.list(dir)) {
    const rel = below ? `${below}/${e.name}` : e.name;
    if (e.dir) out.push(...(await listTree(link, joinPath(dir, e.name), rel)));
    else out.push({ path: rel, bytes: e.bytes });
  }
  return out;
}

// Deletes entries of a directory of the card, a directory with everything below it. `progress`
// takes each path before it goes. Gets how many files went.
export async function deleteEntries(
  link: CardLink,
  dir: string,
  entries: CardEntry[],
  progress?: (path: string) => void,
): Promise<number> {
  let files = 0;
  for (const e of entries) {
    const path = joinPath(dir, e.name);
    if (e.dir) files += await deleteEntries(link, path, await link.list(path), progress);
    else files++;
    progress?.(path);
    await link.delete(path);
  }
  return files;
}

// Writes the machine config onto the card and reads it back. The file goes to a part file first,
// so a pulled card or cable never leaves half a config in its place. The config it replaces stays
// as the backup.
export async function writeConfig(link: CardLink, text: string, progress?: (bytes: number) => void): Promise<void> {
  const data = encoder.encode(text);
  await link.put(CONFIG_PART, data, progress);
  // A missing config reads as empty and leaves no backup.
  if ((await link.get(CONFIG_PATH)).length > 0) await link.move(CONFIG_PATH, CONFIG_BACKUP);
  await link.move(CONFIG_PART, CONFIG_PATH);
  const back = await link.get(CONFIG_PATH);
  if (back.length !== data.length || back.some((b, i) => b !== data[i])) {
    throw new LinkError(`${CONFIG_PATH} reads back different from what was written`);
  }
}
