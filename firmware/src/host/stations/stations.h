// The operator test's stations, one for each device the firmware drives that a test checks: the sea
// lion's sensor, the drain beam, the coils, the ball sensors, the separator, the lights, the memory
// card and the toggle switch. Each station moves its device only through the driver's calls.
//
// Design: docs/firmware/operator-test.md.
#pragma once
// FastLED takes Arduino's macros, which arduino_freertos.h behind <mutex> in config.h hides, so the
// lamps come first.
#include "components/lamps.h"
#include "drivers/storage-service.h"
#include "game/layer.h"
#include "host/stations/station.h"
#include "host/views/test/ball-sensors-test-view.h"
#include "host/views/test/solenoids-test-view.h"
#include "host/views/test/card-test-view.h"
#include "host/views/test/drain-beam-test-view.h"
#include "host/views/test/lights-test-view.h"
#include "host/views/test/sea-lion-test-view.h"
#include "host/views/test/separator-test-view.h"
#include "host/views/test/toggle-test-view.h"

/// The sea lion's sensor: where the rod points, how far it turned and what the sensor makes of the
/// magnet. The sensor reads the magnet only while the station shows.
class SeaLionStation final : public Station {
public:
    explicit SeaLionStation(OperatorTest& test);
    void watch(const DriverEvent& e) override;
    void leave() override;

private:
    void start() override;
    void refresh(uint32_t nowMs) override;
    void press(uint8_t action, int32_t value) override;
    SeaLionTestView shownView;
    int32_t zero = 0;            // the sensor's position ZERO marked
    uint32_t lastPosition = 0;   // the position the last ROTOR_MOVED carried
};

/// The drain beam: whether something breaks it now.
class DrainBeamStation final : public Station {
public:
    explicit DrainBeamStation(OperatorTest& test);

private:
    void refresh(uint32_t nowMs) override;
    void press(uint8_t action, int32_t value) override;
    DrainBeamTestView shownView;
};

/// The coils: a pull of the chosen coils together on FIRE, of the three bumpers on BUMPERS and of
/// each coil in turn on CYCLE, the bumpers' contacts armed for OperatorTest::ARM_MS on ARM, and the
/// pull times, which SAVE writes into the config.
class SolenoidsStation final : public Station {
public:
    static constexpr uint32_t CYCLE_PAUSE_MS = 1000;   // a decision: one pull a second
    static constexpr uint32_t PULL_STEP_MS = 1;        // a press of MINUS or PLUS

    explicit SolenoidsStation(OperatorTest& test);
    void watch(const DriverEvent& e) override;
    void leave() override;

private:
    void start() override;
    void refresh(uint32_t nowMs) override;
    void press(uint8_t action, int32_t value) override;

    /// Fires the coils of @p coils together, bit 0 for coil 0, or notes why the test refused.
    void fire(uint8_t coils);

    /// Lengthens the pull time of each coil of @p coils by PULL_STEP_MS, or shortens it.
    void step(uint8_t coils, bool longer);

    /// Hands the driver the pull times the page shows.
    void apply();

    SolenoidsTestView shownView;
    uint32_t pullMs[SolenoidsTestView::COILS] = {};
    uint32_t hits[SolenoidsTestView::COILS] = {};
    uint8_t chosen = 1;      // the coils MINUS, PLUS and FIRE act on, bit 0 for coil 0
    uint8_t cycleNext = 0;   // the coil CYCLE pulls next, COILS while CYCLE rests
    uint32_t cycleMs = 0;    // millis() at CYCLE's last pull
};

/// The ball sensors: each sensor's value and whether a ball lies on it, and the recording the
/// Arcade runs through the IR recorder.
class BallSensorsStation final : public Station {
public:
    explicit BallSensorsStation(OperatorTest& test);

    /// Draws a tile for each sensor the IR driver reads, then opens as every station does.
    void open(lv_obj_t* layer) override;

private:
    void start() override;
    void refresh(uint32_t nowMs) override;
    void press(uint8_t action, int32_t value) override;

    /// Gets the channel at a place in the read order, SENSORS for a place past the last.
    uint8_t channelAt(int32_t place) const;

    BallSensorsTestView shownView;
    uint8_t count = 0;
    uint8_t numbers[BallSensorsTestView::SENSORS] = {};   // the channels in the read order
    uint8_t chosen = 0;                                   // the chosen sensor's place
};

/// The separator: the servo moved to either end, and its angles and speed, which SAVE writes into
/// the config.
class SeparatorStation final : public Station {
public:
    static constexpr uint8_t ANGLE_STEP_DEG = 1;      // a press of MINUS or PLUS on an angle
    static constexpr uint8_t SPEED_STEP_DEG_S = 10;   // a press of MINUS or PLUS on the speed

    explicit SeparatorStation(OperatorTest& test);
    void leave() override;

private:
    void start() override;
    void refresh(uint32_t nowMs) override;
    void press(uint8_t action, int32_t value) override;

    /// Hands the driver the settings the page shows.
    void apply();

    SeparatorTestView shownView;
    int32_t values[SeparatorTestView::SETTINGS] = {};   // the start, the end and the speed
};

/// The lights: every lamp white, the colors in turn, one lamp or one strip alone, and a run along
/// every strip.
class LightsStation final : public Station {
public:
    /// The test's lamps, over every show of the host
    static constexpr Layer LAYER = {5, 3};
    static constexpr uint32_t COLOR_MS = 1000;      // a decision: a color a second
    static constexpr uint16_t RUN_STEP_MS = 100;    // the playfield's run, a lamp each step
    static constexpr uint16_t RUN_MM_PER_S = 600;   // the strips' run

    explicit LightsStation(OperatorTest& test);
    void leave() override;

private:
    enum class Mode : uint8_t { OFF, ALL_ON, COLORS, SINGLE, DEMO, STRIP };
    static constexpr uint8_t STRIPS = 3;   // the left perimeter, the right perimeter, the ceiling

    void start() override;
    void refresh(uint32_t nowMs) override;
    void press(uint8_t action, int32_t value) override;

    /// Starts a mode in place of the one that runs.
    void show(Mode next);

    /// Lights the lamp SINGLE shows.
    void lightSingle();

    /// Lights the strip STRIP shows.
    void lightStrip();

    LightsTestView shownView;
    Mode mode = Mode::OFF;
    uint16_t single = 0;    // the lamp SINGLE lights
    uint8_t strip = 0;      // the strip STRIP lights, from 0
    uint8_t color = 0;      // the color COLORS shows
    uint32_t colorMs = 0;   // millis() when COLORS changed its color
};

/// The memory card: a test file written, read back and compared, and the log's lost lines.
class CardStation final : public Station {
public:
    static constexpr const char* FILE_PATH = "/operator-test.txt";
    static constexpr size_t FILE_BYTES = 512;   // a decision: one block of the card
    static constexpr size_t PATTERN_STEP = 7;   // a step between two bytes that no block repeats

    explicit CardStation(OperatorTest& test);

private:
    enum class Step : uint8_t { REST, WRITING, READING };

    void start() override;
    void refresh(uint32_t nowMs) override;
    void press(uint8_t action, int32_t value) override;
    CardTestView shownView;
    FileRequest request;
    Step step = Step::REST;
    uint32_t startedMs = 0;
    uint8_t written[FILE_BYTES] = {};
    uint8_t read[FILE_BYTES] = {};
};

/// The toggle switch: its position.
class ToggleStation final : public Station {
public:
    explicit ToggleStation(OperatorTest& test);

private:
    void refresh(uint32_t nowMs) override;
    void press(uint8_t action, int32_t value) override;
    ToggleTestView shownView;
};
