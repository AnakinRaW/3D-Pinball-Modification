// A fake of the firmware's card service in firmware/src/components/card-service.h, with a card of
// files in memory, for the tests of the link and of the Machine view.
import { ByteReader, crc32, SEND_BYTES, type Channel } from "../src/link/card-link";

export const text = (b: Uint8Array) => new TextDecoder().decode(b);
export const bytes = (s: string) => new TextEncoder().encode(s);

export interface FakeOptions {
  greeting?: boolean; // whether "CARD READY" from the program's start still waits in the port
  card?: boolean; // whether a card answers
  damageChunks?: number; // how many chunks of a PUT arrive with a wrong checksum
  pullAfterBytes?: number; // the bytes a PUT writes before the card is pulled
  version?: string; // the version and build the greeting names, "0.1.0 debug" unless given; "" names none
  // the chunks of every GET, counted across the gets from 0, that arrive damaged, each with stray
  // bytes behind it as a USB buffer sent twice leaves them
  damageGetChunks?: number[];
  // the chunks of every GET, counted the same way, in whose place the card fails the read
  failGetChunks?: number[];
  // the chunks of every GET, counted the same way, that never arrive, line and bytes
  loseGetChunks?: number[];
  // the files the firmware takes from the card, each with the bytes it expects; a seed counts as
  // OK wherever the card holds it
  resources?: { path: string; bytes: Uint8Array; seed?: boolean }[];
}

// The card service, fed the bytes the link writes.
export class FakeProgram implements Channel {
  reader = new ByteReader();
  files = new Map<string, Uint8Array>();
  commands: string[] = [];
  // the directories above every file the card held, which stay once their files are gone
  dirs = new Set<string>();
  restarts = 0;
  // the paths a running game uses, which refuse changes as the firmware's guard does
  guarded = new Set<string>();
  // whether the chunks of a GET name their place in the file, as older firmware does not
  chunkPlaces = true;
  private input = new Uint8Array(0);
  private writing: { path: string; size: number; data: Uint8Array; done: number } | null = null;
  private damaged = 0;
  private getChunks = 0; // the chunks every GET sent or failed so far

  constructor(private readonly options: FakeOptions = {}) {
    if (options.greeting) this.say("CARD READY");
  }

  // Gets the end of a chunk's line that names its place in the file.
  private place(at: number): string {
    return this.chunkPlaces ? ` ${at}` : "";
  }

  private say(line: string, after?: Uint8Array) {
    this.reader.push(bytes(`${line}\n`));
    if (after) this.reader.push(after);
  }

  async write(data: Uint8Array) {
    const joined = new Uint8Array(this.input.length + data.length);
    joined.set(this.input);
    joined.set(data, this.input.length);
    this.input = joined;
    for (;;) {
      const end = this.input.indexOf(10);
      if (end < 0) return;
      const line = text(this.input.subarray(0, end));
      const data = /^CARD DATA (\d+) ([0-9a-f]+)$/.exec(line);
      const need = data ? end + 1 + Number(data[1]) : end + 1;
      if (this.input.length < need) return;
      const chunk = this.input.slice(end + 1, need);
      this.input = this.input.slice(need);
      this.commands.push(line);
      for (const path of this.files.keys()) {
        for (let at = path.indexOf("/", 1); at > 0; at = path.indexOf("/", at + 1)) this.dirs.add(path.slice(0, at));
      }
      this.run(line, data, chunk);
    }
  }

  private run(line: string, data: RegExpExecArray | null, chunk: Uint8Array) {
    const card = this.options.card ?? true;
    const hello = /^CARD HELLO (\S+)$/.exec(line);
    if (hello) return this.say(`CARD HELLO ${hello[1]} ${card ? `READY ${this.options.version ?? "0.1.0 debug"}`.trim() : "FAIL no card answers"}`);
    if (!card) return this.say("CARD FAIL no card answers");
    const put = /^CARD PUT (\/.+) (\d+)$/.exec(line);
    if (put) {
      const size = Number(put[2]);
      if (size === 0) {
        this.files.set(put[1], new Uint8Array(0));
        return this.say("CARD DONE 0");
      }
      this.writing = { path: put[1], size, data: new Uint8Array(size), done: 0 };
      this.files.set(put[1], new Uint8Array(0));
      return this.say("CARD OPEN");
    }
    if (data) {
      const w = this.writing;
      if (!w) return this.say("CARD FAIL no file is being written");
      if (this.damaged < (this.options.damageChunks ?? 0)) {
        this.damaged++;
        return this.say("CARD FAIL checksum");
      }
      if (crc32(chunk) !== parseInt(data[2], 16)) return this.say("CARD FAIL checksum");
      if (this.options.pullAfterBytes !== undefined && w.done + chunk.length > this.options.pullAfterBytes) {
        this.writing = null;
        return this.say("CARD FAIL the card did not take the chunk");
      }
      w.data.set(chunk, w.done);
      w.done += chunk.length;
      this.files.set(w.path, w.data.slice(0, w.done));
      if (w.done < w.size) return this.say(`CARD OK ${w.done}`);
      this.writing = null;
      return this.say(`CARD DONE ${w.done}`);
    }
    const get = /^CARD GET (\/[^\t]+)(?:\t(\d+))?$/.exec(line);
    if (get) {
      // A missing file reads as empty. A start past the end starts at it.
      const file = this.files.get(get[1]) ?? new Uint8Array(0);
      this.say(`CARD SIZE ${file.length}`);
      for (let at = Math.min(Number(get[2] ?? 0), file.length); at < file.length; at += SEND_BYTES) {
        const n = this.getChunks++;
        if (this.options.failGetChunks?.includes(n)) return this.say("CARD FAIL the card did not give the file");
        const part = file.subarray(at, at + SEND_BYTES);
        const crc = crc32(part).toString(16).padStart(8, "0");
        if (this.options.loseGetChunks?.includes(n)) continue;
        if (this.options.damageGetChunks?.includes(n)) {
          const damaged = part.slice();
          damaged[0] ^= 0xff;
          this.say(`CARD DATA ${part.length} ${crc}${this.place(at)}`, damaged);
          this.reader.push(part.subarray(0, Math.min(100, part.length)).map((b) => (b === 10 ? 11 : b)));
          continue;
        }
        this.say(`CARD DATA ${part.length} ${crc}${this.place(at)}`, part);
      }
      return this.say(`CARD DONE ${file.length}`);
    }
    const move = /^CARD MOVE (\/[^\t]+)\t(\/[^\t]+)$/.exec(line);
    if (move) {
      const file = this.files.get(move[1]);
      if (!file) return this.say("CARD FAIL the file does not move");
      this.files.delete(move[1]);
      this.files.set(move[2], file);
      return this.say("CARD MOVED");
    }
    const list = /^CARD LIST (\/.*)$/.exec(line);
    if (list) {
      if (this.dirs.has(list[1]) && ![...this.files.keys()].some((p) => p.startsWith(`${list[1]}/`))) {
        return this.say("CARD END 0");
      }
      const dir = list[1].endsWith("/") ? list[1] : `${list[1]}/`;
      const entries = new Map<string, number | null>(); // a file's size, null for a directory
      for (const [path, file] of this.files) {
        if (!path.startsWith(dir)) continue;
        const rest = path.slice(dir.length).split("/");
        entries.set(rest[0], rest.length > 1 ? null : file.length);
      }
      if (entries.size === 0 && dir !== "/") return this.say("CARD FAIL no such directory");
      for (const [name, size] of entries) this.say(`CARD ENTRY ${size === null ? "D 0" : `F ${size}`} ${name}`);
      return this.say(`CARD END ${entries.size}`);
    }
    const del = /^CARD DELETE (\/.*)$/.exec(line);
    if (del) {
      const path = del[1];
      if (path === "/") return this.say("CARD FAIL the root stays");
      if (this.guarded.has(path)) return this.say("CARD FAIL the running game uses the path");
      if (this.files.delete(path)) return this.say("CARD DELETED");
      const below = [...this.files.keys()].some((p) => p.startsWith(`${path}/`));
      if (below || !this.dirs.delete(path)) return this.say("CARD FAIL the path does not go");
      return this.say("CARD DELETED");
    }
    if (line === "CARD CHECK") {
      for (const r of this.options.resources ?? []) {
        const file = this.files.get(r.path);
        const same = !!file && file.length === r.bytes.length && file.every((b, i) => b === r.bytes[i]);
        this.say(`CARD RESOURCE ${!file || file.length === 0 ? "MISSING" : r.seed || same ? "OK" : "OUTDATED"} ${r.path}`);
      }
      return this.say(`CARD END ${this.options.resources?.length ?? 0}`);
    }
    if (line === "CARD RESTART") {
      this.restarts++;
      return this.say("CARD RESTARTING");
    }
    this.say("CARD FAIL unknown command");
  }
}

