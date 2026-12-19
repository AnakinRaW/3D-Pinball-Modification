// Reports the balls over the IR reflective sensors. The emitters pulse, and every channel is read
// once with its emitter lit and once with it dark. The difference of the two holds only the
// emitter's light, so the room's light drops out of it. A ball over a sensor raises that
// difference. The driver publishes BALL_DETECTED once a ball has arrived over a channel and
// BALL_RELEASED once it has gone, however busy the main loop is.
//
// At every start the driver measures each channel and fits its thresholds to what the channel
// returns that day. A channel whose emitter gives no light is reported failed.
//
// Design: docs/firmware/drivers/ir-sensing.md.
#pragma once
#include <Arduino.h>
#include "core/event-queue.h"
#include "drivers/driver-base.h"
#include "drivers/ir-phase-plan.h"
#include "drivers/ir-phases.h"

/// The sensor a channel serves on the playfield, which an entry of ir.channels names. The pinball
/// events number the top lanes, the ramps and the inlanes from the left, and so do these.
enum class IrSensor : uint8_t {
    NONE,    // the entry names no sensor
    DRAIN,   // the break beam across the drain, which a ball crosses quickly
    EXIT,    // past the ball separator, at the entry to the plunger lane
    SCOOP,   // the scoop's resting ball
    TOP_LANE_1,
    TOP_LANE_2,
    TOP_LANE_3,
    RAMP_1,   // the green ramp
    RAMP_2,   // the blue ramp
    RAMP_3,   // the red ramp
    INLANE_1,
    INLANE_2,
    INLANE_3,
    INLANE_4,
    ORBIT,
    COUNT,   // one past the last sensor
};

/// The names ir.channels gives the sensors, in the order of IrSensor, such as "top_lane_1" for
/// TOP_LANE_1. NONE has the empty name.
inline constexpr const char* IR_SENSOR_NAMES[] = {
    "",       "drain",  "exit",     "scoop",    "top_lane_1", "top_lane_2", "top_lane_3", "ramp_1",
    "ramp_2", "ramp_3", "inlane_1", "inlane_2", "inlane_3",   "inlane_4",   "orbit",
};
static_assert(sizeof IR_SENSOR_NAMES / sizeof IR_SENSOR_NAMES[0] == size_t(IrSensor::COUNT),
              "every sensor has a name");

/// Gets the sensor ir.channels names.
///
/// @param name  The name, such as "scoop".
/// @return      NONE for nullptr and for a name no sensor has.
IrSensor irSensorNamed(const char* name);

/// One channel as the build step measured it, an entry of ir.channels.
struct IrChannelEntry {
    uint8_t channel;       // the number the game uses for the sensor, under IrSensing::CHANNELS
    uint16_t clearBuild;   // the channel's value over a clear track, in converter steps
    uint16_t ballBuild;    // the same with a ball on it, under clearBuild where inverted
    uint8_t order;         // the channel's place in the read order, the lowest read first
    IrSensor sensor;       // the sensor the channel serves
    bool inverted;         // a ball lowers the channel's value, as a beam across the track
};

/// What a channel last reported.
enum class IrState : uint8_t {
    CLEAR,   // no ball lies over the channel
    BALL,    // a ball lies over the channel
};

/// What the start-up calibration set a channel to, in converter steps.
struct IrCalibration {
    bool failed;       // the channel read near neither of its build values, or has none
    float scale;       // what the channel returns today against the build step
    float clear;       // its value over a clear track today
    float ball;        // its value with a ball on it today
    float threshold;   // a ball is detected above it
    float release;     // a ball is released under it
};

/// A channel's value over a run of readings, in converter steps.
struct IrSurvey {
    float mean;    // the mean of the readings
    float noise;   // their standard deviation
};

/// What a faked channel reads in place of its sensor.
enum class IrFake : uint8_t {
    OFF,     // the sensor's readings
    CLEAR,   // the channel's value over a clear track
    BALL,    // the channel's value with a ball on it
};

/// How a survey that startSurvey() began stands.
enum class IrSurveyStatus : uint8_t {
    NONE,      // no survey runs
    RUNNING,   // the readings are still arriving
    DONE,      // the results are written
    FAILED,    // the readings did not arrive in twice their time
};

class IrSensing : public Driver {
public:
    static constexpr uint8_t CHANNELS = IrPhases::INPUTS;
    /// ir-sensing.md, At start-up: the cycles left out while the sensors and the converters'
    /// reference settle
    static constexpr uint32_t SETTLE_CYCLES = 5;
    static constexpr uint32_t CAL_READINGS = 200;   // ir-reflective model: n_cal
    /// ir-sensing.md, Device faults: a channel whose value stays this long under the share
    /// FAULT_SHARE of its clear value has failed
    static constexpr uint32_t FAULT_MS = 1000;
    static constexpr float FAULT_SHARE = 0.5f;
    /// A channel reads near a build value while it lies within this factor of it. Drift moves a
    /// value by tens of per cent, and a ball moves it by several times.
    static constexpr float NEAR_FACTOR = 2.0f;
    /// The least noise a value carries, in steps. Each of its three readings is rounded to a
    /// whole step, which spreads a reading by 1 / sqrt(12) of a step. The value takes the lit
    /// reading whole and each dark reading by half, which gives sqrt(1.5 / 12).
    static constexpr float ROUNDING_NOISE = 0.35355339f;
    /// ir-sensing.md, At start-up: the release threshold stays this many times the noise above
    /// the clear value, or a ball that leaves is never released
    static constexpr float CLEAR_MARGIN = 2.0f;
    /// ir-sensing.md, At start-up: the release threshold lies at least this share of the gap
    /// between the clear value and the ball value under the detection threshold, so a ball that
    /// settles on the sensor and rocks there is not released
    static constexpr float RELEASE_SHARE = 0.25f;
    /// Readings the phases leave out are warned of at once and then at most once in this time,
    /// so a phase too short for its block does not crowd the 16 warnings the screen shows.
    static constexpr uint32_t MISSED_WARNING_MS = 60000;

    /// The flags of failed()'s code, one for each reason a channel fails. A channel lacks build
    /// values in its entry.
    static constexpr uint32_t NO_BUILD_VALUES = 1u << 0;
    /// A channel read near neither of its build values at begin().
    static constexpr uint32_t FAR_FROM_BUILD = 1u << 1;
    /// A channel's clear and ball values lay too close for its thresholds at every phase.
    static constexpr uint32_t NO_ROOM = 1u << 2;
    /// A channel's value has stayed low, so its emitter gives no light.
    static constexpr uint32_t DARK = 1u << 3;

    /// Creates a driver that reads through @p phases and publishes into @p queue.
    ///
    /// @param phases  Runs the phases and reads the converters.
    /// @param queue   The event queue that begin() attaches the driver's events to.
    IrSensing(IrPhases& phases, EventQueue& queue) : phases(phases), queue(queue) {
        for (uint8_t& place : placeOf) {
            place = NONE;
        }
    }

    /// Takes the channels of the machine, which begin() then reads.
    ///
    /// Every entry registers its channel, and the channels are read in the order of their order
    /// fields. An entry whose channel lies outside the range is left out, and so is a later entry
    /// of a channel an earlier one named. On an inverted entry a ball lowers the value, so its
    /// ballBuild lies under its clearBuild, and on any other entry above it. An entry whose
    /// figures lie the other way round, equal each other or lie above IrPhases::FULL_SCALE
    /// registers its channel without figures: the channel is read and counts as failed, and it
    /// reports no ball. A later entry that names a sensor an earlier one named keeps its channel
    /// and serves no sensor. The DRAIN entry's channel reports a ball after a single reading past
    /// its threshold, so a fast ball through the drain is seen. begin() writes one warning for
    /// each of the five mistakes.
    ///
    /// @param entries  The entries of ir.channels. They are copied.
    /// @param count    How many entries @p entries holds.
    /// @note           The main task calls it before begin(). After begin() it does nothing.
    void configure(const IrChannelEntry* entries, uint8_t count);

    /// Starts the phases, measures every channel and sets its thresholds, and publishes
    /// BALL_DETECTED and BALL_RELEASED from then on.
    ///
    /// The calibration averages CAL_READINGS readings a channel, which takes a quarter of a
    /// second at the shortest phase. A channel that reads near neither of its build values counts
    /// as failed until the next start. Where the noise leaves a channel's thresholds too little
    /// room, the driver starts over with the next longer phase, up to the stock machine's. A
    /// channel that still lacks the room then counts as failed as well. A failed channel reports
    /// no ball until the next start, unless fake() sets its value. A second call returns what the
    /// first returned.
    ///
    /// @return  False when the event queue takes no further queue, when no channel is
    ///          registered, when the hardware is held, when the channels do not fit a phase and
    ///          when no readings arrive.
    /// @note    The main task calls it after FreeRTOS has started. It waits for the calibration.
    bool begin() override;

    /// Gets a channel's state and how long the channel has held it.
    ///
    /// @param channel  The channel's number.
    /// @param heldMs   Receives the milliseconds since the state last changed, or since begin()
    ///                 where it has not changed.
    /// @return         IrState::CLEAR with @p heldMs 0 for a channel that is not registered,
    ///                 before begin() and after a failed begin().
    /// @note           Any task or interrupt may call it.
    IrState getState(uint8_t channel, uint32_t& heldMs) const;

    /// Gets one bit per failed channel, the bit of channel 0 lowest.
    ///
    /// A channel fails for good at begin() as that function states. A channel also fails while
    /// its value has stayed under the share FAULT_SHARE of its clear value for FAULT_MS, since a
    /// ball only raises the value, and works again once the value is back. An inverted channel
    /// reads a dark emitter as a ball, so this rule leaves it out. The code holds the flag of each
    /// reason a channel fails for, NO_BUILD_VALUES, FAR_FROM_BUILD, NO_ROOM and DARK. No channel
    /// is reported after a failed begin().
    Fault failed() const override;

    /// Gets what the calibration set a channel to.
    ///
    /// @param channel  The channel's number.
    /// @param result   Receives the calibration. A channel without figures gets failed alone.
    /// @return         False for a channel that is not registered, before begin() and after a
    ///                 failed begin().
    bool calibration(uint8_t channel, IrCalibration& result) const;

    /// Gets a channel's latest value, its lit reading less the mean of the dark readings either
    /// side, in converter steps.
    ///
    /// Every cycle that reads the channel sets it anew, whether the channel has figures or not.
    ///
    /// @param channel  The channel's number.
    /// @param value    Receives the value.
    /// @return         False for a channel that is not registered, before begin(), after a failed
    ///                 begin() and before the channel's first value.
    /// @note           Any task or interrupt may call it.
    bool latest(uint8_t channel, float& value) const;

    /// Measures every registered channel anew over CAL_READINGS readings, as the build step
    /// needs it.
    ///
    /// The balls keep being reported meanwhile.
    ///
    /// @param results  Takes CHANNELS results, indexed by the channel's number. A channel that
    ///                 is not registered gets zeros.
    /// @return         False before begin(), after a failed begin(), while a survey that
    ///                 startSurvey() began runs, and when no readings arrive.
    /// @note           One task at a time. It waits for the readings, a quarter of a second at
    ///                 the shortest phase.
    bool survey(IrSurvey* results);

    /// Starts measuring every registered channel anew over CAL_READINGS readings and returns.
    ///
    /// takeSurvey() hands the results over once the readings have arrived. The balls keep being
    /// reported meanwhile.
    ///
    /// @return  False before begin(), after a failed begin() and while a survey runs.
    /// @note    One task at a time. Never waits.
    bool startSurvey();

    /// Gets how the survey that startSurvey() began stands, and its results once it has ended.
    ///
    /// DONE and FAILED come once. The next call gives NONE until startSurvey() begins another.
    ///
    /// @param results  Takes CHANNELS results at DONE, indexed by the channel's number. A channel
    ///                 that is not registered gets zeros. Left alone at every other status.
    /// @note           The task that started the survey calls it. Never waits.
    IrSurveyStatus takeSurvey(IrSurvey* results);

    /// Replaces a channel's values with its clear or its ball value, or hands it its sensor's
    /// values again.
    ///
    /// A faked value passes the thresholds, the confirmation and the fault rule as a sensor's
    /// value does, so a faked ball is detected and released as a real one. The clear and the
    /// ball value are the ones the calibration set, also on a channel that counts as failed
    /// since begin(). latest() and a survey take the faked value.
    ///
    /// @param channel  The channel's number.
    /// @param level    What the channel reads from the next cycle on. OFF hands it its sensor's
    ///                 values again.
    /// @return         False before begin(), after a failed begin(), for a channel that is not
    ///                 registered and for one whose entry held no figures.
    /// @note           Any task. Never waits.
    bool fake(uint8_t channel, IrFake level);

    /// Takes a channel's changes of state, as they are detected.
    ///
    /// @param owner   The pointer listen() was given.
    /// @param ball    True when a ball has arrived, false when it has gone.
    /// @param nowUs   The time of the change.
    using Listener = void (*)(void* owner, bool ball, uint32_t nowUs);

    /// Has @p fn called at every change of a channel's state, beside the events.
    ///
    /// One listener is kept, and a second call replaces the first.
    ///
    /// @param channel  The channel's number.
    /// @return         False for a channel that is not registered or has no figures, and for a
    ///                 null @p fn.
    /// @note           The main task calls it. @p fn runs in the converters' interrupt.
    bool listen(uint8_t channel, Listener fn, void* owner);

    /// Gets the channel that serves a sensor.
    ///
    /// @param sensor   The sensor. NONE has no channel.
    /// @param channel  Receives the channel's number.
    /// @return         False when no registered channel with figures serves @p sensor.
    /// @note           Any task. It gives the same before and after begin().
    bool channelOf(IrSensor sensor, uint8_t& channel) const;

    /// Gets the phase the driver runs since begin().
    IrPhasePlan phase() const { return plan; }

    /// Gets the noise the calibration measured, in converter steps.
    ///
    /// It is the noise of the first channel in the read order that read near its clear value, or
    /// of the first channel where none did, and ROUNDING_NOISE at least.
    float noise() const { return noiseSteps; }

    /// Gets how many readings the phases left out since begin(), because their phase ended
    /// first.
    uint32_t missed() const { return phases.missed(); }

    /// Writes a warning to the log when the phases left readings out since the last warning.
    ///
    /// The first readings left out are warned of at once, later ones at most once in
    /// MISSED_WARNING_MS. A warning gives how many readings were left out since the one before.
    ///
    /// @note  The main task, in every pass of the main loop. It never waits.
    void update();

    /// Gets the registered channels in their read order.
    ///
    /// @param numbers  Takes the channels' numbers, the channel read first first.
    /// @return         How many channels configure() registered, 0 before it.
    /// @note           Any task. It gives the same before and after begin().
    uint8_t channels(uint8_t (&numbers)[CHANNELS]) const;

private:
    /// Sixteen channels may each report a ball and its release between two passes of the main
    /// loop.
    static constexpr uint32_t QUEUE_DEPTH = 2 * CHANNELS;
    static constexpr uint8_t NONE = 0xFF;   // no place in the read order

    /// A registered channel, at its place in the read order.
    struct Slot {
        uint8_t number;        // the channel's number
        uint8_t order;         // its order field
        bool built;            // the entry held figures that keep the rules
        bool inverted;         // a ball lowers the value
        IrSensor sensor;       // DRAIN reports a ball after a single reading past the threshold
        uint16_t clearBuild;   // in steps
        uint16_t ballBuild;    // in steps
    };

    /// Takes the readings of a phase and, after a dark one, evaluates the cycle it closes.
    ///
    /// @note  Runs in the converters' interrupt.
    void takePhase(bool lit, const uint16_t* readings, uint8_t read);

    /// Applies the two thresholds and the fault rule to a channel's new value.
    ///
    /// @param at     The channel's place in the read order.
    /// @param value  The value in half steps.
    /// @param now    The time of the evaluation.
    void detect(uint8_t at, int32_t value, uint32_t now);

    /// Hands a phase to the driver that reads through the phases.
    static void onPhase(void* self, bool lit, const uint16_t* readings, uint8_t read);

    /// Collects CAL_READINGS values of every channel into sum and sumSquares.
    ///
    /// @param settleCycles  The cycles left out first.
    /// @return              False when the readings do not arrive in twice their time.
    bool collect(uint32_t settleCycles);

    /// Starts collecting CAL_READINGS values of every channel and returns.
    ///
    /// @param settleCycles  The cycles left out first.
    void startCollect(uint32_t settleCycles);

    /// Gets the mean and the noise of the place @p at from the collected values, in steps.
    IrSurvey surveyOf(uint8_t at) const;

    /// Sets every channel's calibration and thresholds from the collected values.
    ///
    /// @return  The places whose thresholds lack room, one bit a place.
    uint16_t calibrate();

    /// Writes one warning for each mistake configure() found.
    void reportEntries() const;

    IrPhases& phases;
    EventQueue& queue;
    DriverEvent storage[QUEUE_DEPTH] = {};
    EventQueue::Producer* out = nullptr;
    bool begun = false;
    bool begunOk = false;
    uint32_t missedWarned = 0;   // the readings left out up to the last warning
    uint32_t warnedMs = 0;       // when the last warning was written
    bool warned = false;         // a warning was written since the start

    Slot slots[CHANNELS] = {};
    uint8_t count = 0;                // the registered channels
    uint8_t placeOf[CHANNELS] = {};   // a channel's place in the read order, NONE without one
    uint8_t outOfRange = 0;           // entries whose channel lies outside the range
    uint8_t firstOutOfRange = 0;      // the first such entry's place in the list
    uint8_t repeated = 0;             // entries of a channel an earlier entry named
    uint8_t firstRepeated = 0;
    uint8_t unbuilt = 0;   // entries whose figures break the rules
    uint8_t firstUnbuilt = 0;
    uint8_t contrary = 0;   // entries whose figures lie against their inverted field
    uint8_t firstContrary = 0;
    uint8_t named = 0;   // entries that name a sensor an earlier entry named
    uint8_t firstNamed = 0;

    IrPhasePlan plan = {};
    float noiseSteps = 0;
    IrCalibration calibrations[CHANNELS] = {};   // by place
    PartMask failedAtStart = 0;                  // by channel number
    uint32_t causesAtStart = 0;                  // the flags of failed()'s code from begin()
    uint32_t cycleUs = 0;                        // a lit and a dark phase
    uint32_t faultCycles = 0;                    // FAULT_MS in cycles

    // What the interrupt and the tasks share. The thresholds are written while running is false.
    volatile bool running = false;
    int32_t thresholdHalf[CHANNELS] = {};   // in half steps, by place
    int32_t releaseHalf[CHANNELS] = {};
    int32_t faultHalf[CHANNELS] = {};
    volatile uint8_t states[CHANNELS] = {};          // an IrState, by place
    volatile uint32_t changedCycle[CHANNELS] = {};   // the cycle the state last changed in
    volatile uint32_t cycles = 0;                    // the cycles since the phases started
    volatile PartMask lowMask = 0;                   // channels whose value has stayed low
    volatile int32_t latestHalf[CHANNELS] = {};      // the latest value, in half steps, by place
    volatile uint16_t valued = 0;                    // the places with a value, one bit a place
    volatile uint16_t faked = 0;                     // the faked places, one bit a place
    volatile int32_t fakeHalf[CHANNELS] = {};        // a faked place's value, in half steps
    volatile uint32_t settleLeft = 0;
    volatile uint32_t collectLeft = 0;
    // A collection's time limit: the passes collect() waits, and the milliseconds after
    // collectStartUs that takeSurvey() allows.
    uint32_t collectLimitMs = 0;
    uint32_t collectStartUs = 0;
    bool surveying = false;   // startSurvey() began a survey that takeSurvey() has not ended
    volatile uint8_t listenedAt = NONE;   // the place whose changes go to listener
    Listener listener = nullptr;
    void* listenerOwner = nullptr;

    // What the interrupt alone holds.
    uint16_t litReadings[CHANNELS] = {};
    uint16_t darkReadings[CHANNELS] = {};
    uint8_t litRead = 0;                 // the lit readings that wait for their second dark phase
    uint8_t darkRead = 0;                // the readings of the dark phase before
    uint8_t inARow[CHANNELS] = {};       // readings in a row past the threshold that counts
    uint32_t lowCycles[CHANNELS] = {};   // cycles in a row with the value under faultHalf
    int32_t sum[CHANNELS] = {};          // the collected values, in half steps
    uint32_t sumSquares[CHANNELS] = {};
};
