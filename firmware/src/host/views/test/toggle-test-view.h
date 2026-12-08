// Draws the toggle switch's station: the position printed on the switch.
//
// Design: docs/firmware/operator-test.md.
#pragma once
#include "host/views/test/test-view.h"

/// The toggle switch's station. A bulb lights while the switch stands at 1. The layout comes from
/// toggle-test-view.yml.
class ToggleTestView : public TestView {
public:
    enum Action : uint8_t { BACK };
    static constexpr const char* ACTIONS[] = {"back"};
    static constexpr const char* WIDGETS[] = {"back", "state", "up"};
    static constexpr Value VALUES[] = {
        {"state", Kind::NUMBER},      // the device's controls::Light
        {"fault", Kind::TEXT},        // the device's failure, empty while it works
        {"up", Kind::NUMBER},         // a controls::Light, LIT while the switch stands at 1
        {"position", Kind::NUMBER},   // the position printed on the switch, 1 or 0
    };

    ToggleTestView() : TestView("toggle-test-view", VALUES, ACTIONS) {}
};
