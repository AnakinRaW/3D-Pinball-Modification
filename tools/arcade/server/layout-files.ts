// The dev server's writer of the host's layout files. The Screens tab's editor posts a file's text
// under /layouts/<name>, and the writer puts it into firmware/src/resources/views/<name>.yml, a file that
// stands there already, with the line ends that file has. The page already holds what it wrote, so
// the file's change reloads nothing. An edit made elsewhere reloads the page.
import { existsSync, readFileSync, writeFileSync } from "node:fs";
import type { IncomingMessage, ServerResponse } from "node:http";
import { join, resolve } from "node:path";
import type { Plugin } from "vite";

export const LAYOUT_PATH = "/layouts/";
// the longest file the writer takes, larger than the layout reader's room for the file's tree
export const LONGEST_LAYOUT = 64 * 1024;

type Next = (error?: unknown) => void;

// the files the writer wrote, which the page holds already
const written = new Set<string>();
const keyOf = (file: string) => resolve(file).replace(/\\/g, "/").toLowerCase();

// Answers a request under /layouts/. Returns false for any other path.
export function writeLayout(folder: string, request: IncomingMessage, response: ServerResponse): boolean {
  const url = request.url ?? "";
  if (!url.startsWith(LAYOUT_PATH)) return false;
  const answer = (status: number, text: string) => {
    response.statusCode = status;
    response.setHeader("Content-Type", "text/plain; charset=utf-8");
    response.end(text);
  };
  const name = decodeURIComponent(url.slice(LAYOUT_PATH.length));
  if (request.method !== "POST") {
    answer(405, "a layout file is written with POST");
    return true;
  }
  const file = join(folder, `${name}.yml`);
  if (!/^[a-z0-9-]+$/.test(name) || !existsSync(file)) {
    answer(404, `no layout file is called ${name}`);
    return true;
  }
  const chunks: Buffer[] = [];
  let bytes = 0;
  request.on("data", (chunk: Buffer) => {
    bytes += chunk.length;
    if (bytes <= LONGEST_LAYOUT) chunks.push(chunk);
  });
  request.on("end", () => {
    if (bytes > LONGEST_LAYOUT) {
      answer(413, `${name}.yml is longer than ${LONGEST_LAYOUT} bytes`);
      return;
    }
    const text = Buffer.concat(chunks).toString("utf8").replace(/\r\n?/g, "\n");
    const crlf = readFileSync(file, "utf8").includes("\r\n");
    written.add(keyOf(file));
    writeFileSync(file, crlf ? text.replace(/\n/g, "\r\n") : text);
    answer(200, `${name}.yml written, ${text.length} characters`);
  });
  return true;
}

export function layoutFiles(folder: string): Plugin {
  return {
    name: "layout-files",
    configureServer(server) {
      server.middlewares.use((request: IncomingMessage, response: ServerResponse, next: Next) => {
        if (!writeLayout(folder, request, response)) next();
      });
    },
    handleHotUpdate({ file }) {
      if (written.delete(keyOf(file))) return [];
    },
  };
}
