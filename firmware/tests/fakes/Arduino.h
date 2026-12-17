// What the firmware's code takes from the Teensy core's Arduino.h, for the tests that run on the
// computer. Interrupts do not exist there, and Serial prints to the console. A pin keeps what the
// code did to it in fakePins, and a test calls the function attachInterrupt() took. A pin that
// analogWrite() hands to its timer keeps the value it took.
#pragma once
#include "avr/pgmspace.h"
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

/// GPT2's counter, which nowUs() reads. A test sets it to the time it wants nowUs() to give.
inline volatile uint32_t GPT2_CNT = 0;

/// The milliseconds millis() gives. A test sets it to the time it wants.
inline uint32_t fakeMillis = 0;

inline uint32_t millis() {
    return fakeMillis;
}

// The computer has no RAM2 and no PSRAM, so a buffer that names them lies with the other
// variables.
#define DMAMEM
#define EXTMEM

inline void noInterrupts() {}
inline void interrupts() {}

// The pin levels, modes and interrupt modes stand as macros, as the Teensy core defines them, so a
// library that defines them as well finds them taken.
#ifndef LOW
#define LOW 0
#endif
#ifndef HIGH
#define HIGH 1
#endif
#ifndef INPUT
#define INPUT 0
#endif
#ifndef INPUT_PULLUP
#define INPUT_PULLUP 2
#endif
#ifndef INPUT_PULLDOWN
#define INPUT_PULLDOWN 3
#endif
#ifndef CHANGE
#define CHANGE 4
#endif

/// The pins of the Teensy 4.1, 0 to 54.
constexpr uint8_t FAKE_PINS = 55;

/// What the code under test did to a pin, and the level a test gives it.
struct FakePin {
    uint8_t level = LOW;       // what digitalReadFast() gives, set by a test
    int mode = -1;             // the last pinMode(), -1 before any
    uint32_t pad = 0;          // the pad's control register, which pinMode() writes anew
    void (*isr)() = nullptr;   // the function attachInterrupt() took
    int interruptMode = -1;    // the mode attachInterrupt() took, -1 before any
    int duty = -1;             // the last analogWrite(), -1 before any and after pinMode()
    uint32_t dutyBits = 0;     // the resolution at the last analogWrite()
    float frequencyHz = 0;     // the last analogWriteFrequency(), 0 before any
};
inline FakePin fakePins[FAKE_PINS];

/// The pad's hysteresis bit, as the Teensy core names it.
constexpr uint32_t IOMUXC_PAD_HYS = 1u << 16;

/// Takes the mode and hands the pin back from its timer, as the Teensy core does. A pin with the
/// pull-up reads high and one with the pull-down low until a test sets its level.
inline void pinMode(uint8_t pin, int mode) {
    fakePins[pin].mode = mode;
    fakePins[pin].pad = 0;
    fakePins[pin].duty = -1;
    if (mode == INPUT_PULLUP) {
        fakePins[pin].level = HIGH;
    }
    if (mode == INPUT_PULLDOWN) {
        fakePins[pin].level = LOW;
    }
}

/// The resolution analogWrite() takes its value at, one setting for every pin. The Teensy core
/// starts it at 8 bits.
inline uint32_t fakeAnalogBits = 8;

/// Sets the resolution and gives the one before, as the Teensy core does.
inline uint32_t analogWriteResolution(uint32_t bits) {
    const uint32_t old = fakeAnalogBits;
    fakeAnalogBits = bits;
    return old;
}

/// Hands the pin to its timer with the value and the resolution at the call.
inline void analogWrite(uint8_t pin, int value) {
    fakePins[pin].duty = value;
    fakePins[pin].dutyBits = fakeAnalogBits;
}

inline void analogWriteFrequency(uint8_t pin, float frequencyHz) {
    fakePins[pin].frequencyHz = frequencyHz;
}

inline uint8_t digitalReadFast(uint8_t pin) {
    return fakePins[pin].level;
}

inline int digitalRead(uint8_t pin) {
    return fakePins[pin].level;
}

inline volatile uint32_t* portControlRegister(uint8_t pin) {
    return &fakePins[pin].pad;
}

inline uint8_t digitalPinToInterrupt(uint8_t pin) {
    return pin;
}

/// Takes the function and the mode, and turns the pad's hysteresis on, as the Teensy core does.
inline void attachInterrupt(uint8_t pin, void (*isr)(), int mode) {
    fakePins[pin].pad |= IOMUXC_PAD_HYS;
    fakePins[pin].isr = isr;
    fakePins[pin].interruptMode = mode;
}

/// Serial prints printf() to the console. write() collects its bytes in sent. It takes no more than
/// room bytes, as USB serial takes no more than its free buffers.
struct FakeSerial {
    std::string sent;
    int room = 1 << 20;

    int availableForWrite() { return room; }

    size_t write(const uint8_t* bytes, size_t n) {
        const size_t taken = room <= 0 ? 0 : (n < size_t(room) ? n : size_t(room));
        sent.append(reinterpret_cast<const char*>(bytes), taken);
        room = room - int(taken);
        return taken;
    }

    __attribute__((format(printf, 2, 3))) int printf(const char* format, ...) {
        va_list args;
        va_start(args, format);
        const int written = std::vprintf(format, args);
        va_end(args);
        return written;
    }
};
inline FakeSerial Serial;

// The falling edge, as the Teensy core names the interrupt mode.
#ifndef FALLING
#define FALLING 2
#endif

// The output side of a pin and the busy wait. A pin keeps the level the code drives in
// fakeOutputs, and fakeWrites notes every write with its time. A wait runs fakeWait where a test
// sets it, so a test can run the driver tick while the code waits.
#ifndef OUTPUT
#define OUTPUT 1
#endif

/// The output data register of each pin, bit 0 the level the code drives.
inline volatile uint32_t fakeOutputs[FAKE_PINS] = {};

/// One call of digitalWriteFast() with the level it wrote and the time GPT2_CNT gave.
struct FakeWrite {
    uint8_t pin;
    uint8_t level;
    uint32_t timeUs;
};
/// The writes fakeWrites keeps. A write past them is counted in fakeWriteCount and not kept.
constexpr size_t FAKE_WRITES = 256;
inline FakeWrite fakeWrites[FAKE_WRITES];
inline size_t fakeWriteCount = 0;

inline void digitalWriteFast(uint8_t pin, uint8_t level) {
    fakeOutputs[pin] = level != LOW ? 1 : 0;
    if (fakeWriteCount < FAKE_WRITES) {
        fakeWrites[fakeWriteCount] = {pin, level, GPT2_CNT};
    }
    fakeWriteCount = fakeWriteCount + 1;
}

inline volatile uint32_t* portOutputRegister(uint8_t pin) {
    return &fakeOutputs[pin];
}

inline uint32_t digitalPinToBitMask(uint8_t) {
    return 1;
}

/// Runs in place of a wait, with the microseconds the wait takes. Without it, a wait moves GPT2_CNT
/// on by its length.
inline void (*fakeWait)(uint32_t us) = nullptr;

inline void delayMicroseconds(uint32_t us) {
    if (fakeWait != nullptr) {
        fakeWait(us);
        return;
    }
    GPT2_CNT = GPT2_CNT + us;
}
