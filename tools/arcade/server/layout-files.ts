// The dev server's writer of the host's layout files and the built-in games' slides. The Screens
// tab's editor posts a file's text under /layouts/<name>. The writer puts a view's layout into
// firmware/src/resources/views/<name>.yml or the folder of its group below, such as
// in-game/<name>.yml, and a game's slide, named "<id>/<slide>", into
// firmware/src/resources/games/<id>/slides/<slide>.yml. It writes only a file that stands there
// already, with the line ends that file has. The page already holds what it wrote, so
// the file's change reloads nothing. An edit made elsewhere reloads the page.
import { existsSync, readdirSync, readFileSync, writeFileSync } from "node:fs";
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

// Gets the file a layout's name stands for below the resources' folder, null for a name that is
// neither a view's nor a game's slide.
export function layoutFileOf(folder: string, name: string): string | null {
  if (/^[a-z0-9-]+$/.test(name)) {
    const views = join(folder, "views");
    const groups = existsSync(views) ? readdirSync(views, { withFileTypes: true }).filter((e) => e.isDirectory()) : [];
    const places = [views, ...groups.map((e) => join(views, e.name))].map((f) => join(f, `${name}.yml`));
    return places.find((f) => existsSync(f)) ?? places[0];
  }
  const slide = /^([a-z0-9-]+)\/([a-z0-9-]+)$/.exec(name);
  return slide ? join(folder, "games", slide[1], "slides", `${slide[2]}.yml`) : null;
}

// Answers a request under /layouts/, with the files below the resources' folder. Returns false for
// any other path.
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
  const file = layoutFileOf(folder, name);
  if (!file || !existsSync(file)) {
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
