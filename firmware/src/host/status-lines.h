// The machine's state for a computer on the USB port, as one line each time it changes: the light
// of every tile of the warning lights and the live values of the devices. A computer that sends
// "STATUS WATCH" gets the lines, and "STATUS STOP" ends them. The lines only read the drivers, so
// they run beside a game and beside the operator test alike.
//
// main.cpp builds the lines over the host and the operator test's drivers.
//
// Design: docs/firmware/operator-test.md.
#pragma once
#include "host/operator-test.h"
#include "io/command-input.h"
#include <stddef.h>
#include <stdint.h>

class StatusLines final : public io::CommandHandler {
public:
    /// The start of the lines the status takes from the computer.
    static constexpr const char* PREFIX = "STATUS ";
    /// The shortest time between two lines, a decision: ten lines a second at most.
    static constexpr uint32_t PERIOD_MS = 100;
    /// The longest line with its end. Every value at its widest takes about 585 bytes.
    static constexpr size_t LINE_BYTES = 640;

    /// Creates the lines over the host, whose failed devices the tiles show, and the drivers.
    StatusLines(const GameHost& host, const TestBench& bench) : host(host), bench(bench) {}

    StatusLines(const StatusLines&) = delete;
    StatusLines& operator=(const StatusLines&) = delete;

    /// Takes a command from the computer:
    ///
    /// - "STATUS WATCH" sends the state as a line, then a line each time it changes.
    /// - "STATUS STOP" ends the lines.
    ///
    /// Any other command answers "STATUS FAIL unknown command".
    void command(const char* line) override;

    /// Sends the line where the state changed since the last line and PERIOD_MS passed.
    ///
    /// @note  The main loop calls it once per pass.
    void update();

    /// Writes the state as a line: "STATUS", then "name=value" for each value, separated by tabs.
    /// `tile.<n>` is the controls::Light of each tile, `angle` the sea lion's rod in tenths of a
    /// degree within its turn and `turns` its whole turns, `beam` 1 while a ball breaks the drain
    /// beam, `ball.<n>` 1 while a ball touches a bumper's contact, `ir.<n>` the IR channel's state
    /// for each channel the IR driver reads, 0 clear, 1 with a ball on it and 2 failed, `armed` 1
    /// while the contacts are armed, `pulls.<n>` the pulls each coil has started, the scoop's last,
    /// `servo` 0 at the separator's start and 1 at its end, `servo_start`, `servo_end` and
    /// `servo_speed` the servo's settings in degrees and degrees a second, `playfield` and
    /// `ambient` the lights' brightness in percent, `toggle` the switch's position, `contacts` the
    /// expander's pins whose contact is closed, bit n for E-(n+1), `closures` the contacts'
    /// closures since the start, `last_closed` the pin of the last, n for E-(n+1), `lost` the
    /// log's lost lines,
    /// and `testing` 1 while the operator test runs.
    ///
    /// @return  The line's length without its end, 0 where it does not fit.
    size_t write(char* out, size_t bytes) const;

private:
    const GameHost& host;
    TestBench bench;
    bool watching = false;
    uint32_t sentUs = 0;   // nowUs() at the last line
    char line[LINE_BYTES] = {};
    char sent[LINE_BYTES] = {};
};
