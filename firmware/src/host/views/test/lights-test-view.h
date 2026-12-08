// Draws the lights' station: the buttons of its patterns and the pattern that runs.
//
// Design: docs/firmware/operator-test.md.
#pragma once
#include "host/views/test/test-view.h"

/// The lights' station. ALL ON lights every lamp white, COLORS turns every lamp through red, green,
/// blue and white, DEMO runs a light along every strip, and OFF puts the lights out. SINGLE lights
/// one playfield lamp, which the Arcade picks by its place from 1. STRIP lights one strip, which
/// the Arcade picks from 1: the left perimeter, the right perimeter or the ceiling. The layout
/// comes from lights-test-view.yml.
class LightsTestView : public TestView {
public:
    enum Action : uint8_t { BACK, ALL_ON, COLORS, DEMO, OFF, SINGLE, STRIP };
    static constexpr const char* ACTIONS[] = {"back", "all_on", "colors", "demo", "off"};
    /// The actions only the Arcade presses, numbered on after ACTIONS
    static constexpr const char* REMOTE[] = {"single", "strip"};
    static constexpr const char* WIDGETS[] = {"back", "state", "all_on", "colors", "demo", "off"};
    static constexpr Value VALUES[] = {
        {"state", Kind::NUMBER},   // the device's controls::Light
        {"fault", Kind::TEXT},     // the device's failure, empty while it works
        {"mode", Kind::TEXT},      // the pattern that runs
        {"lamp", Kind::TEXT},      // the name of the lamp SINGLE lights, empty for another pattern
        {"place", Kind::NUMBER},   // its place among the playfield's lamps, from 1
        {"lamps", Kind::NUMBER},   // the playfield's lamps
        {"strip", Kind::NUMBER},   // the strip STRIP lights, from 1, and 0 for another pattern
    };

    LightsTestView() : TestView("lights-test-view", VALUES, ACTIONS) { remoteActions(REMOTE); }
};
