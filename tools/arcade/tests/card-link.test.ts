// Runs the link to the firmware's card service against the fake of fake-program.ts.
import { describe, expect, it } from "vitest";
import {
  ByteReader,
  CardLink,
  CHUNK_BYTES,
  SEND_BYTES,
  CONFIG_BACKUP,
  CONFIG_PART,
  CONFIG_PATH,
  crc32,
  deleteEntries,
  LinkError,
  listTree,
  upload,
  writeConfig,
} from "../src/link/card-link";
import { bytes, FakeProgram, text } from "./fake-program";

const large = (n: number) => Uint8Array.from({ length: n }, (_, i) => (i * 7 + 3) & 0xff);

describe("crc32", () => {
  it("gives the checksum of zlib.crc32()", () => {
    // zlib.crc32(b"123456789") is the check value of CRC-32
    expect(crc32(bytes("123456789"))).toBe(0xcbf43926);
  });
});

describe("hello", () => {
  it("passes over the greeting the program sent at its start", async () => {
    const program = new FakeProgram({ greeting: true });
    const link = new CardLink(program);
    await link.hello();
    // the next answer belongs to the next command, not to the old greeting
    program.files.set("/a", bytes("x"));
    expect(text(await link.get("/a"))).toBe("x");
  });

  it("gets the firmware's version and build, and nothing from a firmware that names none", async () => {
    expect(await new CardLink(new FakeProgram()).hello()).toBe("0.1.0 debug");
    expect(await new CardLink(new FakeProgram({ version: "" })).hello()).toBe("");
  });

  it("fails without a card, naming the reason", async () => {
    const link = new CardLink(new FakeProgram({ card: false }));
    await expect(link.hello()).rejects.toThrow("no card answers");
  });

  it("passes over lines that are no answer of the program", async () => {
    const program = new FakeProgram();
    program.reader.push(bytes("73021 D some debug line\n"));
    await new CardLink(program).hello();
  });
});

describe("get", () => {
  it("reads a file of several chunks", async () => {
    const program = new FakeProgram();
    const file = large(SEND_BYTES * 2 + 17);
    program.files.set("/log-a.txt", file);
    expect(await new CardLink(program).get("/log-a.txt")).toEqual(file);
  });

  it("tells the bytes received after each chunk", async () => {
    const program = new FakeProgram();
    const file = large(SEND_BYTES * 2 + 17);
    program.files.set("/replays/a-000001.run.json", file);
    const link = new CardLink(program);
    const steps: [number, number][] = [];
    expect(await link.get("/replays/a-000001.run.json", { progress: (b, t) => steps.push([b, t]) })).toEqual(file);
    expect(steps).toEqual([
      [SEND_BYTES, file.length],
      [SEND_BYTES * 2, file.length],
      [file.length, file.length],
    ]);
  });

  it("hands over the buffer the file arrives in before its first chunk", async () => {
    const program = new FakeProgram();
    const file = large(SEND_BYTES + 5);
    program.files.set("/video/a.rgb", file);
    const seen: number[] = [];
    let buffer: Uint8Array | null = null;
    const got = await new CardLink(program).get("/video/a.rgb", {
      begin: (b) => {
        buffer = b;
        seen.push(-1);
      },
      progress: (n) => seen.push(n),
    });
    expect(buffer).toBe(got);
    expect(seen).toEqual([-1, SEND_BYTES, SEND_BYTES + 5]);
  });

  it("takes a file up again after a damaged chunk, past the stray bytes, and after a failed read", async () => {
    // The first get sends chunks 0 to 4, the second from its second chunk on chunks 5 to 8.
    const program = new FakeProgram({ damageGetChunks: [1], failGetChunks: [7] });
    const file = large(SEND_BYTES * 4 + 9);
    program.files.set("/video/a.rgb", file);
    const link = new CardLink(program);
    expect(await link.get("/video/a.rgb")).toEqual(file);
    expect(program.commands.filter((c) => c.startsWith("CARD GET"))).toEqual([
      "CARD GET /video/a.rgb",
      `CARD GET /video/a.rgb\t${SEND_BYTES}`,
      `CARD GET /video/a.rgb\t${SEND_BYTES * 3}`,
    ]);
    // The link is in step for the next command.
    expect(await link.list("/video")).toEqual([{ name: "a.rgb", dir: false, bytes: file.length }]);
  });

  it("takes a file up again from the bytes it has after a chunk that went missing", async () => {
    // The first get loses chunk 2, so chunk 3 names a place past the bytes received.
    const program = new FakeProgram({ loseGetChunks: [2] });
    const file = large(SEND_BYTES * 5 + 9);
    program.files.set("/video/a.rgb", file);
    const link = new CardLink(program);
    expect(await link.get("/video/a.rgb")).toEqual(file);
    expect(program.commands.filter((c) => c.startsWith("CARD GET"))).toEqual([
      "CARD GET /video/a.rgb",
      `CARD GET /video/a.rgb\t${SEND_BYTES * 2}`,
    ]);
    expect(await link.list("/video")).toEqual([{ name: "a.rgb", dir: false, bytes: file.length }]);
  });

  it("takes the chunks of firmware that names no place", async () => {
    const program = new FakeProgram();
    const file = large(SEND_BYTES * 2 + 3);
    program.files.set("/a.bin", file);
    program.chunkPlaces = false;
    expect(await new CardLink(program).get("/a.bin")).toEqual(file);
  });

  it("gives up once the file breaks off again and again at the same chunk", async () => {
    // Each get from the second chunk on sends two chunks, the first of them damaged.
    const program = new FakeProgram({ damageGetChunks: [1, 3, 5, 7] });
    program.files.set("/video/a.rgb", large(SEND_BYTES * 3));
    await expect(new CardLink(program).get("/video/a.rgb")).rejects.toThrow("/video/a.rgb: a chunk came damaged");
  });

  it("gets an empty file for a file the card does not hold", async () => {
    expect(await new CardLink(new FakeProgram()).get("/config.yml")).toEqual(new Uint8Array(0));
  });

  it("reads an empty file", async () => {
    const program = new FakeProgram();
    program.files.set("/empty", new Uint8Array(0));
    expect(await new CardLink(program).get("/empty")).toEqual(new Uint8Array(0));
  });
});

describe("put", () => {
  it("writes a file of several chunks and reports the bytes on the card", async () => {
    const program = new FakeProgram();
    const file = large(CHUNK_BYTES * 3 + 1);
    const seen: number[] = [];
    await new CardLink(program).put("/games/x/video/a.rgb", file, (n) => seen.push(n));
    expect(program.files.get("/games/x/video/a.rgb")).toEqual(file);
    expect(seen).toEqual([CHUNK_BYTES, CHUNK_BYTES * 2, CHUNK_BYTES * 3, CHUNK_BYTES * 3 + 1]);
  });

  it("sends a chunk again after a checksum failure", async () => {
    const program = new FakeProgram({ damageChunks: 2 });
    await new CardLink(program).put("/a", bytes("hello"));
    expect(text(program.files.get("/a")!)).toBe("hello");
    expect(program.commands.filter((c) => c.startsWith("CARD DATA"))).toHaveLength(3);
  });

  it("gives up after three checksum failures of one chunk", async () => {
    const program = new FakeProgram({ damageChunks: 3 });
    await expect(new CardLink(program).put("/a", bytes("hello"))).rejects.toThrow(LinkError);
  });

  it("writes an empty file", async () => {
    const program = new FakeProgram();
    await new CardLink(program).put("/a", new Uint8Array(0));
    expect(program.files.get("/a")).toEqual(new Uint8Array(0));
  });
});

describe("writeConfig", () => {
  it("replaces the config and keeps the old one as the backup", async () => {
    const program = new FakeProgram();
    program.files.set(CONFIG_PATH, bytes("servo:\n  end_deg: 40\n"));
    await writeConfig(new CardLink(program), "servo:\n  end_deg: 35\n");
    expect(text(program.files.get(CONFIG_PATH)!)).toBe("servo:\n  end_deg: 35\n");
    expect(text(program.files.get(CONFIG_BACKUP)!)).toBe("servo:\n  end_deg: 40\n");
    expect(program.files.has(CONFIG_PART)).toBe(false);
  });

  it("writes a config onto a card that holds none", async () => {
    const program = new FakeProgram();
    await writeConfig(new CardLink(program), "audio:\n  music_volume: 0.5\n");
    expect(text(program.files.get(CONFIG_PATH)!)).toBe("audio:\n  music_volume: 0.5\n");
    expect(program.files.has(CONFIG_BACKUP)).toBe(false);
  });

  it("leaves the config in place when the card is pulled during the write", async () => {
    const program = new FakeProgram({ pullAfterBytes: CHUNK_BYTES });
    const old = bytes("servo:\n  end_deg: 40\n");
    program.files.set(CONFIG_PATH, old);
    const config = `# ${"x".repeat(CHUNK_BYTES)}\nservo:\n  end_deg: 35\n`;
    await expect(writeConfig(new CardLink(program), config)).rejects.toThrow(LinkError);
    expect(program.files.get(CONFIG_PATH)).toEqual(old);
    expect(program.files.has(CONFIG_BACKUP)).toBe(false);
  });

  it("fails where the config reads back different", async () => {
    const program = new FakeProgram();
    const link = new CardLink(program);
    const get = link.get.bind(link);
    link.get = async (path) => {
      const read = await get(path);
      return path === CONFIG_PATH && read.length > 0 ? Uint8Array.from(read, (b, i) => (i === 0 ? b ^ 1 : b)) : read;
    };
    await expect(writeConfig(link, "a: 1\n")).rejects.toThrow("reads back different");
  });
});

describe("move and restart", () => {
  it("fails to move a file the card does not hold, naming the reason", async () => {
    await expect(new CardLink(new FakeProgram()).move("/gone", "/a")).rejects.toThrow("the file does not move");
  });

  it("restarts the machine", async () => {
    const program = new FakeProgram();
    await new CardLink(program).restart();
    expect(program.restarts).toBe(1);
  });
});

describe("ByteReader", () => {
  it("fails in time when the Teensy says nothing", async () => {
    await expect(new ByteReader().line(20)).rejects.toThrow("did not answer in time");
  });

  it("fails at once when the port closes", async () => {
    const reader = new ByteReader();
    const waiting = reader.line(10000);
    reader.close();
    await expect(waiting).rejects.toThrow("went away");
  });
});

describe("list", () => {
  it("names the directories first, then the files, each with its size", async () => {
    const program = new FakeProgram();
    program.files.set("/config.yml", bytes("a: 1\n"));
    program.files.set("/games/star/game.yml", bytes("format: 1\n"));
    program.files.set("/log-a.txt", bytes("0 I logger file 1\n"));
    expect(await new CardLink(program).list("/")).toEqual([
      { name: "games", dir: true, bytes: 0 },
      { name: "config.yml", dir: false, bytes: 5 },
      { name: "log-a.txt", dir: false, bytes: 18 },
    ]);
  });

  it("fails for a directory the card does not hold", async () => {
    await expect(new CardLink(new FakeProgram()).list("/games")).rejects.toThrow("no such directory");
  });

  it("finds every file below a directory with its path below it", async () => {
    const program = new FakeProgram();
    program.files.set("/games/star/game.yml", bytes("format: 1\n"));
    program.files.set("/games/star/audio/jackpot.wav", large(100));
    expect(await listTree(new CardLink(program), "/games")).toEqual([
      { path: "star/audio/jackpot.wav", bytes: 100 },
      { path: "star/game.yml", bytes: 10 },
    ]);
  });
});

describe("upload", () => {
  it("writes a file whose name holds spaces through a part file", async () => {
    const program = new FakeProgram();
    await upload(new CardLink(program), "/video/my clip.rgb", large(10));
    expect(program.files.get("/video/my clip.rgb")).toEqual(large(10));
    expect(program.files.has("/video/my clip.rgb.part")).toBe(false);
    expect(program.commands).toContain("CARD MOVE /video/my clip.rgb.part\t/video/my clip.rgb");
  });

  it("leaves the old file in place when the card is pulled", async () => {
    const program = new FakeProgram({ pullAfterBytes: CHUNK_BYTES });
    program.files.set("/a.wav", bytes("old"));
    await expect(upload(new CardLink(program), "/a.wav", large(CHUNK_BYTES * 2))).rejects.toThrow(LinkError);
    expect(text(program.files.get("/a.wav")!)).toBe("old");
  });
});

describe("delete", () => {
  it("deletes a file and a folder with everything below it", async () => {
    const program = new FakeProgram();
    program.files.set("/games/star/game.yml", bytes("format: 1\n"));
    program.files.set("/games/star/audio/jackpot.wav", bytes("RIFF"));
    program.files.set("/log-b.txt", bytes("x"));
    program.files.set("/config.yml", bytes("a: 1\n"));
    const link = new CardLink(program);
    const entries = (await link.list("/")).filter((e) => e.name === "games" || e.name === "log-b.txt");
    const gone: string[] = [];
    expect(await deleteEntries(link, "/", entries, (p) => gone.push(p))).toBe(3);
    expect([...program.files.keys()]).toEqual(["/config.yml"]);
    expect(await link.list("/")).toEqual([{ name: "config.yml", dir: false, bytes: 5 }]);
    expect(gone).toEqual(["/games/star/audio/jackpot.wav", "/games/star/audio", "/games/star/game.yml", "/games/star", "/games", "/log-b.txt"]);
  });

  it("fails for the root and for a missing path, naming the reason", async () => {
    const link = new CardLink(new FakeProgram());
    await expect(link.delete("/")).rejects.toThrow("the root stays");
    await expect(link.delete("/gone")).rejects.toThrow("the path does not go");
  });
});

describe("one command at a time", () => {
  it("keeps the answers of two commands started together apart", async () => {
    const program = new FakeProgram();
    program.files.set("/log-a.txt", large(CHUNK_BYTES + 5));
    program.files.set("/games/star/game.yml", bytes("format: 1\n"));
    const link = new CardLink(program);
    const [entries, file] = await Promise.all([link.list("/"), link.get("/log-a.txt")]);
    expect(entries.map((e) => e.name)).toEqual(["games", "log-a.txt"]);
    expect(file).toEqual(large(CHUNK_BYTES + 5));
  });
});
