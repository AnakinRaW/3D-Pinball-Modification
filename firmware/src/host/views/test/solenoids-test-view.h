// Draws the coils' station: a tile for each coil with its pull time, its pulls and its contact,
// and the buttons that change the chosen coils' pull times, fire them together, fire the three
// bumpers, fire each coil in turn and arm the bumpers' contacts.
//
// Design: docs/firmware/operator-test.md.
#pragma once
#include "host/views/test/test-view.h"
#include <string.h>

/// The coils' station. A tap on a coil's tile chooses the coil or drops it again. MINUS, PLUS and
/// FIRE act on every chosen coil. The Arcade also presses FIRE_COIL, SHORTER and LONGER, which act
/// on the coil they come with and leave the choice as it is.
/// A banner counts down the seconds while the contacts are armed, and a tag shows while a pull time
/// differs from the config. The layout comes from solenoids-test-view.yml.
class SolenoidsTestView : public TestView {
public:
    static constexpr uint8_t COILS = 4;   // solenoid design: four channels

    /// What the player can press. CHOOSE and the actions from FIRE_COIL on come with the coil.
    enum Action : uint8_t {
        BACK,
        CHOOSE,
        MINUS,
        PLUS,
        FIRE,
        BUMPERS,
        ARM,
        CYCLE,
        SAVE,
        FIRE_COIL,
        SHORTER,
        LONGER
    };
    static constexpr const char* ACTIONS[] = {"back",    "choose", "minus", "plus", "fire",
                                              "bumpers", "arm",    "cycle", "save"};
    /// The actions only the Arcade presses, numbered on after ACTIONS
    static constexpr const char* REMOTE[] = {"fire_coil", "shorter", "longer"};
    static constexpr const char* WIDGETS[] = {"back",  "state",    "coil", "chosen",  "ball",
                                              "minus", "plus",     "fire", "bumpers", "arm",
                                              "cycle", "arm_left", "save", "unsaved"};
    static constexpr Value VALUES[] = {
        {"state", Kind::NUMBER},      // the device's controls::Light
        {"fault", Kind::TEXT},        // the device's failure, empty while it works
        {"note", Kind::TEXT},         // why the last press did nothing, empty otherwise
        {"armed", Kind::NUMBER},      // a controls::Light, LIT while the contacts are armed
        {"arm_left", Kind::NUMBER},   // the seconds until the contacts disarm, 0 while disarmed
        {"unsaved", Kind::NUMBER},    // 1 while a pull time differs from the config
        {"name.0", Kind::TEXT},     {"name.1", Kind::TEXT},   // the coil's name
        {"name.2", Kind::TEXT},     {"name.3", Kind::TEXT},
        {"chosen.0", Kind::NUMBER}, {"chosen.1", Kind::NUMBER},   // 1 for a chosen coil
        {"chosen.2", Kind::NUMBER}, {"chosen.3", Kind::NUMBER},
        {"pull.0", Kind::NUMBER},   {"pull.1", Kind::NUMBER},   // the pull time in ms
        {"pull.2", Kind::NUMBER},   {"pull.3", Kind::NUMBER},
        {"hits.0", Kind::NUMBER},   {"hits.1", Kind::NUMBER},   // the pulls since the page opened
        {"hits.2", Kind::NUMBER},   {"hits.3", Kind::NUMBER},
        {"ball.0", Kind::NUMBER},   {"ball.1", Kind::NUMBER},   // a controls::Light, LIT while
        {"ball.2", Kind::NUMBER},   {"ball.3", Kind::NUMBER},   // a ball closes the contact
    };

    SolenoidsTestView() : TestView("solenoids-test-view", VALUES, ACTIONS) {
        remoteActions(REMOTE);
    }

private:
    uint16_t items(const char* list) override { return strcmp(list, "coils") == 0 ? COILS : 0; }
};
