// The stations' header brings the lamps ahead of the config, as FastLED needs.
#include "host/stations/stations.h"
#include "components/config-keys.h"
#include "components/config-settings.h"
#include "components/controls.h"
#include "host/file-system-access.h"
#include "host/ir-recorder.h"
#include "host/operator-test.h"
#include "host/sounds-access.h"
#include <Arduino.h>
#include <stdio.h>
#include <string.h>

namespace {
using Light = controls::Light;
constexpr int32_t PERCENT = 100;
constexpr uint32_t MS_PER_S = 1000;
constexpr uint32_t TENTHS_PER_S = 10;
constexpr int32_t GAIN_MAX = 128;   // AS5600 datasheet: the AGC's range in 5 V mode
constexpr float TENTHS = 10.0f;     // the ball sensors' levels go out in tenths of a step
constexpr float HALF = 0.5f;
/// The bumpers' coils, bit 0 for coil 0. The bumpers are the sensed solenoids.
constexpr uint8_t BUMPER_COILS = (1U << SolenoidDriver::SENSES) - 1;
constexpr int32_t MEASURING_CLEAR = 1;   // the ball sensors' "measuring"
constexpr int32_t MEASURING_BALL = 2;

/// Rounds a level in converter steps to the nearest tenth of a step.
int32_t tenths(float steps) {
    const float t = steps * TENTHS;
    return int32_t(t < 0 ? t - HALF : t + HALF);
}

int32_t lit(bool on) {
    return int32_t(on ? Light::LIT : Light::UNLIT);
}

/// Sets a value of an item, such as "pull.2".
void setItem(TestView& view, const char* name, uint8_t item, int32_t number) {
    char key[TestView::TEXT_CHARS];
    snprintf(key, sizeof key, "%s.%u", name, unsigned(item));
    view.set(key, number);
}

void setItemText(TestView& view, const char* name, uint8_t item, const char* text) {
    char key[TestView::TEXT_CHARS];
    snprintf(key, sizeof key, "%s.%u", name, unsigned(item));
    view.setText(key, text);
}

/// Divides and rounds toward minus infinity, so the turns count down past ZERO.
int32_t floorDiv(int32_t a, int32_t b) {
    const int32_t q = a / b;
    return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q;
}
}   // namespace

// ---- The sea lion's sensor

SeaLionStation::SeaLionStation(OperatorTest& test)
    : Station(test, shownView, deviceTiles::SEA_LION) {}

void SeaLionStation::start() {
    MagneticRotaryDriver& rotary = test.devices().rotary;
    rotary.watchMagnet(true);
    zero = rotary.position();
    lastPosition = uint32_t(zero);
    view.setText("direction", "at rest");
}

void SeaLionStation::refresh(uint32_t) {
    const MagneticRotaryDriver& rotary = test.devices().rotary;
    const int32_t steps = int32_t(uint32_t(rotary.position()) - uint32_t(zero));
    const int32_t inTurn =
        steps - floorDiv(steps, MagneticRotaryDriver::STEPS) * MagneticRotaryDriver::STEPS;
    const int32_t deci = inTurn * controls::DECIDEGREES / MagneticRotaryDriver::STEPS;
    view.set("needle", deci);
    view.set("degrees", deci / int32_t(TENTHS_PER_S));
    view.set("turns", floorDiv(steps, MagneticRotaryDriver::STEPS));
    view.set("steps", steps);
    const MagnetState m = rotary.magnet();
    view.set("magnet", int32_t(m.detected ? Light::WORKS : Light::FAILED));
    view.set("weak", m.tooWeak ? 1 : 0);
    view.set("strong", m.tooStrong ? 1 : 0);
    view.set("agc", int32_t(m.agc) * PERCENT / GAIN_MAX);
    view.set("gain", m.agc);
}

void SeaLionStation::watch(const DriverEvent& e) {
    if (e.type == DriverEventType::ROTOR_MOVED) {
        const uint32_t now = payload<DriverEventType::ROTOR_MOVED>(e);
        view.setText("direction", int32_t(now - lastPosition) >= 0 ? "steps up" : "steps down");
        lastPosition = now;
    } else if (e.type == DriverEventType::ROTOR_STOPPED) {
        view.setText("direction", "at rest");
    }
}

void SeaLionStation::press(uint8_t action, int32_t) {
    if (action == SeaLionTestView::ZERO) {
        zero = test.devices().rotary.position();
    }
}

void SeaLionStation::leave() {
    test.devices().rotary.watchMagnet(false);
}

// ---- The drain beam

DrainBeamStation::DrainBeamStation(OperatorTest& test)
    : Station(test, shownView, deviceTiles::DRAIN_BEAM) {}

void DrainBeamStation::refresh(uint32_t) {
    const bool blocked = test.devices().beam.blocked();
    view.set("blocked", lit(blocked));
    view.set("ball", blocked ? 1 : 0);
    view.set("clear", blocked ? 0 : 1);
}

void DrainBeamStation::press(uint8_t, int32_t) {}

// ---- The coils

SolenoidsStation::SolenoidsStation(OperatorTest& test)
    : Station(test, shownView, deviceTiles::SOLENOIDS) {}

void SolenoidsStation::start() {
    static const char* const NAMES[SolenoidsTestView::COILS] = {"Bumper 1", "Bumper 2", "Bumper 3",
                                                                "Scoop"};
    cycleNext = SolenoidsTestView::COILS;
    for (uint8_t c = 0; c < SolenoidsTestView::COILS; ++c) {
        pullMs[c] = test.devices().coils.pullMs(c);
        hits[c] = 0;
        setItemText(view, "name", c, NAMES[c]);
    }
}

void SolenoidsStation::refresh(uint32_t nowMs) {
    const SolenoidDriver& coils = test.devices().coils;
    const SolenoidDriver::Settings saved = solenoidSettings(test.devices().config);
    bool unsaved = false;
    for (uint8_t c = 0; c < SolenoidsTestView::COILS; ++c) {
        setItem(view, "pull", c, int32_t(pullMs[c]));
        setItem(view, "hits", c, int32_t(hits[c]));
        // The scoop has no contact, so its bulb stays dark.
        setItem(view, "ball", c, lit(c < SolenoidDriver::SENSES && coils.ballOn(c)));
        setItem(view, "chosen", c, (chosen & (1U << c)) != 0 ? 1 : 0);
        unsaved = unsaved || pullMs[c] != saved.pullMs[c];
    }
    view.set("unsaved", unsaved ? 1 : 0);
    const uint32_t left = test.armedLeftMs();
    view.set("armed", lit(left != 0));
    view.set("arm_left", int32_t((left + MS_PER_S - 1) / MS_PER_S));
    if (cycleNext < SolenoidsTestView::COILS && nowMs - cycleMs >= CYCLE_PAUSE_MS) {
        // A pull the test holds back waits for the next refresh.
        const char* refused = "";
        if (test.fire(cycleNext, refused)) {
            hits[cycleNext] = hits[cycleNext] + 1;
            cycleNext = uint8_t(cycleNext + 1);
            cycleMs = nowMs;
        }
    }
}

void SolenoidsStation::fire(uint8_t coils) {
    cycleNext = SolenoidsTestView::COILS;
    const char* refused = "";
    if (!test.fireTogether(coils, refused)) {
        note(refused);
        return;
    }
    for (uint8_t c = 0; c < SolenoidsTestView::COILS; ++c) {
        hits[c] = hits[c] + ((coils & (1U << c)) != 0 ? 1 : 0);
    }
}

void SolenoidsStation::step(uint8_t coils, bool longer) {
    for (uint8_t c = 0; c < SolenoidsTestView::COILS; ++c) {
        if ((coils & (1U << c)) == 0) {
            continue;
        }
        if (longer && pullMs[c] < SolenoidDriver::PULL_MAX_MS) {
            pullMs[c] = pullMs[c] + PULL_STEP_MS;
        } else if (!longer && pullMs[c] > SolenoidDriver::PULL_MIN_MS) {
            pullMs[c] = pullMs[c] - PULL_STEP_MS;
        }
    }
    apply();
}

void SolenoidsStation::apply() {
    SolenoidDriver::Settings s;
    memcpy(s.pullMs, pullMs, sizeof s.pullMs);
    test.devices().coils.configure(s);
    // The driver holds each time inside its range, which the page then shows.
    for (uint8_t c = 0; c < SolenoidsTestView::COILS; ++c) {
        pullMs[c] = test.devices().coils.pullMs(c);
    }
}

void SolenoidsStation::press(uint8_t action, int32_t value) {
    // The item's coil, no coil for an item past the last.
    const uint8_t coil = value >= 0 && value < int32_t(SolenoidsTestView::COILS)
                             ? uint8_t(1U << uint32_t(value))
                             : 0;
    switch (action) {
    case SolenoidsTestView::CHOOSE:
        chosen = chosen ^ coil;
        return;
    case SolenoidsTestView::MINUS:
        step(chosen, false);
        return;
    case SolenoidsTestView::PLUS:
        step(chosen, true);
        return;
    case SolenoidsTestView::FIRE:
        fire(chosen);
        return;
    case SolenoidsTestView::BUMPERS:
        fire(BUMPER_COILS);
        return;
    case SolenoidsTestView::FIRE_COIL:
        fire(coil);
        return;
    case SolenoidsTestView::SHORTER:
        step(coil, false);
        return;
    case SolenoidsTestView::LONGER:
        step(coil, true);
        return;
    case SolenoidsTestView::ARM:
        cycleNext = SolenoidsTestView::COILS;
        test.arm(test.armedLeftMs() == 0);
        return;
    case SolenoidsTestView::CYCLE:
        if (test.armedLeftMs() != 0) {
            note("Disarm the bumpers first");
            return;
        }
        cycleNext = 0;
        cycleMs = millis() - CYCLE_PAUSE_MS;
        return;
    case SolenoidsTestView::SAVE: {
        static const char* const KEYS[SolenoidsTestView::COILS] = {
            ConfigKey::SOLENOID_PULL_MS_0, ConfigKey::SOLENOID_PULL_MS_1,
            ConfigKey::SOLENOID_PULL_MS_2, ConfigKey::SOLENOID_PULL_MS_3};
        for (uint8_t c = 0; c < SolenoidsTestView::COILS; ++c) {
            if (!test.save(KEYS[c], pullMs[c])) {
                note("The config refuses the pull times");
                return;
            }
        }
        return;
    }
    default:
        return;
    }
}

void SolenoidsStation::watch(const DriverEvent& e) {
    if (e.type == DriverEventType::SOLENOID_HIT && e.source < SolenoidsTestView::COILS) {
        hits[e.source] = hits[e.source] + 1;
    }
}

void SolenoidsStation::leave() {
    cycleNext = SolenoidsTestView::COILS;
    test.arm(false);
    // A pull time the player did not save goes back to the config's.
    test.devices().coils.configure(solenoidSettings(test.devices().config));
}

// ---- The ball sensors

BallSensorsStation::BallSensorsStation(OperatorTest& test)
    : Station(test, shownView, deviceTiles::BALL_SENSORS) {}

void BallSensorsStation::open(lv_obj_t* layer) {
    count = test.devices().ir.driver().channels(numbers);
    shownView.show(count);
    Station::open(layer);
}

uint8_t BallSensorsStation::channelAt(int32_t place) const {
    return place >= 0 && place < int32_t(count) ? numbers[place] : BallSensorsTestView::SENSORS;
}

void BallSensorsStation::start() {
    SensorRecording::Sensor sensors[SensorRecording::SENSORS];
    const uint8_t n = test.devices().ir.sensors(sensors);
    for (uint8_t at = 0; at < n && at < count; ++at) {
        setItemText(view, "name", at, sensors[at].name);
    }
    view.set("sensors", count);
    chosen = chosen < count ? chosen : 0;
}

void BallSensorsStation::refresh(uint32_t) {
    IrRecorder& recorder = test.devices().ir;
    const IrSensing& ir = recorder.driver();
    const uint16_t failedParts = ir.failed().parts;
    for (uint8_t at = 0; at < count; ++at) {
        const uint8_t c = numbers[at];
        float value = 0.0f;
        setItem(view, "value", at, ir.latest(c, value) ? int32_t(value + HALF) : 0);
        uint32_t heldMs = 0;
        const bool failed = (failedParts & (1u << c)) != 0;
        setItem(view, "light", at,
                failed ? int32_t(Light::FAILED) : lit(ir.getState(c, heldMs) == IrState::BALL));
        setItem(view, "chosen", at, at == chosen ? 1 : 0);
        setItem(view, "pair", at, int32_t(recorder.pair(c)));
    }
    int32_t percent = 0;
    const bool running = recorder.step(percent) == SensorRecording::Step::MEASURING;
    view.set("measuring", !running                                           ? 0
                          : recorder.measuring() == SensorRecording::SENSORS ? MEASURING_CLEAR
                                                                             : MEASURING_BALL);
    view.set("progress", running ? percent : 0);
    view.set("cleared", recorder.clearMeasured() ? 1 : 0);
    view.set("noise", tenths(ir.noise()));
    const uint8_t c = channelAt(chosen);
    if (c == BallSensorsTestView::SENSORS) {
        return;
    }
    view.set("channel", c);
    float value = 0.0f;
    view.set("level", ir.latest(c, value) ? tenths(value) : 0);
    IrCalibration calibration = {};
    if (ir.calibration(c, calibration)) {
        view.set("threshold", tenths(calibration.threshold));
        view.set("release", tenths(calibration.release));
        view.set("clear", tenths(calibration.clear));
        view.set("ball", tenths(calibration.ball));
    }
    IrSurvey clear = {};
    IrSurvey ball = {};
    if (recorder.measured(c, clear, ball)) {
        view.set("rec_clear", tenths(clear.mean));
        view.set("rec_ball", tenths(ball.mean));
        view.set("rec_noise", tenths(clear.noise));
    }
}

void BallSensorsStation::press(uint8_t action, int32_t value) {
    IrRecorder& recorder = test.devices().ir;
    switch (action) {
    case BallSensorsTestView::CHOOSE:
        if (channelAt(value) != BallSensorsTestView::SENSORS) {
            chosen = uint8_t(value);
        }
        return;
    case BallSensorsTestView::CLEAR:
        if (!recorder.measureClear()) {
            note(recorder.reordered() ? "Restart the machine first" : "No measurement starts");
        }
        return;
    case BallSensorsTestView::BALL: {
        const uint8_t c = channelAt(value);
        if (c == BallSensorsTestView::SENSORS) {
            note("No such sensor");
            return;
        }
        chosen = uint8_t(value);
        if (!recorder.measureBall(c)) {
            note(recorder.reordered()        ? "Restart the machine first"
                 : !recorder.clearMeasured() ? "Measure the clear track first"
                                             : "No measurement starts");
        }
        return;
    }
    case BallSensorsTestView::SAVE: {
        const uint8_t c = channelAt(value);
        const char* why = c == BallSensorsTestView::SENSORS ? "No such sensor" : recorder.save(c);
        note(why != nullptr ? why : "Saved for the next start");
        return;
    }
    case BallSensorsTestView::ORDER: {
        uint8_t moved = 0;
        const char* why = recorder.order(moved);
        if (why != nullptr) {
            note(why);
            return;
        }
        if (moved == 0) {
            note("The order stands, saved");
            return;
        }
        char line[Station::NOTE_CHARS];
        snprintf(line, sizeof line, "%u moved: restart and record", unsigned(moved));
        note(line);
        return;
    }
    default:
        return;
    }
}

// ---- The separator

SeparatorStation::SeparatorStation(OperatorTest& test)
    : Station(test, shownView, deviceTiles::SEPARATOR) {}

void SeparatorStation::start() {
    static const char* const NAMES[SeparatorTestView::SETTINGS] = {"Start", "End", "Speed"};
    static const char* const UNITS[SeparatorTestView::SETTINGS] = {"deg", "deg", "deg/s"};
    const ServoDriver::Settings& s = test.devices().servo.configured();
    values[0] = s.startDeg;
    values[1] = s.endDeg;
    values[2] = int32_t(s.speedDegS);
    for (uint8_t i = 0; i < SeparatorTestView::SETTINGS; ++i) {
        setItemText(view, "name", i, NAMES[i]);
        setItemText(view, "unit", i, UNITS[i]);
    }
}

void SeparatorStation::refresh(uint32_t) {
    const ServoDriver::Settings saved = servoSettings(test.devices().config);
    for (uint8_t i = 0; i < SeparatorTestView::SETTINGS; ++i) {
        setItem(view, "value", i, values[i]);
    }
    const bool unsaved = values[0] != saved.startDeg || values[1] != saved.endDeg ||
                         values[2] != int32_t(saved.speedDegS);
    view.set("unsaved", unsaved ? 1 : 0);
    view.setText("position", test.devices().servo.position() == ServoDriver::Position::START
                                 ? "at the start"
                                 : "at the end");
}

void SeparatorStation::apply() {
    ServoDriver& servo = test.devices().servo;
    ServoDriver::Settings s;
    s.startDeg = uint8_t(values[0]);
    s.endDeg = uint8_t(values[1]);
    s.speedDegS = uint32_t(values[2]);
    servo.configure(s);
    // The driver holds each value inside its range, which the page then shows.
    values[0] = servo.configured().startDeg;
    values[1] = servo.configured().endDeg;
    values[2] = int32_t(servo.configured().speedDegS);
}

void SeparatorStation::press(uint8_t action, int32_t value) {
    const char* refused = "";
    const bool inList = value >= 0 && value < int32_t(SeparatorTestView::SETTINGS);
    const int32_t step = value == 2 ? SPEED_STEP_DEG_S : ANGLE_STEP_DEG;
    switch (action) {
    case SeparatorTestView::GO_START:
    case SeparatorTestView::GO_END: {
        const ServoDriver::Position to = action == SeparatorTestView::GO_START
                                             ? ServoDriver::Position::START
                                             : ServoDriver::Position::END;
        if (!test.moveServo(to, refused)) {
            note(refused);
        }
        return;
    }
    case SeparatorTestView::MINUS:
        if (inList && values[value] >= step) {
            values[value] = values[value] - step;
            apply();
        }
        return;
    case SeparatorTestView::PLUS:
        if (inList) {
            values[value] = values[value] + step;
            apply();
        }
        return;
    case SeparatorTestView::SAVE:
        if (!test.save(ConfigKey::SERVO_START_DEG, values[0]) ||
            !test.save(ConfigKey::SERVO_END_DEG, values[1]) ||
            !test.save(ConfigKey::SERVO_SPEED_DEG_S, values[2])) {
            note("The config refuses the settings");
        }
        return;
    default:
        return;
    }
}

void SeparatorStation::leave() {
    // The servo goes back to its start with the config's settings, so one the player did not
    // save is gone.
    test.parkServo();
}

// ---- The lights

LightsStation::LightsStation(OperatorTest& test) : Station(test, shownView, deviceTiles::LIGHTS) {}

void LightsStation::start() {
    // The station's patterns need the strips to themselves, so OFF leaves the machine dark.
    test.host().holdLights(true);
    Lamps& lamps = test.devices().lamps;
    if (single >= lamps.groups(LAYER).playfield.size()) {
        single = 0;
    }
    show(mode);
}

void LightsStation::show(Mode next) {
    static const char* const NAMES[] = {"off", "all on", "colors", "single lamp", "demo", "strip"};
    Lamps& lamps = test.devices().lamps;
    lamps.remove(LAYER);
    mode = next;
    LampGroups g = lamps.groups(LAYER);
    switch (mode) {
    case Mode::ALL_ON:
        g.playfield.set(Color::WHITE);
        g.ambient.set(Color::WHITE);
        break;
    case Mode::COLORS:
        color = 0;
        colorMs = millis();
        g.playfield.set(Color::RED);
        g.ambient.set(Color::RED);
        break;
    case Mode::SINGLE:
        lightSingle();
        break;
    case Mode::STRIP:
        lightStrip();
        break;
    case Mode::DEMO:
        g.playfield.run(Pattern::CHASE, Direction::UP, Color::RED, RUN_STEP_MS);
        g.ambient.run(Pattern::CHASE, Direction::UP, Color::BLUE, RUN_MM_PER_S);
        break;
    default:
        break;
    }
    view.setText("mode", NAMES[uint8_t(mode)]);
    view.set("lamps", int32_t(g.playfield.size()));
    view.set("strip", mode == Mode::STRIP ? int32_t(strip) + 1 : 0);
    if (mode != Mode::SINGLE) {
        view.setText("lamp", "");
    }
}

void LightsStation::lightSingle() {
    Lamps& lamps = test.devices().lamps;
    lamps.remove(LAYER);
    LampRange playfield = lamps.groups(LAYER).playfield;
    if (playfield.size() == 0) {
        view.setText("lamp", "no lamp");
        view.set("place", 0);
        return;
    }
    playfield[single].set(Color::WHITE);
    const char* name = lamps.lampName(playfield.lampOf(single));
    view.setText("lamp", name != nullptr ? name : "");
    view.set("place", int32_t(single) + 1);
}

void LightsStation::lightStrip() {
    LampGroups g = test.devices().lamps.groups(LAYER);
    Strip* const strips[STRIPS] = {&g.perimeterLeft, &g.perimeterRight, &g.ceiling};
    strips[strip]->set(Color::WHITE);
}

void LightsStation::refresh(uint32_t nowMs) {
    if (mode != Mode::COLORS || nowMs - colorMs < COLOR_MS) {
        return;
    }
    static const Color COLORS[] = {Color::RED, Color::GREEN, Color::BLUE, Color::WHITE};
    colorMs = nowMs;
    color = uint8_t((color + 1) % (sizeof COLORS / sizeof COLORS[0]));
    Lamps& lamps = test.devices().lamps;
    lamps.remove(LAYER);
    LampGroups g = lamps.groups(LAYER);
    g.playfield.set(COLORS[color]);
    g.ambient.set(COLORS[color]);
}

void LightsStation::press(uint8_t action, int32_t value) {
    const uint16_t count = test.devices().lamps.groups(LAYER).playfield.size();
    switch (action) {
    case LightsTestView::ALL_ON:
        show(Mode::ALL_ON);
        return;
    case LightsTestView::COLORS:
        show(Mode::COLORS);
        return;
    case LightsTestView::SINGLE:
        // The Arcade picks the lamp by its place from 1. A place past the last keeps the lamp.
        if (value >= 1 && value <= int32_t(count)) {
            single = uint16_t(value - 1);
        }
        show(Mode::SINGLE);
        return;
    case LightsTestView::STRIP:
        // The Arcade picks the strip from 1. A number past the last keeps the strip.
        if (value >= 1 && value <= int32_t(STRIPS)) {
            strip = uint8_t(value - 1);
        }
        show(Mode::STRIP);
        return;
    case LightsTestView::DEMO:
        show(Mode::DEMO);
        return;
    case LightsTestView::OFF:
        show(Mode::OFF);
        return;
    default:
        return;
    }
}

void LightsStation::leave() {
    mode = Mode::OFF;
    test.devices().lamps.remove(LAYER);
    test.host().holdLights(false);
}

// ---- The memory card

CardStation::CardStation(OperatorTest& test) : Station(test, shownView, deviceTiles::CARD) {
    for (size_t i = 0; i < FILE_BYTES; ++i) {
        // A pattern that differs from block to block and from byte to byte.
        written[i] = uint8_t(i * PATTERN_STEP + 1U);
    }
}

void CardStation::start() {
    if (step == Step::REST) {
        view.setText("result", "not written yet");
    }
}

void CardStation::refresh(uint32_t nowMs) {
    const Logger* logger = test.devices().logger;
    view.set("lost", logger != nullptr ? int32_t(logger->lost()) : 0);
    if (step == Step::REST || !request.ended()) {
        return;
    }
    if (request.status() != FileStatus::SUCCEEDED) {
        view.setText("result", step == Step::WRITING ? "the write failed" : "the read failed");
        step = Step::REST;
        return;
    }
    if (step == Step::WRITING) {
        memset(read, 0, sizeof read);
        FileSystemAccess::openFull(test.devices().files, FILE_PATH)
            .read(0, read, sizeof read, request);
        step = Step::READING;
        view.setText("result", "reading");
        return;
    }
    step = Step::REST;
    if (request.bytes() != FILE_BYTES || memcmp(read, written, FILE_BYTES) != 0) {
        view.setText("result", "the read differs");
        return;
    }
    char text[TestView::TEXT_CHARS];
    snprintf(text, sizeof text, "passed in %lu ms", static_cast<unsigned long>(nowMs - startedMs));
    view.setText("result", text);
}

void CardStation::press(uint8_t action, int32_t) {
    if (action != CardTestView::WRITE || step != Step::REST) {
        return;
    }
    startedMs = millis();
    FileSystemAccess::openFull(test.devices().files, FILE_PATH)
        .rewrite(written, sizeof written, request);
    step = Step::WRITING;
    view.setText("result", "writing");
}

// ---- The toggle switch

ToggleStation::ToggleStation(OperatorTest& test) : Station(test, shownView, deviceTiles::TOGGLE) {}

void ToggleStation::refresh(uint32_t) {
    const uint8_t position = test.devices().toggle.position();
    view.set("position", position);
    view.set("up", lit(position != 0));
}

void ToggleStation::press(uint8_t, int32_t) {}
