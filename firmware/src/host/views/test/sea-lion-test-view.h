// Draws the sea lion's station: a compass with the rod's angle, the turns and the direction, and
// the magnet as the rotary sensor reads it.
//
// Design: docs/firmware/operator-test.md.
#pragma once
#include "host/views/test/test-view.h"

/// The sea lion's station. The compass points where the rod points, counted from the place ZERO
/// marked. The magnet's bulb shows whether the sensor finds the magnet, and a line names a magnet
/// too weak or too strong. The layout comes from sea-lion-test-view.yml.
class SeaLionTestView : public TestView {
public:
    enum Action : uint8_t { BACK, ZERO };
    static constexpr const char* ACTIONS[] = {"back", "zero"};
    static constexpr const char* WIDGETS[] = {"back", "state",  "needle", "magnet",
                                              "weak", "strong", "agc"};
    static constexpr Value VALUES[] = {
        {"state", Kind::NUMBER},     // the device's controls::Light
        {"fault", Kind::TEXT},       // the device's failure, empty while it works
        {"needle", Kind::NUMBER},    // the rod's angle in tenths of a degree
        {"degrees", Kind::NUMBER},   // the same in whole degrees
        {"turns", Kind::NUMBER},     // the whole turns since ZERO, negative against the clock
        {"steps", Kind::NUMBER},     // the sensor's steps since ZERO
        {"direction", Kind::TEXT},   // which way the rod turns
        {"magnet", Kind::NUMBER},    // a controls::Light: the sensor finds the magnet
        {"weak", Kind::NUMBER},      // 1 while the magnet is too weak
        {"strong", Kind::NUMBER},    // 1 while the magnet is too strong
        {"agc", Kind::NUMBER},       // the sensor's gain in percent of its range
        {"gain", Kind::NUMBER},      // the gain as the sensor reads it, 0 to 128
    };

    SeaLionTestView() : TestView("sea-lion-test-view", VALUES, ACTIONS) {}
};
