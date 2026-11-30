// The messages between the Arcade's page and the relay of the dev server, which travel over the
// dev server's web socket as custom events.
import type { PortLine } from "./port-lines";

export const RELAY_EVENTS = {
  // page to relay: the lines that crossed the port since the last message, as PortLine[]
  lines: "teensy:lines",
  // page to relay: what the page does with the port, as RelayState
  state: "teensy:state",
  // relay to page: something to do with the port, as RelayRequest
  request: "teensy:request",
  // page to relay: the request is done or failed, as RelayAnswer
  answer: "teensy:answer",
} as const;

export interface RelayState {
  tab: string; // the page's random name, since several pages may run
  open: boolean; // whether the page holds the port
  card: boolean; // whether the card service answered
  released: boolean; // whether the page handed the port to a tool and waits to take it back
}

// send: write `text` as a line to the program. release: close the port for the tool `text` names.
// return: take the released port back.
export type RequestKind = "send" | "release" | "return";

export interface RelayRequest {
  id: number;
  kind: RequestKind;
  text: string;
}

export interface RelayAnswer {
  id: number;
  error?: string;
}

// A page repeats its state this often, and the relay forgets a page it has not heard from for
// STATE_STALE_MS, so a closed page stops holding the port in the relay's eyes.
export const STATE_EVERY_MS = 2000;
export const STATE_STALE_MS = 6000;

export type { PortLine };
