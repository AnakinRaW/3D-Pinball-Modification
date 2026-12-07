// The dev server's writer of the LED places. The Lights tab's place editor posts the file's text under
// /led-places, and the writer puts it into tools/arcade/config/led-places.json. The page already holds
// what it wrote, so the file's change reloads nothing. An edit made elsewhere reloads the page.
import { writeFileSync } from "node:fs";
import type { IncomingMessage, ServerResponse } from "node:http";
import { resolve } from "node:path";
import type { Plugin } from "vite";

export const PLACES_PATH = "/led-places";
// the longest file the writer takes, far more than the anchors of every strip need
export const LONGEST_PLACES = 64 * 1024;

type Next = (error?: unknown) => void;

let written = false; // whether the writer wrote the file last, which the page holds already
const keyOf = (file: string) => resolve(file).replace(/\\/g, "/").toLowerCase();

// Answers a POST to /led-places with the file's text, which has to be JSON. Returns false for any other
// request.
export function writePlaces(file: string, request: IncomingMessage, response: ServerResponse): boolean {
  if (request.url !== PLACES_PATH || request.method !== "POST") return false;
  const answer = (status: number, text: string) => {
    response.statusCode = status;
    response.setHeader("Content-Type", "text/plain; charset=utf-8");
    response.end(text);
  };
  const chunks: Buffer[] = [];
  let bytes = 0;
  request.on("data", (chunk: Buffer) => {
    bytes += chunk.length;
    if (bytes <= LONGEST_PLACES) chunks.push(chunk);
  });
  request.on("end", () => {
    if (bytes > LONGEST_PLACES) {
      answer(413, `led-places.json is longer than ${LONGEST_PLACES} bytes`);
      return;
    }
    const text = Buffer.concat(chunks).toString("utf8").replace(/\r\n?/g, "\n");
    try {
      JSON.parse(text);
    } catch (error) {
      answer(400, `led-places.json is no JSON: ${error instanceof Error ? error.message : String(error)}`);
      return;
    }
    written = true;
    writeFileSync(file, text);
    answer(200, `led-places.json written, ${text.length} characters`);
  });
  return true;
}

export function ledPlaces(file: string): Plugin {
  return {
    name: "led-places",
    configureServer(server) {
      server.middlewares.use((request: IncomingMessage, response: ServerResponse, next: Next) => {
        if (!writePlaces(file, request, response)) next();
      });
    },
    handleHotUpdate({ file: changed }) {
      if (written && keyOf(changed) === keyOf(file)) {
        written = false;
        return [];
      }
    },
  };
}
