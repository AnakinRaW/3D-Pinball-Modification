// The commands of the pinball firmware that the serial monitor offers while a line is typed. Each
// comes back with its answer among the program's lines. The card service's commands stay out,
// since port-lines.ts hands their answers to the card link, which would read them as the answers
// to its next transfer.

export interface PortCommand {
  command: string; // the words that start the line
  values: string[]; // the values that follow the words, in order, such as "<channel>"
  about: string; // what the command does, shown beside it
}

export const PORT_COMMANDS: readonly PortCommand[] = [
  { command: "TEST WATCH", values: [], about: "Values of the operator test's page as a line at each change" },
  { command: "TEST STOP", values: [], about: "Ends the operator test's lines" },
  { command: "TEST OPEN", values: ["<device>"], about: "Opens a device's station, such as solenoids" },
  { command: "TEST PRESS", values: ["<action>", "[item]"], about: "Presses a button of the station on top, such as fire" },
  { command: "TEST CLOSE", values: [], about: "Leaves the operator test" },
  { command: "STATUS WATCH", values: [], about: "The warning lights and the devices' values as a line at each change" },
  { command: "STATUS STOP", values: [], about: "Ends the status lines" },
  { command: "LIGHTS LIVE", values: [], about: "Hands the LEDs to the computer until it falls silent" },
  { command: "LIGHTS STOP", values: [], about: "Gives the LEDs back to the machine" },
];

// Gets the command a typed line belongs to: the one the line starts with, or else the first one
// that starts with the line. Nothing for an empty line.
export function commandFor(typed: string): PortCommand | undefined {
  const line = typed.trimStart();
  if (line === "") return undefined;
  return (
    PORT_COMMANDS.find((c) => line === c.command || line.startsWith(`${c.command} `)) ??
    PORT_COMMANDS.find((c) => c.command.startsWith(line))
  );
}
