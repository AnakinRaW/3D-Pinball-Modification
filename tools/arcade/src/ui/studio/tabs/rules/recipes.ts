// The files a new game starts from, and the recipes of a new mode. A recipe writes a plain mode file
// once, the way a common pinball rule is written in game-files.md's format, and the game owns the
// file from then on. The texts are the YAML the loader reads, so a new game passes the check as it
// is created.

import { setIn, valueOf } from "./yaml-edit";

// What a new game starts from: a base mode alone, the starter with a ball save and a bonus, or a copy
// of another game's files.
export type Start = { kind: "empty" } | { kind: "starter" } | { kind: "copy"; files: Record<string, string> };

// Gets a game's folder name from its title: lowercase letters and digits joined by hyphens.
export function folderOf(title: string): string {
  return title
    .toLowerCase()
    .normalize("NFKD")
    .replace(/[\u0300-\u036f]/g, "")
    .replace(/[^a-z0-9]+/g, "-")
    .replace(/^-+|-+$/g, "");
}

// A title as a YAML scalar, quoted where YAML would read it as something else.
const scalar = (text: string) => (/^[A-Za-z][A-Za-z0-9 _.!'-]*$/.test(text) && !/^(?:true|false|null|yes|no|on|off)$/i.test(text) ? text : JSON.stringify(text));

const gameYml = (title: string) => `format: 1
version: 1.0.0
title: ${scalar(title)}
players: 4
balls: 3

variables:
  score: 0
  bonus: {value: 0, scope: ball}
`;

// The base mode runs from the game's start to its end and takes no start of its own.
const BASE = `priority: 0
runs: play
on:
  bumper_hit:
    - score += 1000
    - bonus += 100
`;

const BALL_SAVE = `priority: 90
title: Ball save
start_on: [ball_released]
timeout: 12s
on:
  ball_drained:
    - ball.add
    - stop ball_save
`;

const BONUS = `priority: 100
kind: bonus
timeout: 3s
on:
  ball.ended: score += bonus
`;

// Gets the files of a new game.
export function newGameFiles(title: string, start: Start): Record<string, string> {
  if (start.kind === "copy") {
    const files = { ...start.files };
    const text = files["game.yml"] ?? gameYml(title);
    files["game.yml"] = /^title:.*$/m.test(text) ? text.replace(/^title:.*$/m, `title: ${scalar(title)}`) : `title: ${scalar(title)}\n${text}`;
    return files;
  }
  const files: Record<string, string> = { "game.yml": gameYml(title), "modes/base.yml": BASE };
  if (start.kind === "starter") {
    files["modes/ball_save.yml"] = BALL_SAVE;
    files["modes/bonus.yml"] = BONUS;
  }
  return files;
}

export interface Recipe {
  key: string;
  label: string;
  // the mode file's text for a mode of the name given
  text(name: string): string;
  // the game's variables the mode needs, %n% standing for its name, such as the value a hurry-up
  // counts down
  variables?: string[];
}

// The recipes of the + Mode menu, each a common rule of a pinball machine.
export const RECIPES: Recipe[] = [
  { key: "ball_save", label: "Ball save", text: () => BALL_SAVE.replace(/ball_save/g, "%n%") },
  {
    key: "skill",
    label: "Skill shot",
    text: () => `priority: 40
title: Skill shot
start_on: [ball_released]
timeout: 8s
lamps:
  top_lane_2: {color: amber, effect: blink}
on:
  top_lane_passed:2:
    - score += 25000
    - stop %n%
`,
  },
  {
    key: "hurry",
    label: "Hurry-up",
    variables: ["%n%_value"],
    text: () => `priority: 30
title: Hurry-up
start_on: [ball_in_scoop]
timeout: 30s
hurry:
  %n%_value: {from: 50000, to: 10000, over: 30s}
on:
  ramp_passed:
    - score += %n%_value
    - complete
`,
  },
  {
    key: "mission",
    label: "Timed mission",
    text: () => `priority: 30
title: Timed mission
start_on: [ball_in_scoop]
timeout: 45s
counters:
  %n%_hits: {events: [ramp_passed], target: 3}
on:
  counter.%n%_hits.counted: score += 50000
  counter.%n%_hits.done: complete
`,
  },
  {
    key: "multiball",
    label: "Multiball",
    text: () => `priority: 50
title: Multiball
start_on: [ball_in_scoop]
done_when: balls.in_play < 2
on:
  mode.%n%.started: ball.add
  ramp_passed: score += 100000
`,
  },
  {
    key: "mystery",
    label: "Mystery award",
    text: () => `priority: 35
title: Mystery award
start_on: [ball_in_scoop]
awards:
  %n%_prizes: {count: 3, order: shuffled}
on:
  mode.%n%.started: award %n%_prizes
  awards.%n%_prizes.given:0: score += 100000
  awards.%n%_prizes.given:1: extra_ball
  awards.%n%_prizes.given:2: score += 500000
  awards.%n%_prizes.given: complete
`,
  },
  {
    key: "final",
    label: "Final",
    text: () => `priority: 60
title: Final
once: game
start_on: [ball_in_scoop]
timeout: 60s
on:
  ramp_passed: score += 1000000
`,
  },
];

// Gets the text of a recipe's mode file for the mode's name. Empty is a mode with its priority alone.
export function recipeText(recipe: Recipe | null, name: string): string {
  if (!recipe) return `priority: 20\nstart_on: [ball_in_scoop]\non:\n  mode.${name}.started: score += 1000\n`;
  return recipe.text(name).replace(/%n%/g, name);
}

// Gets the files a recipe changes for a mode of the name given: the mode's file, and game.yml where
// the mode needs variables the game lacks, each starting at 0.
export function recipeFiles(recipe: Recipe | null, name: string, files: Record<string, string>): Record<string, string> {
  const out: Record<string, string> = { [`modes/${name}.yml`]: recipeText(recipe, name) };
  let game = files["game.yml"] ?? "";
  for (const v of (recipe?.variables ?? []).map((v) => v.replace(/%n%/g, name))) {
    if (valueOf(game, ["variables", v]) === undefined) game = setIn(game, ["variables", v], 0);
  }
  if (game !== (files["game.yml"] ?? "")) out["game.yml"] = game;
  return out;
}

// Gets the first name of the form base, base_2, base_3 … that no mode of the game has.
export function freeModeName(base: string, files: Record<string, string>): string {
  for (let i = 1; ; i++) {
    const name = i === 1 ? base : `${base}_${i}`;
    if (files[`modes/${name}.yml`] === undefined) return name;
  }
}
