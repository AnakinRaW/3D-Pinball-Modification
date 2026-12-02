// The pages of the Machine view, in the groups of the rail. STATUS and SERVICE hold the entries of
// the machine's SETTINGS menu on its display that the Arcade shows more of, in the display's order.
// SETTINGS holds the machine config, and TOOLS what the display lacks. Each page sits in a file
// under pages/ and loads once it opens.
import type { ComponentType } from "preact";
import { lazy } from "preact/compat";
import { irLinesSeen, staleResources, type LinkState } from "./connection";

export type Group = "STATUS" | "SERVICE" | "SETTINGS" | "TOOLS";
export const GROUPS: Group[] = ["STATUS", "SERVICE", "SETTINGS", "TOOLS"];

// A mark beside a page's name in the rail, such as the count of sensors without thresholds.
export interface Badge {
  text: string;
  tone: "warn" | "info" | "bad";
}

export interface Section {
  key: string; // the page's address, also its data-section in the rail
  label: string; // the name on the display's menu, or the tool's name
  group: Group;
  page: ComponentType;
  // whether the page works with the link as it is; a page that does not stays in the rail, grayed
  works(link: LinkState): boolean;
  // the mark beside the name, read on every draw of the rail
  badge?: () => Badge | null;
}

// the pinball firmware serves these pages, and with no Teensy they show what they need
const notOther = (link: LinkState) => link !== "other";
// the tools reach the machine itself: the card through the pinball firmware, or the port of any program
const firmwareOnly = (link: LinkState) => link === "firmware";
const anyProgram = (link: LinkState) => link === "firmware" || link === "other";

const page = (load: () => Promise<{ default: ComponentType }>) => lazy(load);

export const SECTIONS: Section[] = [
  { key: "devices", label: "Devices", group: "STATUS", works: notOther, page: page(() => import("./pages/Devices")) },
  {
    key: "ball-sensors",
    label: "Ball sensors",
    group: "SERVICE",
    // a bench program that prints ir-view's lines unlocks the page
    works: (link) => notOther(link) || irLinesSeen.value,
    badge: () => (irLinesSeen.value ? { text: "IR", tone: "info" } : null),
    page: page(() => import("./pages/BallSensors")),
  },
  { key: "calibrate-touch", label: "Calibrate touch", group: "SERVICE", works: notOther, page: page(() => import("./pages/CalibrateTouch")) },
  { key: "lights-adapter", label: "Lights adapter", group: "SERVICE", works: notOther, page: page(() => import("./pages/LightsAdapter")) },
  {
    key: "config",
    label: "config.yml",
    group: "SETTINGS",
    works: notOther,
    page: page(() => import("./pages/Config").then((m) => ({ default: m.ConfigPage }))),
  },
  {
    key: "files",
    label: "Files",
    group: "TOOLS",
    works: firmwareOnly,
    page: page(() => import("./pages/Files").then((m) => ({ default: m.FilesPage }))),
  },
  {
    key: "log",
    label: "Log files",
    group: "TOOLS",
    works: firmwareOnly,
    page: page(() => import("./pages/Log").then((m) => ({ default: m.LogPage }))),
  },
  {
    key: "resources",
    label: "Firmware files",
    group: "TOOLS",
    works: firmwareOnly,
    badge: () => {
      const n = staleResources().length;
      return n > 0 ? { text: String(n), tone: "warn" } : null;
    },
    page: page(() => import("./pages/Resources")),
  },
  {
    key: "serial-monitor",
    label: "Serial monitor",
    group: "TOOLS",
    works: anyProgram,
    page: page(() => import("./pages/SerialMonitor").then((m) => ({ default: m.SerialMonitorPage }))),
  },
];

export const section = (key: string): Section | undefined => SECTIONS.find((s) => s.key === key);
