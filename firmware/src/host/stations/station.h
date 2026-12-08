// The base of the operator test's stations. A station is a page of the test for one device: it
// shows the device's state and failure under its header, moves the device through the driver's
// calls on the player's presses and refreshes its values while it shows.
//
// Design: docs/firmware/operator-test.md.
#pragma once
#include "core/event-queue.h"
#include "host/page-stack.h"
#include "host/views/test/test-view.h"
#include <stddef.h>
#include <stdint.h>

class OperatorTest;

class Station : public Page {
public:
    /// How often a station refreshes its values, a decision: twenty times a second, fast enough
    /// for a turning rod.
    static constexpr uint32_t REFRESH_MS = 50;
    static constexpr size_t NOTE_CHARS = TestView::TEXT_CHARS;   // a note under the buttons

    /// Creates the station of a device's tile, which shows in @p view.
    ///
    /// @param tile  The device's tile of the warning lights.
    Station(OperatorTest& test, TestView& view, uint8_t tile);

    /// Builds the view, fills it and starts what the station watches.
    void open(lv_obj_t* layer) override;

    /// Closes the view. What the station drives keeps running until leave().
    void close() override { view.close(); }

    /// Refreshes the values every REFRESH_MS and the device's state and failure.
    void update() override;

    /// Takes a driver event while the station shows.
    virtual void watch(const DriverEvent& e) { (void)e; }

    /// Brings the device to rest and takes back what the station changed without a save. The test
    /// calls it when the player leaves the station.
    virtual void leave() {}

    /// Gets the device's tile of the warning lights.
    uint8_t tile() const { return tile_; }

    /// Gets the view the station shows in.
    const TestView& shown() const { return view; }

    /// Carries out an action as a press of its widget does. The first action leaves the station.
    ///
    /// @param value  The item a widget of a list comes with, such as a coil, 0 otherwise.
    void take(uint8_t action, int32_t value);

protected:
    ~Station() = default;

    /// Fills the values after the view's build.
    virtual void start() {}

    /// Refreshes the values, every REFRESH_MS.
    virtual void refresh(uint32_t nowMs) { (void)nowMs; }

    /// Carries out a press of every action but the first, which leaves the station.
    virtual void press(uint8_t action, int32_t value) = 0;

    /// Shows why a press did nothing, under the buttons, in a view that holds the value "note".
    void note(const char* text);

    OperatorTest& test;
    TestView& view;

private:
    static void pressed(uint8_t action, int32_t value, void* context);

    /// Shows the device's state in the header's bulb and its failure under the header.
    void showState();

    uint8_t tile_;
    uint32_t refreshedMs = 0;
};
