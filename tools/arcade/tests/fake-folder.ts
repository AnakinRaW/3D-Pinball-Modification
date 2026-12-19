// A folder of the computer in memory, as Chrome's and Edge's file system handles give it: a file is
// its bytes, a folder its entries by name. `access` stands for what the browser answers when the page
// asks for access again.
// Node's Blob reads its bytes back, which jsdom's lacks.
import { Blob } from "node:buffer";
import type { LocalDir, LocalFile, LocalHandle } from "../src/link/transfer";

export type Tree = { [name: string]: Uint8Array | Tree };

// a file's bytes, from whichever realm made them: jsdom's encoder and the page's arrays differ
const isFile = (v: Uint8Array | Tree | undefined): v is Uint8Array => v !== undefined && ArrayBuffer.isView(v);
const missing = (name: string) => Object.assign(new Error(`${name} is missing`), { name: "NotFoundError" });

// the folder each handle names, so two handles of one folder are the same entry
const folders = new WeakMap<LocalDir, Tree>();

export function localDir(name: string, tree: Tree, access: { state: PermissionState } = { state: "granted" }): LocalDir {
  const handle = (n: string): LocalHandle => {
    const v = tree[n];
    return isFile(v) ? localFile(n, tree) : localDir(n, v!, access);
  };
  const dir: LocalDir = {
    kind: "directory",
    name,
    async *values() {
      for (const n of Object.keys(tree)) yield handle(n);
    },
    async getDirectoryHandle(n, options) {
      if (!(n in tree) && options?.create) tree[n] = {};
      const v = tree[n];
      if (!v) throw missing(n);
      if (isFile(v)) throw new Error(`${n} is no folder`);
      return localDir(n, v, access);
    },
    async getFileHandle(n, options) {
      if (!(n in tree) && options?.create) tree[n] = new Uint8Array(0);
      if (!isFile(tree[n])) throw missing(n);
      return localFile(n, tree);
    },
    async removeEntry(n) {
      if (!(n in tree)) throw missing(n);
      delete tree[n];
    },
    queryPermission: async () => access.state,
    requestPermission: async () => access.state,
    isSameEntry: async (other) => folders.get(other) === tree,
  };
  folders.set(dir, tree);
  return dir;
}

export function localFile(name: string, parent: Tree): LocalFile {
  return {
    kind: "file",
    name,
    getFile: async () => new Blob([(parent[name] as Uint8Array).slice()]) as unknown as globalThis.Blob,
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
