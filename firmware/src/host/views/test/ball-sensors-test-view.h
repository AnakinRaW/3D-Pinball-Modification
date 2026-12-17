// Draws the ball sensors' station: a tile for each sensor with its bulb, its value and its name.
//
// Design: docs/firmware/operator-test.md.
#pragma once
#include "host/views/test/test-view.h"
#include <string.h>

/// The ball sensors' station. A sensor's bulb lights while a ball lies on it and shows red while
/// it has failed. A tap on a tile chooses the sensor, whose levels the Arcade draws. The Arcade
/// also records the sensors: CLEAR measures every sensor over a clear track, BALL measures the
/// sensor of an item with a ball on it, SAVE saves the item's pair into the config, and ORDER sets
/// the read order from every pair. The layout comes from ball-sensors-test-view.yml.
class BallSensorsTestView : public TestView {
public:
    static constexpr uint8_t SENSORS = 16;   // the IR driver's channels

    /// What the player can press. CHOOSE comes with the sensor's place in the read order.
    enum Action : uint8_t { BACK, CHOOSE, CLEAR, BALL, SAVE, ORDER };
    static constexpr const char* ACTIONS[] = {"back", "choose"};
    /// The actions only the Arcade presses, numbered on after ACTIONS. BALL and SAVE come with
    /// the sensor's place in the read order.
    static constexpr const char* REMOTE[] = {"clear", "ball", "save", "order"};
    static constexpr const char* WIDGETS[] = {"back",   "state", "sensor",
                                              "chosen", "light", "measuring"};
    // Each level is in tenths of a converter step.
    static constexpr Value VALUES[] = {
        {"state", Kind::NUMBER},       // the device's controls::Light
        {"fault", Kind::TEXT},         // the device's failure, empty while it works
        {"note", Kind::TEXT},          // the last press's result, empty before one
        {"sensors", Kind::NUMBER},     // how many sensors the machine has
        {"measuring", Kind::NUMBER},   // 1 over a clear track, 2 with a ball, 0 at rest
        {"progress", Kind::NUMBER},    // how far the measurement has come, in percent
        {"cleared", Kind::NUMBER},     // 1 once a clear measurement has arrived
        {"channel", Kind::NUMBER},     // the chosen sensor's channel
        {"level", Kind::NUMBER},       // its latest value
        {"threshold", Kind::NUMBER},   // the start-up calibration's levels of it
        {"release", Kind::NUMBER},
        {"clear", Kind::NUMBER},
        {"ball", Kind::NUMBER},
        {"rec_clear", Kind::NUMBER},   // its clear and ball values measured since the start
        {"rec_ball", Kind::NUMBER},
        {"rec_noise", Kind::NUMBER},   // the noise of its clear measurement
        {"noise", Kind::NUMBER},       // the noise the start-up calibration measured
        {"name.0", Kind::TEXT},
        {"name.1", Kind::TEXT},   // the sensor's name
        {"name.2", Kind::TEXT},
        {"name.3", Kind::TEXT},
        {"name.4", Kind::TEXT},
        {"name.5", Kind::TEXT},
        {"name.6", Kind::TEXT},
        {"name.7", Kind::TEXT},
        {"name.8", Kind::TEXT},
        {"name.9", Kind::TEXT},
        {"name.10", Kind::TEXT},
        {"name.11", Kind::TEXT},
        {"name.12", Kind::TEXT},
        {"name.13", Kind::TEXT},
        {"name.14", Kind::TEXT},
        {"name.15", Kind::TEXT},
        {"light.0", Kind::NUMBER},
        {"light.1", Kind::NUMBER},   // a controls::Light: LIT
        {"light.2", Kind::NUMBER},
        {"light.3", Kind::NUMBER},   // with a ball on it, FAILED
        {"light.4", Kind::NUMBER},
        {"light.5", Kind::NUMBER},   // while it has failed
        {"light.6", Kind::NUMBER},
        {"light.7", Kind::NUMBER},
        {"light.8", Kind::NUMBER},
        {"light.9", Kind::NUMBER},
        {"light.10", Kind::NUMBER},
        {"light.11", Kind::NUMBER},
        {"light.12", Kind::NUMBER},
        {"light.13", Kind::NUMBER},
        {"light.14", Kind::NUMBER},
        {"light.15", Kind::NUMBER},
        {"value.0", Kind::NUMBER},
        {"value.1", Kind::NUMBER},   // its latest value in whole
        {"value.2", Kind::NUMBER},
        {"value.3", Kind::NUMBER},   // converter steps
        {"value.4", Kind::NUMBER},
        {"value.5", Kind::NUMBER},
        {"value.6", Kind::NUMBER},
        {"value.7", Kind::NUMBER},
        {"value.8", Kind::NUMBER},
        {"value.9", Kind::NUMBER},
        {"value.10", Kind::NUMBER},
        {"value.11", Kind::NUMBER},
        {"value.12", Kind::NUMBER},
        {"value.13", Kind::NUMBER},
        {"value.14", Kind::NUMBER},
        {"value.15", Kind::NUMBER},
        {"chosen.0", Kind::NUMBER},
        {"chosen.1", Kind::NUMBER},   // 1 for the chosen sensor
        {"chosen.2", Kind::NUMBER},
        {"chosen.3", Kind::NUMBER},
        {"chosen.4", Kind::NUMBER},
        {"chosen.5", Kind::NUMBER},
        {"chosen.6", Kind::NUMBER},
        {"chosen.7", Kind::NUMBER},
        {"chosen.8", Kind::NUMBER},
        {"chosen.9", Kind::NUMBER},
        {"chosen.10", Kind::NUMBER},
        {"chosen.11", Kind::NUMBER},
        {"chosen.12", Kind::NUMBER},
        {"chosen.13", Kind::NUMBER},
        {"chosen.14", Kind::NUMBER},
        {"chosen.15", Kind::NUMBER},
        {"pair.0", Kind::NUMBER},
        {"pair.1", Kind::NUMBER},   // 1 once a ball was measured on
        {"pair.2", Kind::NUMBER},
        {"pair.3", Kind::NUMBER},   // it since the start, 2 once
        {"pair.4", Kind::NUMBER},
        {"pair.5", Kind::NUMBER},   // the pair is saved
        {"pair.6", Kind::NUMBER},
        {"pair.7", Kind::NUMBER},
        {"pair.8", Kind::NUMBER},
        {"pair.9", Kind::NUMBER},
        {"pair.10", Kind::NUMBER},
        {"pair.11", Kind::NUMBER},
        {"pair.12", Kind::NUMBER},
        {"pair.13", Kind::NUMBER},
        {"pair.14", Kind::NUMBER},
        {"pair.15", Kind::NUMBER},
    };

    BallSensorsTestView() : TestView("ball-sensors-test-view", VALUES, ACTIONS) {
        remoteActions(REMOTE);
    }

    /// Sets how many sensors the next build draws a tile for.
    ///
    /// @param count  At most SENSORS. A larger count draws SENSORS tiles.
    void show(uint8_t count) { shown = count < SENSORS ? count : SENSORS; }

private:
    uint16_t items(const char* list) override { return strcmp(list, "sensors") == 0 ? shown : 0; }

    uint8_t shown = 0;
};
