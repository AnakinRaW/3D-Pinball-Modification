#include "config-settings.h"
#include "components/config-keys.h"
#include <math.h>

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

Touch::Settings touchSettings(const Config& config) {
    Touch::Settings s;
    s.rawLeft = touchEdge(config, ConfigKey::TOUCH_LEFT_EDGE, Touch::RAW_LEFT);
    s.rawRight = touchEdge(config, ConfigKey::TOUCH_RIGHT_EDGE, Touch::RAW_RIGHT);
    s.rawTop = touchEdge(config, ConfigKey::TOUCH_TOP_EDGE, Touch::RAW_TOP);
    s.rawBottom = touchEdge(config, ConfigKey::TOUCH_BOTTOM_EDGE, Touch::RAW_BOTTOM);
    return s;
}
