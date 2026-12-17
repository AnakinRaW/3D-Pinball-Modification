// The way from the host's pages to the recording of the ball sensors. Service leads to the list of
// the sensors and to the recording of one of them. main.cpp hands the host's screens the IR
// recorder, which reaches the IR driver and the config, so the pages reach no driver.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include <stddef.h>
#include <stdint.h>

class SensorRecording {
public:
    static constexpr uint8_t SENSORS = 16;     // the IR driver's channels
    static constexpr size_t NAME_CHARS = 24;   // a sensor's name with its end, as "Top lane 2"

    /// Whether the config holds values of a sensor that the IR driver can take.
    enum class Recorded : uint8_t {
        YES,     // the config holds both values, and the start-up calibration took them
        NO,      // the config holds no values for the sensor
        AGAIN,   // the values no longer fit: the sensor moved in the read order, or the start-up
                 // calibration found it near neither value
    };

    /// Where the last measurement stands.
    enum class Step : uint8_t {
        REST,        // no measurement started since the start
        MEASURING,   // the readings are still arriving
        MEASURED,    // the readings arrived
        FAILED,      // the readings did not arrive
    };

    /// A ball sensor as the list shows it.
    struct Sensor {
        uint8_t channel = 0;          // the IR driver's channel
        char name[NAME_CHARS] = {};   // the config's name, or "Sensor" and the channel
        Recorded recorded = Recorded::NO;
    };

    /// Gets the ball sensors in their read order.
    ///
    /// @return  How many sensors the machine has, 0 without the IR driver's channels.
    virtual uint8_t sensors(Sensor (&out)[SENSORS]) const = 0;

    /// Starts measuring every sensor over a clear track.
    ///
    /// @return  False while a measurement runs and while the IR driver does not run.
    virtual bool measureClear() = 0;

    /// Starts measuring with a ball on one sensor.
    ///
    /// @return  False before a clear measurement has arrived, while a measurement runs, for a
    ///          channel the machine lacks and while the IR driver does not run.
    virtual bool measureBall(uint8_t channel) = 0;

    /// Gets where the last measurement stands.
    ///
    /// @param percent  Takes how far it has come, from 0 to 100.
    virtual Step step(int32_t& percent) const = 0;

    /// Saves a sensor's last clear value and last ball value into the config. The IR driver
    /// takes them at the next start.
    ///
    /// @return  nullptr once they are saved, otherwise why not, as a short sentence for the page,
    ///          at most 31 characters.
    virtual const char* save(uint8_t channel) = 0;

protected:
    ~SensorRecording() = default;
};
