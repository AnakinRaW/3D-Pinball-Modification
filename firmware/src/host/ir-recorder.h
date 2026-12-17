// Records the ball sensors' values for the IR driver: every sensor over a clear track, then a ball
// on one sensor, and saves each sensor's pair into the config, where the IR driver finds it at the
// next start. A recording keeps the read order, so a recorded pair stays valid. order() sets the
// read order anew from the pairs of every sensor, the weakest sensor last.
//
// Service's pages record one sensor at a time through it, and the operator test's ball sensors
// station records every sensor for the Arcade. The main loop never waits for a measurement.
//
// Design: docs/firmware/drivers/ir-sensing.md.
#pragma once
#include "components/config.h"
#include "drivers/ir-sensing.h"
#include "host/sensor-recording.h"
#include <stddef.h>
#include <stdint.h>

class IrRecorder final : public SensorRecording {
public:
    /// What the recording holds of a sensor since the start.
    enum class Pair : uint8_t {
        NONE,       // no ball measured on the sensor
        MEASURED,   // a clear value and a ball value stand, not saved
        SAVED,      // the pair stands in the config
    };

    /// Creates the recorder over the IR driver and the config that holds ir.channels.
    IrRecorder(IrSensing& ir, Config& config) : ir(ir), config(config) {}

    IrRecorder(const IrRecorder&) = delete;
    IrRecorder& operator=(const IrRecorder&) = delete;

    /// Takes the sensors' names and their entries of ir.channels from the config.
    ///
    /// @note  The main task calls it once the config and the IR driver are configured.
    void begin();

    uint8_t sensors(Sensor (&out)[SENSORS]) const override;
    bool measureClear() override;
    bool measureBall(uint8_t channel) override;
    Step step(int32_t& percent) const override;
    const char* save(uint8_t channel) override;

    /// Sets the read order from the pairs measured since the start, the sensor whose ball moves
    /// its value most read first and the weakest read last, and saves it into the config.
    ///
    /// A sensor that keeps its place keeps its pair, which is saved. A sensor that moves loses
    /// its values in the config, since the new place changes what it reads, and counts as
    /// Recorded::AGAIN until it is recorded again after the next start.
    ///
    /// The IR driver reads in the new order from the next start. Until then a sensor that moved
    /// would be measured at its old place, so every measurement and every save is refused once a
    /// sensor moved.
    ///
    /// @param movedCount  Takes how many sensors moved.
    /// @return            nullptr once the order is saved, otherwise why not, as a short
    ///                    sentence. Every sensor needs a pair, and the config an entry of each.
    const char* order(uint8_t& movedCount);

    /// Hands a measurement's readings over once they have arrived, and retries a save that an
    /// earlier save of the config held up.
    ///
    /// @note  The main loop calls it once per pass.
    void update();

    /// Gets the IR driver, whose live values the operator test shows.
    IrSensing& driver() const { return ir; }

    /// Gets what the recording holds of a sensor.
    Pair pair(uint8_t channel) const;

    /// Gets a sensor's last clear measurement and last ball measurement, in converter steps.
    ///
    /// @param clear  Takes the clear one, zeros before a clear measurement.
    /// @param ball   Takes the ball one, zeros where no ball was measured on the sensor.
    /// @return       False for a channel the machine lacks.
    bool measured(uint8_t channel, IrSurvey& clear, IrSurvey& ball) const;

    /// Gets whether a clear measurement has arrived since the start.
    bool clearMeasured() const { return cleared; }

    /// Gets whether order() moved a sensor since the start, which only a restart lets the IR
    /// driver take.
    bool reordered() const { return moved != 0; }

    /// Gets the channel the measurement that runs takes a ball on, SENSORS for the clear one or
    /// while none runs.
    uint8_t measuring() const { return current == Step::MEASURING ? target : SENSORS; }

private:
    static constexpr uint8_t NONE = 0xFF;     // no entry of ir.channels
    static constexpr size_t KEY_CHARS = 64;   // the longest key of an entry with its end

    /// Gets whether the machine has the channel.
    bool has(uint8_t channel) const;

    /// Writes the key of a field of the channel's entry, such as "ir.channels.3.order".
    void key(char (&out)[KEY_CHARS], uint8_t channel, const char* field) const;

    /// Rounds a pair to the config's whole steps and checks that the ball lies above the clear
    /// value.
    ///
    /// @return  nullptr where it does, otherwise why not.
    const char* rounded(uint8_t channel, uint16_t& clear, uint16_t& ball) const;

    /// Saves the config, or marks the save for update() while an earlier save is written.
    void requestSave();

    IrSensing& ir;
    Config& config;
    uint8_t count = 0;                      // the machine's sensors
    uint8_t numbers[SENSORS] = {};          // their channels in the read order
    uint8_t entryOf[SENSORS] = {};          // each channel's entry of ir.channels, NONE for none
    char names[SENSORS][NAME_CHARS] = {};   // each channel's name, empty for none
    IrSurvey clearOf[SENSORS] = {};
    IrSurvey ballOf[SENSORS] = {};
    IrSurvey results[SENSORS] = {};   // the measurement's readings as they arrive
    bool cleared = false;             // a clear measurement arrived
    uint16_t balls = 0;               // a bit per channel with a ball measured
    uint16_t saved = 0;               // a bit per channel whose pair the config holds
    uint16_t moved = 0;               // a bit per channel that order() moved
    Step current = Step::REST;
    uint8_t target = SENSORS;   // the ball's channel, SENSORS for a clear track
    uint32_t startedMs = 0;     // millis() at the measurement's start
    bool savePending = false;
};
