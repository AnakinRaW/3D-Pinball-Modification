// The setups of a game: the picked choices of its options together with its settings' values, as a
// replay's header and the settings file on the card name them.
import type { GameRules } from "./game-check";
import type { RunSetup } from "./recording";

// Gets the setup a game starts in: each option at its default choice, each setting at its default,
// an option's name for a setting with options.
export function defaultSetup(rules: GameRules): RunSetup {
  const options: Record<string, string> = {};
  for (const o of rules.options) options[o.name] = o.choices[o.start]?.name ?? o.choices[0]!.name;
  const settings: Record<string, string | number> = {};
  for (const s of rules.settings) settings[s.name] = s.options.length ? s.options[s.start]! : s.start;
  return { options, settings };
}

// Gets every combination of the options' choices, in the order of the options and their choices, one
// empty combination for a game without options.
export function choiceCombinations(rules: GameRules): Record<string, string>[] {
  let out: Record<string, string>[] = [{}];
  for (const o of rules.options) out = out.flatMap((picked) => o.choices.map((c) => ({ ...picked, [o.name]: c.name })));
  return out;
}

// Gets a combination's name for a person, the labels of its choices, such as "RACE · HARD".
export function choicesLabel(rules: GameRules, picked: Record<string, string>): string {
  return rules.options.map((o) => o.choices.find((c) => c.name === picked[o.name])?.label ?? picked[o.name]).join(" · ");
}
