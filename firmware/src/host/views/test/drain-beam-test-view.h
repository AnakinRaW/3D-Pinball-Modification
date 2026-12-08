// Draws the drain beam's station: the beam between its emitter and its receiver, whole while it is
// clear and cut by a ball while something breaks it.
//
// Design: docs/firmware/operator-test.md.
#pragma once
#include "host/views/test/test-view.h"

/// The drain beam's station. It shows the beam's state as the driver reads it at every refresh. The
/// layout comes from drain-beam-test-view.yml.
class DrainBeamTestView : public TestView {
public:
    enum Action : uint8_t { BACK };
    static constexpr const char* ACTIONS[] = {"back"};
    static constexpr const char* WIDGETS[] = {"back", "state", "clear", "ball"};
    static constexpr Value VALUES[] = {
        {"state", Kind::NUMBER},     // the device's controls::Light
        {"fault", Kind::TEXT},       // the device's failure, empty while it works
        {"blocked", Kind::NUMBER},   // a controls::Light, LIT while the beam is broken
        {"ball", Kind::NUMBER},      // 1 while something breaks the beam
        {"clear", Kind::NUMBER},     // 1 while the beam is clear
    };

    DrainBeamTestView() : TestView("drain-beam-test-view", VALUES, ACTIONS) {}
};
