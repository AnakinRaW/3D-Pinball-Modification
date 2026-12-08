// Draws the separator's station: the servo's two positions and its speed, each with its buttons,
// and the buttons that move the servo.
//
// Design: docs/firmware/operator-test.md.
#pragma once
#include "host/views/test/test-view.h"
#include <string.h>

/// The separator's station, a row for each of the start angle, the end angle and the speed. MINUS
/// and PLUS come with the row. A tag shows while a setting differs from the config. The layout
/// comes from separator-test-view.yml.
class SeparatorTestView : public TestView {
public:
    static constexpr uint8_t SETTINGS = 3;   // the start angle, the end angle and the speed

    enum Action : uint8_t { BACK, GO_START, GO_END, MINUS, PLUS, SAVE };
    static constexpr const char* ACTIONS[] = {"back",  "go_start", "go_end",
                                              "minus", "plus",     "save"};
    static constexpr const char* WIDGETS[] = {"back",     "state",  "setting", "minus",  "plus",
                                              "go_start", "go_end", "save",    "unsaved"};
    static constexpr Value VALUES[] = {
        {"state", Kind::NUMBER},     // the device's controls::Light
        {"fault", Kind::TEXT},       // the device's failure, empty while it works
        {"note", Kind::TEXT},        // why the last press did nothing, empty otherwise
        {"position", Kind::TEXT},    // where the servo stands or moves to
        {"unsaved", Kind::NUMBER},   // 1 while a setting differs from the config
        {"name.0", Kind::TEXT},    {"name.1", Kind::TEXT},    {"name.2", Kind::TEXT},
        {"value.0", Kind::NUMBER}, {"value.1", Kind::NUMBER}, {"value.2", Kind::NUMBER},
        {"unit.0", Kind::TEXT},    {"unit.1", Kind::TEXT},    {"unit.2", Kind::TEXT},
    };

    SeparatorTestView() : TestView("separator-test-view", VALUES, ACTIONS) {}

private:
    uint16_t items(const char* list) override {
        return strcmp(list, "settings") == 0 ? SETTINGS : 0;
    }
};
