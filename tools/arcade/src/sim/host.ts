// The firmware's game host in the WebAssembly module, as firmware/sim/host-simulator.cpp binds it:
// the screen that leads the player, the stand-ins for the playfield's drivers that a click on the
// machine sets off, and the coils the host and the bumpers' contacts pull.

// a coil the stand-in for the solenoid driver pulled: 0 to 2 the bumpers, 3 the scoop
export interface CoilPull {
  coil: number;
  ms: number; // the module's time of the pull
  pullMs: number; // how long the coil pulls
}

import { hitTargetOfPart, type MachineConfig } from "../model/config";

export type DriverEventName = "ballDrained" | "toggleSwitched" | "rotorMoved" | "rotorStopped" | "contactClosed";

export interface HostModule {
  // the screen of the host's screens that leads the player, such as "waiting" while the boot film
  // plays and "choice" for the game choice, "" before the host runs
  hostStage(): string;
  // closes a bumper's contact, sensed solenoid 0 to 2; false while the host keeps the contacts disarmed
  contactClosed(solenoid: number): boolean;
  // publishes a driver's event, as the driver does on the machine
  driverEvent(type: DriverEventName, source: number, value: number): boolean;
  coilPulls(): CoilPull[]; // the pulls since the last call, oldest first
}

// the parts of the drawing each coil moves, by the solenoid driver's coil
export const COIL_PARTS = ["bumper-1", "bumper-2", "bumper-3", "ball-scoop"];

// a turn of the sea lion's rod in the rotary sensor's steps, magnetic-rotary.h: STEPS
export const ROTOR_STEPS = 4096;

// What a click on a part of the drawing sets off in the machine: a ball on a bumper's contact, a ball
// through the drain's break beam, a quarter turn of the sea lion, or a ball on the contact of a hit
// target that config places on the part. Gets false for a part that sets nothing off. The scoop has
// no contact, and the IR lanes follow with the IR driver's events.
export function partEvent(m: HostModule, id: string, rotor: { position: number }, config?: MachineConfig): boolean {
  const bumper = /^bumper-([123])$/.exec(id);
  if (bumper) {
    m.contactClosed(Number(bumper[1]) - 1);
    return true;
  }
  if (id === "drain") {
    m.driverEvent("ballDrained", 0, 0);
    return true;
  }
  if (id === "sea-lion") {
    rotor.position = (rotor.position + ROTOR_STEPS / 4) >>> 0;
    m.driverEvent("rotorMoved", 0, rotor.position);
    m.driverEvent("rotorStopped", 0, rotor.position);
    return true;
  }
  // The contact driver's source is the expander's pin counted from 0, 3 for E-4.
  const target = config && hitTargetOfPart(config, id);
  if (target) {
    m.driverEvent("contactClosed", target.pin - 1, 0);
    return true;
  }
  return false;
}
