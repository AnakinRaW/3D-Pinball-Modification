// Copies between a fake folder of the computer and the fake maintenance program's card.
import { describe, expect, it } from "vitest";
import { CardLink } from "../src/link/card-link";
import { copyFromCard, copyToCard, type LocalDir, type LocalFile, type LocalHandle } from "../src/link/transfer";
import { bytes, FakeProgram, text } from "./fake-program";

// A folder of the computer in memory: a file is its bytes, a folder its entries by name.
type Tree = { [name: string]: Uint8Array | Tree };

function localDir(name: string, tree: Tree): LocalDir {
  const handle = (n: string): LocalHandle => {
    const v = tree[n];
    return v instanceof Uint8Array ? localFile(n, tree) : localDir(n, v);
  };
  return {
    kind: "directory",
    name,
    async *values() {
      for (const n of Object.keys(tree)) yield handle(n);
    },
    async getDirectoryHandle(n, options) {
      if (!(n in tree) && options?.create) tree[n] = {};
      const v = tree[n];
      if (!v || v instanceof Uint8Array) throw new Error(`${n} is no folder`);
      return localDir(n, v);
    },
    async getFileHandle(n, options) {
      if (!(n in tree) && options?.create) tree[n] = new Uint8Array(0);
      return localFile(n, tree);
    },
  };
}

function localFile(name: string, parent: Tree): LocalFile {
  return {
    kind: "file",
    name,
    getFile: async () => new Blob([(parent[name] as Uint8Array).slice().buffer]),
    createWritable: async () => {
      let data = new Uint8Array(0);
      return {
        write: async (d: Uint8Array) => {
          data = d.slice();
        },
        close: async () => {
          parent[name] = data;
        },
      };
    },
  };
}

const none = () => {};

describe("copyToCard", () => {
  it("writes files and folders into the card's directory with their paths", async () => {
    const program = new FakeProgram();
    const folder = localDir("pick", {
      star: { "game.yml": bytes("format: 1\n"), audio: { "jackpot.wav": bytes("RIFF") } },
      "notes.txt": bytes("hi"),
    });
    const handles: LocalHandle[] = [];
    for await (const h of folder.values()) handles.push(h);
    const written = await copyToCard(new CardLink(program), "/games", handles, none);
    expect(written.sort()).toEqual(["/games/notes.txt", "/games/star/audio/jackpot.wav", "/games/star/game.yml"]);
    expect(text(program.files.get("/games/star/audio/jackpot.wav")!)).toBe("RIFF");
  });

  it("reports the bytes done of the bytes of every file", async () => {
    const program = new FakeProgram();
    const folder = localDir("pick", { a: bytes("12345"), b: bytes("123") });
    const seen: [number, number][] = [];
    const handles: LocalHandle[] = [];
    for await (const h of folder.values()) handles.push(h);
    await copyToCard(new CardLink(program), "/", handles, (_, done, total) => seen.push([done, total]));
    expect(seen.at(-1)).toEqual([8, 8]);
  });

  it("writes nothing that the refusal names, and says why", async () => {
    const program = new FakeProgram();
    const folder = localDir("pick", { "config.yml": bytes("- 1\n") });
    const handles: LocalHandle[] = [];
    for await (const h of folder.values()) handles.push(h);
    const refuse = (path: string) => (path === "/config.yml" ? "broken" : null);
    await expect(copyToCard(new CardLink(program), "/", handles, none, refuse)).rejects.toThrow("/config.yml: broken");
    expect(program.files.has("/config.yml")).toBe(false);
  });
});

describe("copyFromCard", () => {
  it("writes files and directories of the card into the folder with their paths", async () => {
    const program = new FakeProgram();
    program.files.set("/games/star/game.yml", bytes("format: 1\n"));
    program.files.set("/games/star/audio/jackpot.wav", bytes("RIFF"));
    program.files.set("/log-a.txt", bytes("0 I logger file 1\n"));
    const link = new CardLink(program);
    const tree: Tree = {};
    const written = await copyFromCard(link, "/", (await link.list("/")).filter((e) => e.name !== "config.yml"), localDir("out", tree), none);
    expect(written.sort()).toEqual(["games/star/audio/jackpot.wav", "games/star/game.yml", "log-a.txt"]);
    const star = (tree.games as Tree).star as Tree;
    expect(text(star["game.yml"] as Uint8Array)).toBe("format: 1\n");
    expect(text((star.audio as Tree)["jackpot.wav"] as Uint8Array)).toBe("RIFF");
    expect(text(tree["log-a.txt"] as Uint8Array)).toBe("0 I logger file 1\n");
  });
});
