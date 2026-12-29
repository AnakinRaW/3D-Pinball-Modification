// The servo driver of firmware/src/drivers/servo-driver.h for the tests that run on the computer:
// the same interface, ranges and travel time, with moveTo() noting the target instead of driving a
// pulse. PWMServoT4 needs the Teensy's timers, so the real driver builds only for the Teensy.
#pragma once
#include <Arduino.h>
#include "drivers/driver-base.h"

class ServoDriver : public Driver {
public:
    enum class Position : uint8_t { START, END };

    static constexpr uint8_t ANGLE_LIMIT_DEG = 80;
    static constexpr uint8_t START_DEG = 14;
    static constexpr uint32_t SPEED_DEG_S = 600;
    static constexpr uint32_t SPEED_MIN_DEG_S = 10;
    static constexpr uint32_t SPEED_MAX_DEG_S = 600;

    struct Settings {
        uint8_t startDeg = START_DEG;
        uint8_t endDeg = END_DEG;
        uint32_t speedDegS = SPEED_DEG_S;
    };

    /// Holds each value inside its range, as the real driver does.
    void configure(const Settings& s) {
        settings.startDeg = s.startDeg > ANGLE_LIMIT_DEG ? ANGLE_LIMIT_DEG : s.startDeg;
        settings.endDeg = s.endDeg > ANGLE_LIMIT_DEG ? ANGLE_LIMIT_DEG : s.endDeg;
        settings.speedDegS = s.speedDegS < SPEED_MIN_DEG_S   ? SPEED_MIN_DEG_S
                             : s.speedDegS > SPEED_MAX_DEG_S ? SPEED_MAX_DEG_S
                                                             : s.speedDegS;
        configures = configures + 1;
    }

    const Settings& configured() const { return settings; }

    bool begin() override {
        begun = true;
        return true;
    }

    /// Notes the target and the config's speed, and counts the move.
    void moveTo(Position target) { moveTo(target, settings.speedDegS); }

    /// Notes the target and the speed, held inside its range, and counts the move.
    void moveTo(Position target, uint32_t speedDegS) {
        lastTarget = target;
        lastSpeedDegS = held(speedDegS);
        moves = moves + 1;
    }

    Position position() const { return lastTarget; }

    /// The real driver's travel time at the config's speed.
    uint32_t travelMs() const { return travelMs(settings.speedDegS); }

    /// The real driver's travel time: the span at the speed, in whole frames of 20 ms.
    uint32_t travelMs(uint32_t speedDegS) const {
        const uint32_t spanDeg = settings.startDeg > settings.endDeg
                                     ? settings.startDeg - settings.endDeg
                                     : settings.endDeg - settings.startDeg;
        const uint32_t stepMdeg = held(speedDegS) * FRAME_MS;
        return (spanDeg * MDEG_PER_DEG + stepMdeg - 1) / stepMdeg * FRAME_MS;
    }

    Fault failed() const override { return {stuck, 0}; }

    // ---- For the tests

    uint32_t moves = 0;           // the calls of moveTo()
    uint32_t lastSpeedDegS = 0;   // the speed of the last moveTo()
    uint32_t configures = 0;      // the calls of configure()
    bool begun = false;
    bool stuck = false;   // the fault failed() reports

private:
    static constexpr uint8_t END_DEG = 65;
    static constexpr uint32_t FRAME_MS = 20;
    static constexpr uint32_t MDEG_PER_DEG = 1000;

    /// Holds a speed inside its range, as the real driver does.
    static uint32_t held(uint32_t speedDegS) {
        return speedDegS < SPEED_MIN_DEG_S   ? SPEED_MIN_DEG_S
               : speedDegS > SPEED_MAX_DEG_S ? SPEED_MAX_DEG_S
                                             : speedDegS;
    }

    Settings settings;
    Position lastTarget = Position::START;
};
