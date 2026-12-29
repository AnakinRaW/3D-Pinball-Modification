#include "config-settings.h"
#include "components/config-keys.h"
#include "logging/logger.h"
#include <math.h>
#include <stdio.h>

constexpr size_t KEY_BYTES = 64;   // the longest key of a list entry's value, with its end
// the values of an entry of ir.channels
constexpr char IR_CHANNEL[] = "channel";
constexpr char IR_CLEAR_BUILD[] = "clear_build";
constexpr char IR_BALL_BUILD[] = "ball_build";
constexpr char IR_ORDER[] = "order";
constexpr char IR_SENSOR[] = "sensor";
constexpr char IR_INVERTED[] = "inverted";
constexpr size_t SENSOR_NAME_BYTES = 16;   // the longest sensor name, "top_lane_1", with room

SolenoidDriver::Settings solenoidSettings(const Config& config) {
    static constexpr const char* KEYS[SolenoidDriver::COILS] = {
        ConfigKey::SOLENOID_PULL_MS_0, ConfigKey::SOLENOID_PULL_MS_1, ConfigKey::SOLENOID_PULL_MS_2,
        ConfigKey::SOLENOID_PULL_MS_3};
    SolenoidDriver::Settings s;
    for (uint8_t c = 0; c < SolenoidDriver::COILS; ++c) {
        s.pullMs[c] = uint32_t(lround(config.get(KEYS[c], s.pullMs[c], SolenoidDriver::PULL_MIN_MS,
                                                 SolenoidDriver::PULL_MAX_MS)));
    }
    return s;
}

Sounds::Settings soundSettings(const Config& config) {
    Sounds::Settings s;
    s.musicVolume = float(config.get(ConfigKey::AUDIO_MUSIC_VOLUME, Sounds::MUSIC_VOLUME,
                                     Sounds::VOLUME_MIN, Sounds::VOLUME_MAX));
    s.effectsVolume = float(config.get(ConfigKey::AUDIO_EFFECTS_VOLUME, Sounds::EFFECTS_VOLUME,
                                       Sounds::VOLUME_MIN, Sounds::VOLUME_MAX));
    return s;
}

float screenLevel(const Config& config) {
    return float(config.get(ConfigKey::BACKLIGHT_BRIGHTNESS, Backlight::LEVEL_DEFAULT,
                            Backlight::LEVEL_MIN, Backlight::LEVEL_MAX));
}

/// Gets a touch controller's reading at an edge of the picture from the config.
///
/// @param key       The edge's key.
/// @param fallback  The edge's default.
static uint16_t touchEdge(const Config& config, const char* key, uint16_t fallback) {
    return uint16_t(lround(config.get(key, fallback, 0, Touch::RAW_MAX)));
}

ServoDriver::Settings servoSettings(const Config& config) {
    ServoDriver::Settings s;
    s.startDeg = uint8_t(lround(config.get(ConfigKey::SERVO_START_DEG, ServoDriver::START_DEG, 0,
                                           ServoDriver::ANGLE_LIMIT_DEG)));
    s.endDeg = uint8_t(lround(config.get(ConfigKey::SERVO_END_DEG, ServoDriver::Settings{}.endDeg,
                                         0, ServoDriver::ANGLE_LIMIT_DEG)));
    s.speedDegS =
        uint32_t(lround(config.get(ConfigKey::SERVO_SPEED_DEG_S, ServoDriver::SPEED_DEG_S,
                                   ServoDriver::SPEED_MIN_DEG_S, ServoDriver::SPEED_MAX_DEG_S)));
    return s;
}

Drain::Settings drainSettings(const Config& config) {
    Drain::Settings s;
    s.waitMs = uint32_t(lround(
        config.get(ConfigKey::DRAIN_WAIT_MS, s.waitMs, Drain::WAIT_MIN_MS, Drain::WAIT_MAX_MS)));
    s.rounds =
        uint8_t(lround(config.get(ConfigKey::DRAIN_JIGGLE_ROUNDS, s.rounds, 0, Drain::ROUNDS_MAX)));
    s.turns = uint8_t(lround(
        config.get(ConfigKey::DRAIN_JIGGLE_TURNS, s.turns, Drain::TURNS_MIN, Drain::TURNS_MAX)));
    s.turnDelayMs = uint32_t(lround(
        config.get(ConfigKey::DRAIN_JIGGLE_DELAY_MS, s.turnDelayMs, 0, Drain::DELAY_MAX_MS)));
    s.turnSpeedDegS =
        uint32_t(lround(config.get(ConfigKey::DRAIN_JIGGLE_SPEED_DEG_S, s.turnSpeedDegS,
                                   ServoDriver::SPEED_MIN_DEG_S, ServoDriver::SPEED_MAX_DEG_S)));
    return s;
}

Touch::Settings touchSettings(const Config& config) {
    Touch::Settings s;
    s.rawLeft = touchEdge(config, ConfigKey::TOUCH_LEFT_EDGE, Touch::RAW_LEFT);
    s.rawRight = touchEdge(config, ConfigKey::TOUCH_RIGHT_EDGE, Touch::RAW_RIGHT);
    s.rawTop = touchEdge(config, ConfigKey::TOUCH_TOP_EDGE, Touch::RAW_TOP);
    s.rawBottom = touchEdge(config, ConfigKey::TOUCH_BOTTOM_EDGE, Touch::RAW_BOTTOM);
    return s;
}

/// Gets a whole number of a list's entry, or a default where the entry has none.
///
/// @param list      The list's key, such as "ir.channels".
/// @param index     The entry's number.
/// @param name      The value's name in the entry, such as "order".
/// @param fallback  What an entry without the value gets.
/// @param max       The largest value it gets. A larger value counts as @p max.
static uint16_t entryNumber(const Config& config, const char* list, uint16_t index,
                            const char* name, uint16_t fallback, uint16_t max) {
    char key[KEY_BYTES];
    snprintf(key, sizeof key, "%s.%u.%s", list, unsigned(index), name);
    const std::optional<double> value = config.get(key, 0, max);
    return value.has_value() ? uint16_t(lround(*value)) : fallback;
}

uint8_t irChannels(const Config& config, IrChannelEntry (&entries)[IrSensing::CHANNELS]) {
    const uint16_t listed = config.count(ConfigKey::IR_CHANNELS);
    if (listed > IrSensing::CHANNELS) {
        logWarning("config", "%s holds %u entries, the first %u are taken", ConfigKey::IR_CHANNELS,
                   listed, IrSensing::CHANNELS);
    }
    const uint8_t n = listed > IrSensing::CHANNELS ? IrSensing::CHANNELS : uint8_t(listed);
    for (uint8_t i = 0; i < n; ++i) {
        IrChannelEntry& e = entries[i];
        // A channel past the last stays past it, so the driver leaves the entry out.
        const char* list = ConfigKey::IR_CHANNELS;
        e.channel =
            uint8_t(entryNumber(config, list, i, IR_CHANNEL, IrSensing::CHANNELS, UINT8_MAX));
        e.clearBuild = entryNumber(config, list, i, IR_CLEAR_BUILD, 0, IrPhases::FULL_SCALE);
        e.ballBuild = entryNumber(config, list, i, IR_BALL_BUILD, 0, IrPhases::FULL_SCALE);
        e.order = uint8_t(entryNumber(config, list, i, IR_ORDER, i, UINT8_MAX));
        char key[KEY_BYTES];
        char name[SENSOR_NAME_BYTES];
        snprintf(key, sizeof key, "%s.%u.%s", list, unsigned(i), IR_SENSOR);
        e.sensor = config.text(key, name, sizeof name) ? irSensorNamed(name) : IrSensor::NONE;
        snprintf(key, sizeof key, "%s.%u.%s", list, unsigned(i), IR_INVERTED);
        e.inverted = config.get(key, false);
    }
    return n;
}
