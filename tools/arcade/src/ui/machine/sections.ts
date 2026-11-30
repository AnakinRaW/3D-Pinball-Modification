// The pages of the Machine view, in the groups of the rail. STATUS, SERVICE and SETTINGS hold the
// entries of the machine's SETTINGS menu on its display, in its order, and TOOLS holds what the
// display lacks. Each page sits in a file under pages/ and loads once it opens.
import type { ComponentType } from "preact";
import { lazy } from "preact/compat";
import { irLinesSeen, type LinkState } from "./connection";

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
const always = () => true;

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
  { key: "about", label: "About", group: "SERVICE", works: notOther, page: page(() => import("./pages/About")) },
  { key: "sound", label: "Sound", group: "SETTINGS", works: notOther, page: page(() => import("./pages/Sound")) },
  { key: "lights", label: "Lights", group: "SETTINGS", works: notOther, page: page(() => import("./pages/Lights")) },
  { key: "options", label: "Options", group: "SETTINGS", works: notOther, page: page(() => import("./pages/Options")) },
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
    works: notOther,
    page: page(() => import("./pages/Files").then((m) => ({ default: m.FilesPage }))),
  },
  {
    key: "log",
    label: "Log",
    group: "TOOLS",
    works: notOther,
    page: page(() => import("./pages/Log").then((m) => ({ default: m.LogPage }))),
  },
  {
    key: "serial-monitor",
    label: "Serial monitor",
    group: "TOOLS",
    works: always,
    page: page(() => import("./pages/SerialMonitor").then((m) => ({ default: m.SerialMonitorPage }))),
  },
];

export const section = (key: string): Section | undefined => SECTIONS.find((s) => s.key === key);
