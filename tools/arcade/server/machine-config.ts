// The dev server's writer of the machine config. The Machine view posts the text of its config pages
// under /machine-config, and the writer puts it into firmware/src/resources/config.yml with the line
// ends that file has. The page already holds what it wrote, so the file's change reloads nothing. An
// edit made elsewhere reloads the page.
import { readFileSync, writeFileSync } from "node:fs";
import type { IncomingMessage, ServerResponse } from "node:http";
import { resolve } from "node:path";
import type { Plugin } from "vite";
import { parse } from "yaml";

export const MACHINE_CONFIG_PATH = "/machine-config";
// the longest file the writer takes, far more than the firmware's config reader holds
export const LONGEST_CONFIG = 64 * 1024;

type Next = (error?: unknown) => void;

let written = false; // whether the writer wrote the file last, which the page holds already
const keyOf = (file: string) => resolve(file).replace(/\\/g, "/").toLowerCase();

// Answers a POST to /machine-config with the file's text, which has to be YAML that holds lamps.
// Returns false for any other request.
export function writeMachineConfig(file: string, request: IncomingMessage, response: ServerResponse): boolean {
  if (request.url !== MACHINE_CONFIG_PATH || request.method !== "POST") return false;
  const answer = (status: number, text: string) => {
    response.statusCode = status;
    response.setHeader("Content-Type", "text/plain; charset=utf-8");
    response.end(text);
  };
  const chunks: Buffer[] = [];
  let bytes = 0;
  request.on("data", (chunk: Buffer) => {
    bytes += chunk.length;
    if (bytes <= LONGEST_CONFIG) chunks.push(chunk);
  });
  request.on("end", () => {
    if (bytes > LONGEST_CONFIG) {
      answer(413, `config.yml is longer than ${LONGEST_CONFIG} bytes`);
      return;
    }
    const text = Buffer.concat(chunks).toString("utf8").replace(/\r\n?/g, "\n");
    try {
      if (!(parse(text) as { lamps?: unknown } | null)?.lamps) throw new Error("it holds no lamps");
    } catch (error) {
      answer(400, `config.yml not written: ${error instanceof Error ? error.message : String(error)}`);
      return;
    }
    const crlf = readFileSync(file, "utf8").includes("\r\n");
    written = true;
    writeFileSync(file, crlf ? text.replace(/\n/g, "\r\n") : text);
    answer(200, "config.yml written");
  });
  return true;
}

export function machineConfig(file: string): Plugin {
  return {
    name: "machine-config",
    configureServer(server) {
      server.middlewares.use((request: IncomingMessage, response: ServerResponse, next: Next) => {
        if (!writeMachineConfig(file, request, response)) next();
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
