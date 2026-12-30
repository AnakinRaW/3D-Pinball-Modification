// The harness of the test image: a program's table of tests, and the PASS, FAIL and SKIP lines a
// test prints. The Results section of docs/firmware/testing.md holds their format. Every check is
// written into the test as a condition, and the test reports PASS, FAIL or SKIP exactly once.
#pragma once
#include <Arduino.h>

// the "Runs on" column of testing.md
enum class RunsOn : uint8_t { TEENSY, BENCH };

struct Test {
    // the program and the row, such as "servo.pulses"
    const char* name;
    RunsOn runsOn;
    // the longest the test takes in a quick run and in a soak run; the runner gives up after it
    uint32_t quickLimitS;
    uint32_t soakLimitS;
    void (*run)();
    // runs once the Teensy is back from the restart the test asked for with test::restart(),
    // nullptr for a test that asks for none
    void (*resume)();
};

// one section of testing.md: its tests in the order of its table
struct Program {
    const Test* tests;
    uint8_t count;
};

namespace test {

/// The PSRAM the programs share for their large buffers. The Teensy restarts before each program,
/// so the buffers of one program alone live at a time, and the screen's picture memory gets what
/// the programs leave.
constexpr size_t SCRATCH_BYTES = 1280 * 1024;

/// Gets the shared PSRAM, SCRATCH_BYTES from a 32-byte boundary.
uint8_t* scratch();

/// Gets the room a buffer of @p bytes takes in the shared PSRAM, rounded up to 32 bytes, so the
/// buffer after it starts on a 32-byte boundary as well.
constexpr size_t scratchRoom(size_t bytes) {
    return (bytes + 31) / 32 * 32;
}

enum class Answer : uint8_t { YES, NO, NONE };

// Gets whether this run takes the durations testing.md states rather than the quick ones.
bool soak();

// Gets quickMs in a quick run and soakMs in a soak run.
uint32_t durationMs(uint32_t quickMs, uint32_t soakMs);

void pass();

// FAIL with what the test saw and what it expected.
void fail(const char* seen, const char* wanted);

// SKIP with the reason, such as a part that is not connected.
void skip(const char* reason);

// Prints the DO line of a step a person carries out. The test watches for the step itself.
void step(const char* text);

// Prints the ASK line and waits up to timeoutMs for y or n over the serial port.
Answer ask(const char* question, uint32_t timeoutMs);

/// Asks a person whether the test showed what it should, and reports the answer as its result.
///
/// Yes passes the test, no fails it, and without an answer the test counts as skipped. A test that
/// still checks something after the answer takes ask().
///
/// @param question   Reads so that yes is the right answer.
/// @param timeoutMs  How long the person has for the answer.
/// @param wanted     What the test expected, for the FAIL line.
void askVerdict(const char* question, uint32_t timeoutMs, const char* wanted = "yes");

// Sends the waiting debug lines, then asks the runner over the serial port to check the debug lines
// of tag this test sent, numbered from 0, and waits up to timeoutMs for its answer.
// good is set to the lines that came whole and in order, total to every line of tag, lost to the
// lines and notes that the debug output's loss notices state.
// Returns false when no answer came in time.
bool check(const char* tag, uint32_t count, uint32_t& good, uint32_t& total, uint32_t& lost,
           uint32_t timeoutMs);

// Prints the FRAMES line, on which the runner takes the LEDs with LIGHTS LIVE, sends count frames
// as fast as it can and then falls silent. The test passes the port's bytes to the live lights.
// Frames are numbered from 1. The first LED holds the number, red its highest byte, and byte i of
// frame n behind that LED holds (31 n + 7 i) mod 251.
void frames(uint32_t count);

// Prints the RESTART line and leaves the restart to the test, which waits for it to come by itself,
// such as from the watchdog. The runner then sends "resume <test>", as after restart().
void restartComing();

// As restartComing(), but keeps the crash report for the test to inspect after the restart.
void crashComing();

// Prints the RESTART line and restarts the Teensy. The runner then sends "resume <test>", which
// calls the test's resume function, so the Teensy keeps no state across the restart.
[[noreturn]] void restart();

}   // namespace test
