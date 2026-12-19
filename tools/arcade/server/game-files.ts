// The dev server's writer of the repository's games. The Studio posts a file of a game under
// /game-files/<id>/<path>, and the writer puts it into games/<id>/<path>, with the folders it needs.
// A DELETE under the same path removes the file. A text file keeps the line ends the file had. The
// page already holds what it wrote, so the change of a file it wrote reloads nothing.
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import type { IncomingMessage, ServerResponse } from "node:http";
import { dirname, join, resolve } from "node:path";
import type { Plugin } from "vite";

export const GAME_FILES_PATH = "/game-files/";
// the longest file the writer takes: a sound of a few seconds, and every text file of a game
export const LONGEST_GAME_FILE = 8 * 1024 * 1024;
// the longest video, about a minute in full screen at 25 frames of 153.6 KB a second
export const LONGEST_GAME_VIDEO = 256 * 1024 * 1024;

// a game's folder, as games-view's choice names it
const ID = /^[a-z0-9][a-z0-9-]*$/;
// the files a game holds, by their paths inside its folder, as game-files.md lays them out
const PATHS = [
  /^game\.yml$/,
  /^thumbnail\.(?:png|jpe?g|webp|img)$/,
  /^(?:modes|slides|templates)\/[a-z0-9_-]+\.yml$/,
  /^lights\/[a-z0-9_-]+\.lights$/,
  /^audio\/[a-z0-9_.-]+\.wav$/,
  /^pictures\/[a-z0-9_.-]+\.(?:png|img)$/,
  /^video\/[a-z0-9_.-]+\.rgb$/,
];
const TEXT = /\.(?:yml|lights)$/;

type Next = (error?: unknown) => void;

// the files the writer wrote, which the page holds already
const written = new Set<string>();
const keyOf = (file: string) => resolve(file).replace(/\\/g, "/").toLowerCase();

// Gets the game's id and the path inside its folder of a request's URL, or null where the URL names
// no file a game may hold.
export function gameFileOf(url: string): { id: string; path: string } | null {
  if (!url.startsWith(GAME_FILES_PATH)) return null;
  const rest = decodeURIComponent(url.slice(GAME_FILES_PATH.length).split("?")[0]!);
  const slash = rest.indexOf("/");
  if (slash < 0) return null;
  const id = rest.slice(0, slash);
  const path = rest.slice(slash + 1);
  return ID.test(id) && PATHS.some((p) => p.test(path)) ? { id, path } : null;
}

// Answers a POST or a DELETE under /game-files/. Returns false for any other request.
export function writeGameFile(folder: string, request: IncomingMessage, response: ServerResponse): boolean {
  const url = request.url ?? "";
  if (!url.startsWith(GAME_FILES_PATH) || (request.method !== "POST" && request.method !== "DELETE")) return false;
  const answer = (status: number, text: string) => {
    response.statusCode = status;
    response.setHeader("Content-Type", "text/plain; charset=utf-8");
    response.end(text);
  };
  const named = gameFileOf(url);
  if (!named) {
    answer(404, `no game's file lies at ${url.slice(GAME_FILES_PATH.length)}`);
    return true;
  }
  const file = join(folder, named.id, named.path);
  const shown = `games/${named.id}/${named.path}`;
  if (request.method === "DELETE") {
    if (existsSync(file)) {
      written.add(keyOf(file));
      rmSync(file);
    }
    answer(200, `${shown} removed`);
    return true;
  }
  const longest = named.path.startsWith("video/") ? LONGEST_GAME_VIDEO : LONGEST_GAME_FILE;
  const chunks: Buffer[] = [];
  let bytes = 0;
  request.on("data", (chunk: Buffer) => {
    bytes += chunk.length;
    if (bytes <= longest) chunks.push(chunk);
  });
  request.on("end", () => {
    if (bytes > longest) {
      answer(413, `${shown} is longer than ${longest} bytes`);
      return;
    }
    const body = Buffer.concat(chunks);
    mkdirSync(dirname(file), { recursive: true });
    written.add(keyOf(file));
    if (TEXT.test(named.path)) {
      const text = body.toString("utf8").replace(/\r\n?/g, "\n");
      const crlf = existsSync(file) && readFileSync(file, "utf8").includes("\r\n");
      writeFileSync(file, crlf ? text.replace(/\n/g, "\r\n") : text);
    } else {
      writeFileSync(file, body);
    }
    answer(200, `${shown} written`);
  });
  return true;
}

export function gameFiles(folder: string): Plugin {
  return {
    name: "game-files",
    configureServer(server) {
      server.middlewares.use((request: IncomingMessage, response: ServerResponse, next: Next) => {
        if (!writeGameFile(folder, request, response)) next();
      });
    },
    handleHotUpdate({ file }) {
      if (written.delete(keyOf(file))) return [];
    },
  };
}
