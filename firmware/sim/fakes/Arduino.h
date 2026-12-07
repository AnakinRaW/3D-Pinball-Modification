// What the firmware's code takes from the Teensy core's Arduino.h, for the simulator: the fake of
// the computer tests, whose GPT2 counter and fakeMillis the simulator sets before every pass of the
// main loop. FastLED's WebAssembly header declares millis() with C linkage, so the fake's inline
// millis() takes another name here and millis() is the C function fastled-platform.cpp defines.
// The same header defines portOutputRegister and digitalPinToBitMask as macros, which would rewrite
// the fake's functions of those names, so the macros are set aside while the fake is read.
#pragma once
#include <cstdint>
#pragma push_macro("portOutputRegister")
#pragma push_macro("digitalPinToBitMask")
#undef portOutputRegister
#undef digitalPinToBitMask
#define millis fakeArduinoMillis
#include "../../tests/fakes/Arduino.h"
#undef millis
#pragma pop_macro("digitalPinToBitMask")
#pragma pop_macro("portOutputRegister")

extern "C" uint32_t millis();
