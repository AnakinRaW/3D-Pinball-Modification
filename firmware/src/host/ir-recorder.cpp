#include "ir-recorder.h"
#include "components/config-keys.h"
#include "logging/debug-log.h"
#include <Arduino.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr const char* CHANNEL = "channel";   // the fields of an entry of ir.channels
constexpr const char* CLEAR_BUILD = "clear_build";
constexpr const char* BALL_BUILD = "ball_build";
constexpr const char* ORDER = "order";
constexpr const char* SENSOR = "sensor";
constexpr uint32_t CYCLE_PHASES = 2;   // a lit phase and a dark one give a channel its value
constexpr uint32_t US_PER_MS = 1000;
constexpr int32_t PERCENT = 100;
constexpr int32_t RUNNING_MAX = PERCENT - 1;   // a measurement shows 100 only once it arrived
constexpr const char* RESTART_FIRST = "Restart the machine first.";
constexpr size_t SENSOR_NAME_CHARS = 16;   // the longest name ir.channels gives, with room
/// What the operator test calls each sensor, in the order of IrSensor. NONE has no title.
constexpr const char* SENSOR_TITLES[] = {
    "",       "Drain",  "Exit",     "Scoop",    "Top lane 1", "Top lane 2", "Top lane 3", "Ramp 1",
    "Ramp 2", "Ramp 3", "Inlane 1", "Inlane 2", "Inlane 3",   "Inlane 4",   "Orbit",
};
static_assert(sizeof SENSOR_TITLES / sizeof SENSOR_TITLES[0] == size_t(IrSensor::COUNT),
              "every sensor has a title");
}   // namespace

static_assert(SensorRecording::SENSORS == IrSensing::CHANNELS, "a sensor for each channel");

void IrRecorder::begin() {
    count = ir.channels(numbers);
    memset(entryOf, NONE, sizeof entryOf);
    char at[KEY_CHARS];
    const uint16_t entries = config.count(ConfigKey::IR_CHANNELS);
    for (uint16_t i = 0; i < entries; ++i) {
        snprintf(at, sizeof at, "%s.%u.%s", ConfigKey::IR_CHANNELS, unsigned(i), CHANNEL);
        const auto channel = config.get(at, 0, SENSORS - 1);
        // The IR driver takes a channel's first entry, so the recorder writes into that one.
        if (!channel.has_value() || entryOf[uint8_t(*channel)] != NONE) {
            continue;
        }
        const uint8_t c = uint8_t(*channel);
        entryOf[c] = uint8_t(i);
        snprintf(at, sizeof at, "%s.%u.%s", ConfigKey::IR_CHANNELS, unsigned(i), SENSOR);
        char name[SENSOR_NAME_CHARS];
        const IrSensor sensor =
            config.text(at, name, sizeof name) ? irSensorNamed(name) : IrSensor::NONE;
        snprintf(names[c], NAME_CHARS, "%s", SENSOR_TITLES[size_t(sensor)]);
    }
}

bool IrRecorder::has(uint8_t channel) const {
    for (uint8_t at = 0; at < count; ++at) {
        if (numbers[at] == channel) {
            return true;
        }
    }
    return false;
}

void IrRecorder::key(char (&out)[KEY_CHARS], uint8_t channel, const char* field) const {
    snprintf(out, sizeof out, "%s.%u.%s", ConfigKey::IR_CHANNELS, unsigned(entryOf[channel]),
             field);
}

uint8_t IrRecorder::sensors(Sensor (&out)[SENSORS]) const {
    for (uint8_t at = 0; at < count; ++at) {
        const uint8_t c = numbers[at];
        Sensor& s = out[at];
        s.channel = c;
        if (names[c][0] != '\0') {
            snprintf(s.name, sizeof s.name, "%s", names[c]);
        } else {
            snprintf(s.name, sizeof s.name, "Sensor %u", unsigned(c));
        }
        const unsigned bit = 1u << c;
        if ((moved & bit) != 0) {
            s.recorded = Recorded::AGAIN;
            continue;
        }
        if ((saved & bit) != 0) {
            s.recorded = Recorded::YES;
            continue;
        }
        bool built = false;
        if (entryOf[c] != NONE) {
            char at[KEY_CHARS];
            key(at, c, CLEAR_BUILD);
            const bool hasClear = config.get(at, 0, IrPhases::FULL_SCALE).has_value();
            key(at, c, BALL_BUILD);
            built = hasClear && config.get(at, 0, IrPhases::FULL_SCALE).has_value();
        }
        IrCalibration calibration = {};
        const bool calibrated = ir.calibration(c, calibration);
        s.recorded = !built                             ? Recorded::NO
                     : calibrated && calibration.failed ? Recorded::AGAIN
                                                        : Recorded::YES;
    }
    return count;
}

bool IrRecorder::measureClear() {
    if (current == Step::MEASURING || moved != 0 || !ir.startSurvey()) {
        DEBUG_LOG("IrRecorder: the clear measurement does not start\n");
        return false;
    }
    target = SENSORS;
    current = Step::MEASURING;
    startedMs = millis();
    return true;
}

bool IrRecorder::measureBall(uint8_t channel) {
    if (channel >= SENSORS || !has(channel) || !cleared || current == Step::MEASURING ||
        moved != 0) {
        DEBUG_LOG("IrRecorder: no ball measurement on %u, %s\n", unsigned(channel),
                  !cleared ? "no clear measurement" : "a measurement runs or no such sensor");
        return false;
    }
    if (!ir.startSurvey()) {
        DEBUG_LOG("IrRecorder: the IR driver starts no measurement\n");
        return false;
    }
    target = channel;
    current = Step::MEASURING;
    startedMs = millis();
    return true;
}

IrRecorder::Step IrRecorder::step(int32_t& percent) const {
    percent = current == Step::MEASURED ? PERCENT : 0;
    if (current == Step::MEASURING) {
        // A measurement takes IrSensing::CAL_READINGS cycles of two phases each.
        const uint32_t takesMs =
            IrSensing::CAL_READINGS * CYCLE_PHASES * ir.phase().phaseUs / US_PER_MS;
        const uint32_t tookMs = millis() - startedMs;
        percent = takesMs == 0 ? 0 : int32_t(uint64_t(tookMs) * PERCENT / takesMs);
        percent = percent > RUNNING_MAX ? RUNNING_MAX : percent;
    }
    return current;
}

void IrRecorder::update() {
    if (savePending && config.save()) {
        savePending = false;
    }
    if (current != Step::MEASURING) {
        return;
    }
    switch (ir.takeSurvey(results)) {
    case IrSurveyStatus::DONE:
        if (target == SENSORS) {
            memcpy(clearOf, results, sizeof clearOf);
            cleared = true;
        } else {
            ballOf[target] = results[target];
            balls = uint16_t(balls | (1u << target));
            saved = uint16_t(saved & ~(1u << target));
        }
        current = Step::MEASURED;
        return;
    case IrSurveyStatus::RUNNING:
        return;
    case IrSurveyStatus::FAILED:
    case IrSurveyStatus::NONE:
    default:
        DEBUG_LOG("IrRecorder: the measurement's readings did not arrive\n");
        current = Step::FAILED;
        return;
    }
}

IrRecorder::Pair IrRecorder::pair(uint8_t channel) const {
    if (channel >= SENSORS || (balls & (1u << channel)) == 0) {
        return Pair::NONE;
    }
    return (saved & (1u << channel)) != 0 ? Pair::SAVED : Pair::MEASURED;
}

bool IrRecorder::measured(uint8_t channel, IrSurvey& clear, IrSurvey& ball) const {
    if (channel >= SENSORS || !has(channel)) {
        return false;
    }
    clear = cleared ? clearOf[channel] : IrSurvey{};
    ball = (balls & (1u << channel)) != 0 ? ballOf[channel] : IrSurvey{};
    return true;
}

const char* IrRecorder::rounded(uint8_t channel, uint16_t& clear, uint16_t& ball) const {
    if (!cleared || (balls & (1u << channel)) == 0) {
        return "Measure clear and ball first.";
    }
    const long c = lroundf(clearOf[channel].mean);
    const long b = lroundf(ballOf[channel].mean);
    if (c < 0 || b > long(IrPhases::FULL_SCALE)) {
        return "It reads outside the range.";
    }
    // The IR driver takes a pair whose ball lies above the clear value, or under it for a beam
    // that a ball breaks.
    if (b == c) {
        return "The ball changes nothing.";
    }
    clear = uint16_t(c);
    ball = uint16_t(b);
    return nullptr;
}

void IrRecorder::requestSave() {
    if (!config.save()) {
        savePending = true;
    }
}

const char* IrRecorder::save(uint8_t channel) {
    if (channel >= SENSORS || !has(channel)) {
        DEBUG_LOG("IrRecorder: no sensor on channel %u\n", unsigned(channel));
        return "No such sensor.";
    }
    if (entryOf[channel] == NONE) {
        DEBUG_LOG("IrRecorder: ir.channels holds no entry of channel %u\n", unsigned(channel));
        return "The config lacks its entry.";
    }
    if (moved != 0) {
        DEBUG_LOG("IrRecorder: channel %u not saved, the read order changed\n", unsigned(channel));
        return RESTART_FIRST;
    }
    uint16_t clear = 0;
    uint16_t ball = 0;
    const char* why = rounded(channel, clear, ball);
    if (why != nullptr) {
        DEBUG_LOG("IrRecorder: channel %u not saved, %s\n", unsigned(channel), why);
        return why;
    }
    char at[KEY_CHARS];
    key(at, channel, CLEAR_BUILD);
    const bool clearSet = config.set(at, clear);
    key(at, channel, BALL_BUILD);
    if (!clearSet || !config.set(at, ball)) {
        DEBUG_LOG("IrRecorder: the config refuses channel %u's pair\n", unsigned(channel));
        return "The config refuses it.";
    }
    requestSave();
    saved = uint16_t(saved | (1u << channel));
    moved = uint16_t(moved & ~(1u << channel));
    return nullptr;
}

const char* IrRecorder::order(uint8_t& movedCount) {
    movedCount = 0;
    if (moved != 0) {
        DEBUG_LOG("IrRecorder: no order, the read order changed since the start\n");
        return RESTART_FIRST;
    }
    uint16_t clears[SENSORS] = {};
    uint16_t ballsAt[SENSORS] = {};
    for (uint8_t at = 0; at < count; ++at) {
        const uint8_t c = numbers[at];
        if (entryOf[c] == NONE) {
            DEBUG_LOG("IrRecorder: ir.channels holds no entry of channel %u\n", unsigned(c));
            return "The config lacks an entry.";
        }
        const char* why = rounded(c, clears[c], ballsAt[c]);
        if (why != nullptr) {
            DEBUG_LOG("IrRecorder: no order, channel %u: %s\n", unsigned(c), why);
            return "Record every sensor first.";
        }
    }
    // The places sorted by the swing a ball gives, the largest first. Equal swings keep their
    // places, so a sort that finds nothing to change moves no sensor.
    uint8_t sorted[SENSORS] = {};
    memcpy(sorted, numbers, count);
    for (uint8_t i = 1; i < count; ++i) {
        const uint8_t c = sorted[i];
        const int32_t swing = abs(int32_t(ballsAt[c]) - int32_t(clears[c]));
        uint8_t j = i;
        while (j > 0 &&
               abs(int32_t(ballsAt[sorted[j - 1]]) - int32_t(clears[sorted[j - 1]])) < swing) {
            sorted[j] = sorted[j - 1];
            j = uint8_t(j - 1);
        }
        sorted[j] = c;
    }
    char at[KEY_CHARS];
    for (uint8_t place = 0; place < count; ++place) {
        const uint8_t c = sorted[place];
        key(at, c, ORDER);
        if (!config.set(at, place)) {
            DEBUG_LOG("IrRecorder: the config refuses channel %u's order\n", unsigned(c));
            return "The config refuses it.";
        }
        const unsigned bit = 1u << c;
        if (numbers[place] != c) {
            // The new place changes what the sensor reads, so its pair no longer fits.
            key(at, c, CLEAR_BUILD);
            config.remove(at);
            key(at, c, BALL_BUILD);
            config.remove(at);
            moved = uint16_t(moved | bit);
            saved = uint16_t(saved & ~bit);
            movedCount = uint8_t(movedCount + 1);
            continue;
        }
        key(at, c, CLEAR_BUILD);
        const bool clearSet = config.set(at, clears[c]);
        key(at, c, BALL_BUILD);
        if (!clearSet || !config.set(at, ballsAt[c])) {
            DEBUG_LOG("IrRecorder: the config refuses channel %u's pair\n", unsigned(c));
            return "The config refuses it.";
        }
        saved = uint16_t(saved | bit);
        moved = uint16_t(moved & ~bit);
    }
    requestSave();
    return nullptr;
}
