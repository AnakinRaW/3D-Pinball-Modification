// The way from the host's pages into the operator test. Service leads to the test's menu, and a
// tile of the warning lights leads to the device's station while no game runs. main.cpp hands the
// host's screens the operator test, which reaches the drivers, so the pages reach no driver.
//
// Design: docs/firmware/operator-test.md.
#pragma once
#include "host/page-stack.h"
#include <stdint.h>

class TestEntry {
public:
    /// Runs when the screen's tile asks for the touch calibration.
    using Calibrate = void (*)(void* context);

    /// Starts the test and opens its menu on @p stack.
    ///
    /// @return  False where the test cannot start: before the boot film's end, while a game runs,
    ///          or with the stack full.
    virtual bool openMenu(PageStack& stack) = 0;

    /// Starts the test and opens a device's station on @p stack.
    ///
    /// @param tile  The device's tile of the warning lights, below deviceTiles::COUNT.
    /// @return      False where hasStation() is false for the tile or the test cannot start, as
    ///              for openMenu().
    virtual bool openStation(PageStack& stack, uint8_t tile) = 0;

    /// Gets whether a tile of the warning lights opens a page: its station, or the touch
    /// calibration for the screen's tile.
    virtual bool hasStation(uint8_t tile) const = 0;

    /// Leaves the test's page on top, as its Back does. Leaving the test's last page ends the test.
    ///
    /// @return  False where no page of the test is on top, which leaves the stack as it was.
    virtual bool leaveTop() = 0;

    /// Names what opens the touch calibration from the screen's tile. Without it the tile opens
    /// nothing.
    virtual void calibrateWith(Calibrate calibrate, void* context) = 0;

    /// Takes the host's page stack, on which a command from the computer opens a station.
    virtual void usePages(PageStack& pages) = 0;

protected:
    ~TestEntry() = default;
};
