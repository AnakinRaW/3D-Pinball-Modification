// The dev server's writer of the light shows. The Lights tab posts a show's text under
// /lights/<name>, and the writer puts it into tools/arcade/lights/<name>.lights, a file that stands
// there already, with the line ends that file has. The page already holds what it wrote, so the
// file's change reloads nothing. An edit made elsewhere reloads the page.
import { existsSync, readFileSync, writeFileSync } from "node:fs";
import type { IncomingMessage, ServerResponse } from "node:http";
import { join, resolve } from "node:path";
import type { Plugin } from "vite";

export const LIGHTS_PATH = "/lights/";
// the longest file the writer takes, larger than the show player's room for a file's tree
export const LONGEST_SHOW = 64 * 1024;

type Next = (error?: unknown) => void;

// the files the writer wrote, which the page holds already
const written = new Set<string>();
const keyOf = (file: string) => resolve(file).replace(/\\/g, "/").toLowerCase();

// Answers a POST under /lights/. Returns false for any other request, since the page reads the same
// files with GET under the same path.
export function writeShow(folder: string, request: IncomingMessage, response: ServerResponse): boolean {
  const url = request.url ?? "";
  if (!url.startsWith(LIGHTS_PATH) || request.method !== "POST") return false;
  const answer = (status: number, text: string) => {
    response.statusCode = status;
    response.setHeader("Content-Type", "text/plain; charset=utf-8");
    response.end(text);
  };
  const name = decodeURIComponent(url.slice(LIGHTS_PATH.length));
  const file = join(folder, `${name}.lights`);
  if (!/^[a-z0-9-]+$/.test(name) || !existsSync(file)) {
    answer(404, `no show's file is called ${name}`);
    return true;
  }
  const chunks: Buffer[] = [];
  let bytes = 0;
  request.on("data", (chunk: Buffer) => {
    bytes += chunk.length;
    if (bytes <= LONGEST_SHOW) chunks.push(chunk);
  });
  request.on("end", () => {
    if (bytes > LONGEST_SHOW) {
      answer(413, `${name}.lights is longer than ${LONGEST_SHOW} bytes`);
      return;
    }
    const text = Buffer.concat(chunks).toString("utf8").replace(/\r\n?/g, "\n");
    const crlf = readFileSync(file, "utf8").includes("\r\n");
    written.add(keyOf(file));
    writeFileSync(file, crlf ? text.replace(/\n/g, "\r\n") : text);
    answer(200, `${name}.lights written, ${text.length} characters`);
  });
  return true;
}

export function lightFiles(folder: string): Plugin {
  return {
    name: "light-files",
    configureServer(server) {
      server.middlewares.use((request: IncomingMessage, response: ServerResponse, next: Next) => {
        if (!writeShow(folder, request, response)) next();
      });
    },
    handleHotUpdate({ file }) {
      if (written.delete(keyOf(file))) return [];
    },
  };
}
