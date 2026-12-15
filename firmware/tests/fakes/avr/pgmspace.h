// What the firmware's code takes from the Teensy core's avr/pgmspace.h, for the computer: the marks
// that place a function in the flash or in ITCM. The computer runs every function from the same
// memory, so a marked function lies with the others.
#pragma once

#define FLASHMEM
#define FASTRUN
