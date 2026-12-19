// Tests on the computer whether the IR driver plans its phase, calibrates its channels and turns
// their values into BALL_DETECTED and BALL_RELEASED. The fake IrPhases stands in for the timer and
// the converters: a rig hands the driver the readings of every phase, as the converters' interrupt
// would, and feeds the cycles that pass while begin() waits for its calibration.
//
//   phase-plan      every channel count gets a plan inside the bounds, or is refused
//   release-margin  the margin under the detection threshold gives one false release a year
//   entries         good entries are read in their order, and each mistake gets one warning
//   begin-fails     begin() fails without a queue, a channel, the hardware or readings
//   calibration     a channel scales against the build value it reads near, or fails
//   margin          thresholds that lack room start a longer phase, up to the stock phase
//   hysteresis      two readings in a row past a threshold change the state, hovering does not
//   settling        a ball that rocks on the sensor by less than a quarter of the gap stays
//   emitter-lost    a value under half the clear value for the fault time fails the channel
//   inverted        a channel whose ball lowers its value detects, releases and tells a listener
//   drain           the drain's channel takes one reading, and each sensor has one channel
//   survey          survey() gives every channel's mean and noise while the balls are reported
//   survey-start    startSurvey() and takeSurvey() give the same without waiting, or fail late
//   latest          latest() gives each registered channel's value of the last cycle
//   short-block     a phase that left channels out neither moves them nor enters a calibration
//
// Run: pio test -e computer, which runs in CI as well.

#include "drivers/ir-phase-plan.h"
#include "drivers/ir-sensing.h"
#include "logging/logger.h"
#include <cmath>
#include <string>
#include <unity.h>
#include <vector>

constexpr uint32_t T0_US = 5000000;   // begin(), some time after the start
constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t US_PER_S = 1000000;
constexpr double YEAR_S = 365.0 * 24.0 * 3600.0;
constexpr uint32_t EVENTS = 16;
constexpr uint16_t DARK = 50;        // the room's light on a channel, in steps
constexpr uint16_t CLEAR = 20;       // a channel's clear value at the build step
constexpr uint16_t BALL = 100;       // its ball value at the build step
constexpr float THRESHOLD = 60.0f;   // midway between the two
constexpr uint32_t PHASE_US = 600;   // ir-sensing.md, Phase length: T at the dwell of 3 ms
constexpr uint32_t ONE_READING_US = 1000;
constexpr uint32_t STOCK_US = 1500;
constexpr uint32_t CYCLE_US = 2 * PHASE_US;
constexpr uint8_t FIRST_REFUSED = 26;   // ir-reflective design: the phase holds 25 channels
constexpr float CLOSE = 0.01f;          // steps, the tolerance of a calibrated figure
constexpr size_t LOG_BYTES = 4096;
constexpr uint32_t FILL_DEPTH = 2;   // begin-fails: each queue that fills the event queue

// A log file whose writes end at once.
struct LogFile : AppendFile {
    std::string content;
    AppendStatus state = AppendStatus::IDLE;

    void write(uint32_t at, const uint8_t* data, size_t n) override {
        content.resize(at);
        content.append(reinterpret_cast<const char*>(data), n);
        state = AppendStatus::SUCCEEDED;
    }

    void rewrite(const uint8_t* data, size_t n) override {
        content.clear();
        write(0, data, n);
    }

    AppendStatus status() const override { return state; }
};

// The firmware's log. It lives as long as the program, since logWarning() keeps writing to the
// logger that began last.
static LogFile logA;
static LogFile logB;
static uint8_t logBuffer[LOG_BYTES];
static Logger logger(logA, logB, logBuffer, sizeof(logBuffer));

// Gets whether the log holds a line, once its waiting lines have reached the file.
// How far release lies under threshold: the release margin times the noise, or a quarter of the
// gap between the clear value and the ball value where that is wider.
static float releaseBack(const IrCalibration& c, float noise) {
    const float byNoise = float(irReleaseMargin(PHASE_US)) * noise;
    const float byGap = (c.ball - c.clear) * IrSensing::RELEASE_SHARE;
    return byGap > byNoise ? byGap : byNoise;
}

static bool logged(const char* line) {
    logger.flush();
    logger.update();
    logger.update();
    return logA.content.find(line) != std::string::npos;
}

// A driver on a fake IrPhases, with the sensors a test sets: each channel's dark level, its value
// with the emitter lit, and how far the lit reading wobbles around it from one cycle to the next.
struct Rig {
    EventQueue queue;
    IrPhases phases;
    IrSensing driver{phases, queue};
    uint16_t dark[IrSensing::CHANNELS];
    uint16_t value[IrSensing::CHANNELS];
    uint16_t wobble[IrSensing::CHANNELS] = {};
    uint8_t read = IrSensing::CHANNELS;   // the channels a phase reads, in read order
    uint32_t cycles = 0;                  // the cycles fed
    size_t starts = 0;                    // the starts the rig has seen
    DriverEvent out[EVENTS];

    Rig() {
        for (uint8_t c = 0; c < IrSensing::CHANNELS; ++c) {
            dark[c] = DARK;
            value[c] = CLEAR;
        }
        phases.onIdle = [this] { cycle(); };
    }

    // Feeds one phase in the read order the driver started the phases with.
    void phase(bool lit) {
        uint16_t readings[IrSensing::CHANNELS] = {};
        const uint8_t count = uint8_t(phases.inputs.size());
        for (uint8_t at = 0; at < count; ++at) {
            const uint8_t c = phases.inputs[at];
            const int32_t swing = cycles % 2 == 0 ? wobble[c] : -int32_t(wobble[c]);
            readings[at] = lit ? uint16_t(dark[c] + value[c] + swing) : dark[c];
        }
        GPT2_CNT = GPT2_CNT + (phases.phasesUs.empty() ? PHASE_US : phases.phasesUs.back());
        phases.feed(lit, readings, read < count ? read : count);
    }

    // Feeds a lit phase and the dark phase that closes its cycle, which gives every channel one
    // value. The first cycle after a start begins with the start's dark phase.
    void cycle() {
        if (!phases.running) {
            return;
        }
        if (starts != phases.phasesUs.size()) {
            starts = phases.phasesUs.size();
            phase(false);
        }
        phase(true);
        phase(false);
        cycles = cycles + 1;
    }

    void run(uint32_t n) {
        for (uint32_t i = 0; i < n; ++i) {
            cycle();
        }
    }

    // Gives a channel a value for n cycles.
    void hold(uint8_t channel, uint16_t steps, uint32_t n) {
        value[channel] = steps;
        run(n);
    }

    // Gets the events published since the last call.
    uint32_t taken() { return queue.read(out, EVENTS); }

    IrState state(uint8_t channel) {
        uint32_t heldMs = 0;
        return driver.getState(channel, heldMs);
    }
};

static IrChannelEntry entry(uint8_t channel, uint8_t order = 0) {
    return {channel, CLEAR, BALL, order, IrSensor::NONE, false};
}

// Gets the share of a normal distribution more than sigmas above its mean.
static double upperTail(double sigmas) {
    return std::erfc(sigmas / std::sqrt(2.0)) / 2.0;
}

static void testPhasePlan() {
    IrPhasePlan plan = {};
    TEST_ASSERT_EQUAL_UINT32(PHASE_US, irPhaseUs(IrPhaseChoice::TWO_READINGS));
    TEST_ASSERT_EQUAL_UINT32(ONE_READING_US, irPhaseUs(IrPhaseChoice::ONE_READING));
    TEST_ASSERT_EQUAL_UINT32(STOCK_US, irPhaseUs(IrPhaseChoice::STOCK));
    // Two readings in a row span five phases, and one reading spans three, inside the dwell.
    const uint32_t dwellUs = ir::DWELL_MS * US_PER_MS;
    TEST_ASSERT_TRUE((2 * ir::CONFIRMATIONS + 1) * PHASE_US <= dwellUs);
    TEST_ASSERT_TRUE(3 * ONE_READING_US <= dwellUs);

    TEST_ASSERT_FALSE(planIrPhase(0, IrPhaseChoice::TWO_READINGS, plan));
    TEST_ASSERT_FALSE(planIrPhase(1, IrPhaseChoice::COUNT, plan));
    for (uint32_t n = 1; n <= UINT8_MAX; ++n) {
        const bool fits = planIrPhase(uint8_t(n), IrPhaseChoice::TWO_READINGS, plan);
        TEST_ASSERT_EQUAL_MESSAGE(n < FIRST_REFUSED, fits, "which counts fit the phase");
        if (!fits) {
            continue;
        }
        TEST_ASSERT_EQUAL_UINT32(PHASE_US, plan.phaseUs);
        // The budget holds every channel's slot and ends on the grain above it.
        const uint64_t blockNs = uint64_t(n) * ir::SLOT_NS;
        TEST_ASSERT_EQUAL_UINT32(0, plan.budgetUs % ir::GRAIN_US);
        TEST_ASSERT_TRUE(uint64_t(plan.budgetUs) * ir::NS_PER_US >= blockNs);
        TEST_ASSERT_TRUE(uint64_t(plan.budgetUs - ir::GRAIN_US) * ir::NS_PER_US < blockNs);
        // The block ends the jitter reserve ahead of the phase and starts once the sensors have
        // settled.
        TEST_ASSERT_EQUAL_UINT32(plan.phaseUs, plan.firstReadUs + plan.budgetUs + ir::JITTER_US);
        TEST_ASSERT_TRUE(uint64_t(plan.firstReadUs) * ir::NS_PER_US >= ir::SETTLE_NS);
    }
    // ir-sensing.md, Phase length: the figures of sixteen channels.
    TEST_ASSERT_TRUE(planIrPhase(16, IrPhaseChoice::TWO_READINGS, plan));
    TEST_ASSERT_EQUAL_UINT32(600, plan.phaseUs);
    TEST_ASSERT_EQUAL_UINT32(320, plan.budgetUs);
    TEST_ASSERT_EQUAL_UINT32(270, plan.firstReadUs);
    // A longer phase keeps the budget and reads later.
    TEST_ASSERT_TRUE(planIrPhase(16, IrPhaseChoice::ONE_READING, plan));
    TEST_ASSERT_EQUAL_UINT32(320, plan.budgetUs);
    TEST_ASSERT_EQUAL_UINT32(ONE_READING_US - 320 - ir::JITTER_US, plan.firstReadUs);
    TEST_ASSERT_TRUE(planIrPhase(16, IrPhaseChoice::STOCK, plan));
    TEST_ASSERT_EQUAL_UINT32(STOCK_US - 320 - ir::JITTER_US, plan.firstReadUs);
}

static void testReleaseMargin() {
    double before = 0.0;
    for (uint8_t c = 0; c < uint8_t(IrPhaseChoice::COUNT); ++c) {
        const uint32_t phaseUs = irPhaseUs(IrPhaseChoice(c));
        const double margin = irReleaseMargin(phaseUs);
        // Two readings in a row under the margin, among the readings of a year, come once.
        const double readingsAYear = double(US_PER_S) / (2.0 * phaseUs) * YEAR_S;
        const double tail = upperTail(margin);
        TEST_ASSERT_DOUBLE_WITHIN(1e-6, 1.0, tail * tail * readingsAYear);
        // A longer phase gives fewer readings a year and so a smaller margin.
        if (c > 0) {
            TEST_ASSERT_TRUE(margin < before);
        }
        before = margin;
    }
    // Between four and five times the noise at the phase the design runs.
    TEST_ASSERT_DOUBLE_WITHIN(0.5, 4.5, irReleaseMargin(PHASE_US));
}

static void testEntries() {
    Rig rig;
    const IrChannelEntry entries[] = {
        {3, CLEAR, BALL, 1, IrSensor::NONE, false},    // good, read second
        {5, CLEAR, BALL, 0, IrSensor::NONE, false},    // good, read first
        {7, CLEAR, CLEAR, 2, IrSensor::NONE, false},   // its ball value equals its clear value
        {9, CLEAR, BALL, 3, IrSensor::NONE, false},    // good
        {9, 30, 300, 4, IrSensor::NONE, false},        // the same channel again
        {20, CLEAR, BALL, 5, IrSensor::NONE, false},   // no channel of the machine
    };
    uint8_t numbers[IrSensing::CHANNELS] = {};
    TEST_ASSERT_EQUAL_UINT8(0, rig.driver.channels(numbers));
    rig.driver.configure(entries, sizeof entries / sizeof entries[0]);
    GPT2_CNT = T0_US;
    TEST_ASSERT_TRUE(rig.driver.begin());
    // The channels are read in the order of their order fields, the one without figures too, and
    // channels() names them in that order.
    const std::vector<uint8_t> wanted = {5, 3, 7, 9};
    TEST_ASSERT_TRUE(wanted == rig.phases.inputs);
    const uint8_t registered = rig.driver.channels(numbers);
    TEST_ASSERT_TRUE(wanted == std::vector<uint8_t>(numbers, numbers + registered));
    TEST_ASSERT_TRUE(logged(" W ir ir.channels names no channel in 1 entries, first entry 5\n"));
    TEST_ASSERT_TRUE(logged(" W ir ir.channels repeats a channel in 1 entries, first entry 4\n"));
    TEST_ASSERT_TRUE(logged(" W ir ir.channels lacks a ball value apart from the clear value in "
                            "1 entries, first entry 2\n"));
    // The channel without figures counts as failed, and the others calibrate.
    TEST_ASSERT_EQUAL_HEX16(1u << 7, rig.driver.failed().parts);
    TEST_ASSERT_EQUAL_HEX32(IrSensing::NO_BUILD_VALUES, rig.driver.failed().code);
    IrCalibration c = {};
    TEST_ASSERT_TRUE(rig.driver.calibration(7, c));
    TEST_ASSERT_TRUE(c.failed);
    // The channel named twice keeps the figures of its first entry.
    TEST_ASSERT_TRUE(rig.driver.calibration(9, c));
    TEST_ASSERT_FALSE(c.failed);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, THRESHOLD, c.threshold);
    // A channel no entry names is not registered.
    TEST_ASSERT_FALSE(rig.driver.calibration(0, c));
    TEST_ASSERT_FALSE(rig.driver.calibration(20, c));
    // The channel without figures reports no ball, whatever it reads.
    rig.hold(7, 500, 10);
    TEST_ASSERT_EQUAL_UINT32(0, rig.taken());
    TEST_ASSERT_EQUAL_INT(int(IrState::CLEAR), int(rig.state(7)));
    // configure() does nothing once the driver has begun.
    rig.driver.configure(entries, 1);
    TEST_ASSERT_TRUE(rig.driver.calibration(5, c));
}

// Checks that a driver whose begin() failed answers with empty data.
static void expectEmpty(Rig& rig, const char* warning) {
    TEST_ASSERT_FALSE(rig.driver.begin());
    TEST_ASSERT_TRUE_MESSAGE(logged(warning), warning);
    uint32_t heldMs = 1;
    TEST_ASSERT_EQUAL_INT(int(IrState::CLEAR), int(rig.driver.getState(0, heldMs)));
    TEST_ASSERT_EQUAL_UINT32(0, heldMs);
    TEST_ASSERT_EQUAL_HEX16(0, rig.driver.failed().parts);
    IrCalibration c = {};
    TEST_ASSERT_FALSE(rig.driver.calibration(0, c));
    IrSurvey surveys[IrSensing::CHANNELS];
    TEST_ASSERT_FALSE(rig.driver.survey(surveys));
    TEST_ASSERT_FALSE(rig.phases.running);
}

static void testBeginFails() {
    const IrChannelEntry one = entry(0);
    GPT2_CNT = T0_US;
    {
        // The event queue takes no further queue.
        Rig rig;
        DriverEvent storage[EventQueue::PRODUCERS][FILL_DEPTH];
        EventQueue::Producer* attached = nullptr;
        for (auto& s : storage) {
            TEST_ASSERT_TRUE(rig.queue.attach(s, FILL_DEPTH, attached));
        }
        rig.driver.configure(&one, 1);
        expectEmpty(rig, " W ir the event queue takes no further queue\n");
        TEST_ASSERT_EQUAL_UINT32(0, rig.phases.begins);
    }
    {
        // No channel is registered.
        Rig rig;
        expectEmpty(rig, " W ir no channel is registered\n");
        TEST_ASSERT_EQUAL_UINT32(0, rig.phases.begins);
    }
    {
        // Another part holds the timer and the bus.
        Rig rig;
        rig.phases.refuseBegin = true;
        rig.driver.configure(&one, 1);
        expectEmpty(rig, " W ir the converters' bus and the phase timer are held\n");
    }
    {
        // The phases start, and no reading ever arrives.
        Rig rig;
        rig.phases.onIdle = nullptr;
        rig.driver.configure(&one, 1);
        expectEmpty(rig, " W ir no readings arrive from the converters\n");
        TEST_ASSERT_EQUAL_UINT32(1, rig.phases.stops);
        // The driver waited twice the time its readings take, and no longer.
        const uint32_t neededMs =
            (IrSensing::SETTLE_CYCLES + IrSensing::CAL_READINGS) * CYCLE_US / US_PER_MS;
        TEST_ASSERT_TRUE(rig.phases.idles >= 2 * neededMs);
        TEST_ASSERT_TRUE(rig.phases.idles < 3 * neededMs);
    }
}

static void testCalibration() {
    Rig rig;
    const IrChannelEntry entries[] = {entry(0, 0), entry(1, 1), entry(2, 2), entry(3, 3)};
    rig.driver.configure(entries, 4);
    rig.value[0] = 22;   // a tenth above its clear value, with a noise of one step
    rig.wobble[0] = 1;
    rig.value[1] = 90;   // a tenth under its ball value
    rig.value[2] = 45;   // nearer its ball value, and less than half of it
    rig.value[3] = 8;    // nearer its clear value, and less than half of it
    GPT2_CNT = T0_US;
    TEST_ASSERT_TRUE(rig.driver.begin());
    // The settling cycles and the readings of one calibration, at the phase of the dwell.
    TEST_ASSERT_EQUAL_UINT32(IrSensing::SETTLE_CYCLES + IrSensing::CAL_READINGS, rig.cycles);
    TEST_ASSERT_EQUAL_UINT32(1, rig.phases.phasesUs.size());
    TEST_ASSERT_EQUAL_UINT32(PHASE_US, rig.driver.phase().phaseUs);
    TEST_ASSERT_EQUAL_UINT32(PHASE_US - 80 - ir::JITTER_US, rig.phases.firstReadsUs.back());
    // The noise comes from the first channel that reads clear.
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 1.0f, rig.driver.noise());
    const float noise = rig.driver.noise();

    IrCalibration c = {};
    TEST_ASSERT_TRUE(rig.driver.calibration(0, c));
    TEST_ASSERT_FALSE(c.failed);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 1.1f, c.scale);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 22.0f, c.clear);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 110.0f, c.ball);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 66.0f, c.threshold);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 66.0f - releaseBack(c, noise), c.release);

    TEST_ASSERT_TRUE(rig.driver.calibration(1, c));
    TEST_ASSERT_FALSE(c.failed);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 0.9f, c.scale);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 18.0f, c.clear);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 90.0f, c.ball);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 54.0f, c.threshold);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 54.0f - releaseBack(c, noise), c.release);

    // A channel near neither value keeps the scale 1 and counts as failed.
    for (uint8_t channel = 2; channel <= 3; ++channel) {
        TEST_ASSERT_TRUE(rig.driver.calibration(channel, c));
        TEST_ASSERT_TRUE(c.failed);
        TEST_ASSERT_FLOAT_WITHIN(CLOSE, 1.0f, c.scale);
        TEST_ASSERT_FLOAT_WITHIN(CLOSE, float(CLEAR), c.clear);
        TEST_ASSERT_FLOAT_WITHIN(CLOSE, float(BALL), c.ball);
        TEST_ASSERT_FLOAT_WITHIN(CLOSE, THRESHOLD, c.threshold);
        TEST_ASSERT_FLOAT_WITHIN(CLOSE, THRESHOLD - releaseBack(c, noise), c.release);
    }
    TEST_ASSERT_EQUAL_HEX16((1u << 2) | (1u << 3), rig.driver.failed().parts);
    TEST_ASSERT_EQUAL_HEX32(IrSensing::FAR_FROM_BUILD, rig.driver.failed().code);
    TEST_ASSERT_EQUAL_UINT32(0, rig.taken());
    // A failed channel reports no ball, whatever it reads, while a calibrated one does.
    rig.value[1] = 18;   // the calibrated channel reads clear
    for (uint8_t channel = 2; channel <= 3; ++channel) {
        rig.hold(channel, BALL, IrSensing::CAL_READINGS);
        rig.hold(channel, 0, IrSensing::CAL_READINGS);
        TEST_ASSERT_EQUAL_UINT32(0, rig.taken());
        TEST_ASSERT_EQUAL_INT(int(IrState::CLEAR), int(rig.state(channel)));
    }
    rig.hold(1, 110, 2);
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());

    // A channel that reads the same in every cycle still carries the noise of its rounding.
    Rig quiet;
    const IrChannelEntry one = entry(0);
    quiet.driver.configure(&one, 1);
    TEST_ASSERT_TRUE(quiet.driver.begin());
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, IrSensing::ROUNDING_NOISE, quiet.driver.noise());

    // Where no channel reads clear, the noise comes from the first channel.
    Rig covered;
    covered.driver.configure(&one, 1);
    covered.value[0] = BALL;
    covered.wobble[0] = 3;
    TEST_ASSERT_TRUE(covered.driver.begin());
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 3.0f, covered.driver.noise());
    TEST_ASSERT_EQUAL_HEX16(0, covered.driver.failed().parts);
}

static void testMargin() {
    // The noise leaves the thresholds too little room at every phase.
    Rig rig;
    const IrChannelEntry stock = {0,    14, 65, 0, IrSensor::NONE,
                                  false};   // a stock sensor: 25.5 steps of room
    rig.driver.configure(&stock, 1);
    rig.value[0] = 14;
    rig.wobble[0] = 6;
    GPT2_CNT = T0_US;
    TEST_ASSERT_TRUE(rig.driver.begin());
    const std::vector<uint32_t> all = {PHASE_US, ONE_READING_US, STOCK_US};
    TEST_ASSERT_TRUE(all == rig.phases.phasesUs);
    TEST_ASSERT_EQUAL_UINT32(2, rig.phases.stops);
    TEST_ASSERT_TRUE(rig.phases.running);
    TEST_ASSERT_EQUAL_UINT32(STOCK_US, rig.driver.phase().phaseUs);
    TEST_ASSERT_EQUAL_HEX16(1u, rig.driver.failed().parts);
    TEST_ASSERT_EQUAL_HEX32(IrSensing::NO_ROOM, rig.driver.failed().code);
    IrCalibration c = {};
    TEST_ASSERT_TRUE(rig.driver.calibration(0, c));
    TEST_ASSERT_TRUE(c.failed);
    TEST_ASSERT_TRUE(
        logged(" W ir the thresholds lack room at every phase on 1 channels, first channel 0\n"));

    // The room lies between what the phase of the dwell needs and what the next longer one needs,
    // so one longer phase settles it.
    const float noise = 40.0f;
    const double needShort = (irReleaseMargin(PHASE_US) + IrSensing::CLEAR_MARGIN) * noise;
    const double needLong = (irReleaseMargin(ONE_READING_US) + IrSensing::CLEAR_MARGIN) * noise;
    const uint16_t gap = uint16_t(std::lround(needShort + needLong));   // twice the room
    TEST_ASSERT_TRUE(gap / 2.0 < needShort && gap / 2.0 >= needLong);
    Rig once;
    const IrChannelEntry wide = {0, 100, uint16_t(100 + gap), 0, IrSensor::NONE, false};
    once.driver.configure(&wide, 1);
    once.value[0] = 100;
    once.wobble[0] = uint16_t(noise);
    TEST_ASSERT_TRUE(once.driver.begin());
    const std::vector<uint32_t> two = {PHASE_US, ONE_READING_US};
    TEST_ASSERT_TRUE(two == once.phases.phasesUs);
    TEST_ASSERT_EQUAL_UINT32(1, once.phases.stops);
    TEST_ASSERT_EQUAL_HEX16(0, once.driver.failed().parts);
    TEST_ASSERT_TRUE(once.driver.calibration(0, c));
    TEST_ASSERT_FALSE(c.failed);
}

static void testHysteresis() {
    constexpr uint8_t CHANNEL = 4;
    Rig rig;
    const IrChannelEntry one = entry(CHANNEL);
    rig.driver.configure(&one, 1);
    rig.wobble[CHANNEL] = 5;   // a noise of five steps, which puts release near 37 steps
    GPT2_CNT = T0_US;
    TEST_ASSERT_TRUE(rig.driver.begin());
    rig.wobble[CHANNEL] = 0;
    IrCalibration c = {};
    TEST_ASSERT_TRUE(rig.driver.calibration(CHANNEL, c));
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, THRESHOLD, c.threshold);
    TEST_ASSERT_TRUE(c.release > 35.0f && c.release < 40.0f);
    constexpr uint16_t OVER = 70;    // above threshold
    constexpr uint16_t HOVER = 45;   // between release and threshold
    constexpr uint16_t UNDER = 30;   // under release

    // One reading over the threshold reports nothing.
    rig.hold(CHANNEL, OVER, 1);
    rig.hold(CHANNEL, CLEAR, 3);
    TEST_ASSERT_EQUAL_UINT32(0, rig.taken());
    // A reading on the threshold does not exceed it.
    rig.hold(CHANNEL, uint16_t(THRESHOLD), 4);
    rig.hold(CHANNEL, CLEAR, 1);
    TEST_ASSERT_EQUAL_UINT32(0, rig.taken());
    uint32_t heldMs = 0;
    TEST_ASSERT_EQUAL_INT(int(IrState::CLEAR), int(rig.driver.getState(CHANNEL, heldMs)));
    // The state has held since begin().
    TEST_ASSERT_EQUAL_UINT32(9 * CYCLE_US / US_PER_MS, heldMs);

    // Two readings in a row over the threshold report the ball, at the second one.
    rig.hold(CHANNEL, OVER, 1);
    TEST_ASSERT_EQUAL_UINT32(0, rig.taken());
    rig.hold(CHANNEL, OVER, 1);
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());
    TEST_ASSERT_TRUE(rig.out[0].type == DriverEventType::BALL_DETECTED);
    TEST_ASSERT_EQUAL_UINT8(CHANNEL, rig.out[0].source);
    TEST_ASSERT_EQUAL_UINT32(GPT2_CNT, rig.out[0].time);
    const uint32_t detectedUs = rig.out[0].time;
    TEST_ASSERT_EQUAL_INT(int(IrState::BALL), int(rig.driver.getState(CHANNEL, heldMs)));
    TEST_ASSERT_EQUAL_UINT32(0, heldMs);

    // The ball stays, hovers between the thresholds and dips under release once: nothing.
    rig.hold(CHANNEL, OVER, 3);
    rig.hold(CHANNEL, HOVER, 5);
    rig.hold(CHANNEL, UNDER, 1);
    rig.hold(CHANNEL, HOVER, 1);
    TEST_ASSERT_EQUAL_UINT32(0, rig.taken());
    TEST_ASSERT_EQUAL_INT(int(IrState::BALL), int(rig.driver.getState(CHANNEL, heldMs)));
    TEST_ASSERT_EQUAL_UINT32(10 * CYCLE_US / US_PER_MS, heldMs);

    // Two readings in a row under release release it, with the time the ball stayed.
    rig.hold(CHANNEL, UNDER, 2);
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());
    TEST_ASSERT_TRUE(rig.out[0].type == DriverEventType::BALL_RELEASED);
    TEST_ASSERT_EQUAL_UINT8(CHANNEL, rig.out[0].source);
    TEST_ASSERT_EQUAL_UINT32(12 * CYCLE_US, rig.out[0].time - detectedUs);
    TEST_ASSERT_EQUAL_UINT32(12 * CYCLE_US / US_PER_MS,
                             payload<DriverEventType::BALL_RELEASED>(rig.out[0]));
    TEST_ASSERT_EQUAL_INT(int(IrState::CLEAR), int(rig.state(CHANNEL)));

    // Hovering between the thresholds with no ball reports nothing.
    rig.hold(CHANNEL, HOVER, 10);
    TEST_ASSERT_EQUAL_UINT32(0, rig.taken());

    // Room light that rises from phase to phase drops out of the value.
    rig.value[CHANNEL] = CLEAR;
    for (uint32_t i = 0; i < 20; ++i) {
        rig.dark[CHANNEL] = uint16_t(DARK + 30 * i);
        rig.phase(true);
        rig.dark[CHANNEL] = uint16_t(DARK + 30 * i + 15);
        rig.phase(false);
    }
    TEST_ASSERT_EQUAL_UINT32(0, rig.taken());

    // A channel that is not registered, or lies outside the range, reads clear.
    heldMs = 1;
    TEST_ASSERT_EQUAL_INT(int(IrState::CLEAR), int(rig.driver.getState(0, heldMs)));
    TEST_ASSERT_EQUAL_UINT32(0, heldMs);
    TEST_ASSERT_EQUAL_INT(int(IrState::CLEAR),
                          int(rig.driver.getState(IrSensing::CHANNELS, heldMs)));
}

static void testSettling() {
    constexpr uint8_t CHANNEL = 5;
    Rig rig;
    const IrChannelEntry one = entry(CHANNEL);
    rig.driver.configure(&one, 1);
    GPT2_CNT = T0_US;
    TEST_ASSERT_TRUE(rig.driver.begin());
    IrCalibration c = {};
    TEST_ASSERT_TRUE(rig.driver.calibration(CHANNEL, c));
    // The noise is small against the gap of 80 steps, so release lies a quarter of the gap under
    // threshold, at 40 steps.
    TEST_ASSERT_TRUE(float(irReleaseMargin(PHASE_US)) * rig.driver.noise() <
                     (c.ball - c.clear) * IrSensing::RELEASE_SHARE);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 40.0f, c.release);
    constexpr uint16_t OVER = 70;    // above threshold
    constexpr uint16_t ROCK = 45;    // far under threshold and still above release
    constexpr uint16_t UNDER = 35;   // under release

    // A ball rolls on, rocks on the sensor and comes to rest: one detection, no release.
    rig.hold(CHANNEL, OVER, 2);
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());
    TEST_ASSERT_TRUE(rig.out[0].type == DriverEventType::BALL_DETECTED);
    for (uint8_t i = 0; i < 4; ++i) {
        rig.hold(CHANNEL, ROCK, 3);
        rig.hold(CHANNEL, OVER, 2);
    }
    TEST_ASSERT_EQUAL_UINT32(0, rig.taken());
    TEST_ASSERT_EQUAL_INT(int(IrState::BALL), int(rig.state(CHANNEL)));

    // Two readings in a row under release release it.
    rig.hold(CHANNEL, UNDER, 2);
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());
    TEST_ASSERT_TRUE(rig.out[0].type == DriverEventType::BALL_RELEASED);
}

static void testEmitterLost() {
    Rig rig;
    const IrChannelEntry entries[] = {entry(0, 0), entry(6, 1)};
    rig.driver.configure(entries, 2);
    GPT2_CNT = T0_US;
    TEST_ASSERT_TRUE(rig.driver.begin());
    const uint32_t faultCycles = (IrSensing::FAULT_MS * US_PER_MS + CYCLE_US - 1) / CYCLE_US;
    // Half the clear value is not under it.
    rig.hold(6, CLEAR / 2, faultCycles + 10);
    TEST_ASSERT_EQUAL_HEX16(0, rig.driver.failed().parts);
    // Under half the clear value for just less than the fault time.
    rig.hold(6, CLEAR / 2 - 1, faultCycles - 1);
    TEST_ASSERT_EQUAL_HEX16(0, rig.driver.failed().parts);
    // A good value in between starts the time anew.
    rig.hold(6, CLEAR, 1);
    rig.hold(6, 0, faultCycles - 1);
    TEST_ASSERT_EQUAL_HEX16(0, rig.driver.failed().parts);
    rig.run(1);
    TEST_ASSERT_EQUAL_HEX16(1u << 6, rig.driver.failed().parts);
    TEST_ASSERT_EQUAL_HEX32(IrSensing::DARK, rig.driver.failed().code);
    rig.run(faultCycles);
    TEST_ASSERT_EQUAL_HEX16(1u << 6, rig.driver.failed().parts);
    // The first good value ends the fault. The other channel never failed, and no ball came.
    rig.hold(6, CLEAR, 1);
    TEST_ASSERT_EQUAL_HEX16(0, rig.driver.failed().parts);
    TEST_ASSERT_EQUAL_UINT32(0, rig.taken());
}

// What a listener of the inverted test was told.
struct Heard {
    uint32_t calls = 0;
    bool ball = false;
};

static void hear(void* owner, bool ball, uint32_t) {
    Heard& h = *static_cast<Heard*>(owner);
    h.calls = h.calls + 1;
    h.ball = ball;
}

static void testInverted() {
    constexpr uint8_t BEAM = 11;
    constexpr uint16_t LIT = 100;   // the beam reaches the receiver
    constexpr uint16_t CUT = 20;    // a ball breaks it
    Rig rig;
    const IrChannelEntry entries[] = {entry(0, 0), {BEAM, LIT, CUT, 1, IrSensor::NONE, true}};
    rig.driver.configure(entries, 2);
    // An inverted channel that serves no sensor is no drain.
    uint8_t found = 0;
    TEST_ASSERT_FALSE(rig.driver.channelOf(IrSensor::DRAIN, found));
    rig.value[BEAM] = LIT;
    GPT2_CNT = T0_US;
    TEST_ASSERT_TRUE(rig.driver.begin());
    TEST_ASSERT_EQUAL_HEX16(0, rig.driver.failed().parts);
    IrCalibration c = {};
    TEST_ASSERT_TRUE(rig.driver.calibration(BEAM, c));
    TEST_ASSERT_FALSE(c.failed);
    // Release lies a quarter of the gap above the threshold.
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 60.0f, c.threshold);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 80.0f, c.release);
    Heard heard;
    TEST_ASSERT_FALSE(rig.driver.listen(BEAM, nullptr, &heard));
    TEST_ASSERT_FALSE(rig.driver.listen(3, hear, &heard));
    TEST_ASSERT_TRUE(rig.driver.listen(BEAM, hear, &heard));

    // Two readings in a row under the threshold report the ball, and the listener hears it.
    rig.hold(BEAM, CUT, 1);
    TEST_ASSERT_EQUAL_UINT32(0, rig.taken());
    rig.hold(BEAM, CUT, 1);
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());
    TEST_ASSERT_TRUE(rig.out[0].type == DriverEventType::BALL_DETECTED);
    TEST_ASSERT_EQUAL_UINT32(1, heard.calls);
    TEST_ASSERT_TRUE(heard.ball);
    // A broken beam held past the fault time does not fail the channel.
    const uint32_t faultCycles = (IrSensing::FAULT_MS * US_PER_MS + CYCLE_US - 1) / CYCLE_US;
    rig.hold(BEAM, 0, faultCycles + 10);
    TEST_ASSERT_EQUAL_HEX16(0, rig.driver.failed().parts);
    // Between the thresholds nothing changes, and two readings above release release it.
    rig.hold(BEAM, 70, 5);
    TEST_ASSERT_EQUAL_UINT32(0, rig.taken());
    rig.hold(BEAM, LIT, 2);
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());
    TEST_ASSERT_TRUE(rig.out[0].type == DriverEventType::BALL_RELEASED);
    TEST_ASSERT_EQUAL_UINT32(2, heard.calls);
    TEST_ASSERT_FALSE(heard.ball);

    // A beam broken at the start does not fail the channel and keeps the scale 1.
    Rig blocked;
    blocked.driver.configure(entries, 2);
    blocked.value[BEAM] = CUT;
    TEST_ASSERT_TRUE(blocked.driver.begin());
    TEST_ASSERT_EQUAL_HEX16(0, blocked.driver.failed().parts);
    TEST_ASSERT_TRUE(blocked.driver.calibration(BEAM, c));
    TEST_ASSERT_FALSE(c.failed);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 1.0f, c.scale);
}

static void testDrain() {
    constexpr uint8_t BEAM = 11;
    constexpr uint16_t LIT = 100;   // the beam reaches the receiver
    constexpr uint16_t CUT = 20;    // a ball breaks it
    Rig rig;
    // The second entry that names the drain serves no sensor.
    const IrChannelEntry entries[] = {{0, CLEAR, BALL, 0, IrSensor::SCOOP, false},
                                      {BEAM, LIT, CUT, 1, IrSensor::DRAIN, true},
                                      {4, LIT, CUT, 2, IrSensor::DRAIN, true}};
    rig.driver.configure(entries, 3);
    uint8_t found = 0;
    TEST_ASSERT_TRUE(rig.driver.channelOf(IrSensor::DRAIN, found));
    TEST_ASSERT_EQUAL_UINT8(BEAM, found);
    TEST_ASSERT_TRUE(rig.driver.channelOf(IrSensor::SCOOP, found));
    TEST_ASSERT_EQUAL_UINT8(0, found);
    TEST_ASSERT_FALSE(rig.driver.channelOf(IrSensor::EXIT, found));
    TEST_ASSERT_FALSE(rig.driver.channelOf(IrSensor::NONE, found));
    // Each name of ir.channels gives its sensor, any other name none.
    for (uint8_t i = 1; i < uint8_t(IrSensor::COUNT); ++i) {
        TEST_ASSERT_EQUAL_UINT8(i, uint8_t(irSensorNamed(IR_SENSOR_NAMES[i])));
    }
    TEST_ASSERT_TRUE(irSensorNamed("") == IrSensor::NONE);
    TEST_ASSERT_TRUE(irSensorNamed("Scoop") == IrSensor::NONE);
    TEST_ASSERT_TRUE(irSensorNamed(nullptr) == IrSensor::NONE);
    rig.value[BEAM] = LIT;
    rig.value[4] = LIT;
    GPT2_CNT = T0_US;
    TEST_ASSERT_TRUE(rig.driver.begin());
    TEST_ASSERT_TRUE(
        logged(" W ir ir.channels names a sensor an earlier entry named in 1 entries, first "
               "entry 2\n"));
    Heard heard;
    TEST_ASSERT_TRUE(rig.driver.listen(BEAM, hear, &heard));

    // One reading under the threshold reports the ball on the drain's channel.
    rig.hold(BEAM, CUT, 1);
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());
    TEST_ASSERT_TRUE(rig.out[0].type == DriverEventType::BALL_DETECTED);
    TEST_ASSERT_EQUAL_UINT32(1, heard.calls);
    TEST_ASSERT_TRUE(heard.ball);
    // The release still takes two readings past it.
    rig.hold(BEAM, LIT, 1);
    TEST_ASSERT_EQUAL_UINT32(0, rig.taken());
    rig.hold(BEAM, LIT, 1);
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());
    TEST_ASSERT_TRUE(rig.out[0].type == DriverEventType::BALL_RELEASED);
    // The other channel that named the drain takes two readings.
    rig.hold(4, CUT, 1);
    TEST_ASSERT_EQUAL_UINT32(0, rig.taken());
    rig.hold(4, CUT, 1);
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());

    // A drain entry without figures gives no drain.
    Rig unbuilt;
    const IrChannelEntry bare[] = {entry(0, 0), {BEAM, LIT, LIT, 1, IrSensor::DRAIN, true}};
    unbuilt.driver.configure(bare, 2);
    TEST_ASSERT_FALSE(unbuilt.driver.channelOf(IrSensor::DRAIN, found));

    // An entry whose figures lie against its inverted field has none, the one way round and the
    // other, and the log holds one warning for both.
    Rig contrary;
    const IrChannelEntry against[] = {entry(0, 0),
                                      {BEAM, CUT, LIT, 1, IrSensor::DRAIN, true},
                                      {4, LIT, CUT, 2, IrSensor::EXIT, false}};
    contrary.driver.configure(against, 3);
    TEST_ASSERT_FALSE(contrary.driver.channelOf(IrSensor::DRAIN, found));
    TEST_ASSERT_FALSE(contrary.driver.channelOf(IrSensor::EXIT, found));
    GPT2_CNT = T0_US;
    TEST_ASSERT_TRUE(contrary.driver.begin());
    TEST_ASSERT_TRUE(logged(" W ir ir.channels gives a ball value on the wrong side of the clear "
                            "value for the entry's inverted in 2 entries, first entry 1\n"));
    IrCalibration c = {};
    TEST_ASSERT_TRUE(contrary.driver.calibration(BEAM, c));
    TEST_ASSERT_TRUE(c.failed);
}

static void testSurvey() {
    Rig rig;
    const IrChannelEntry entries[] = {entry(0, 0), entry(1, 1)};
    IrSurvey surveys[IrSensing::CHANNELS];
    rig.driver.configure(entries, 2);
    TEST_ASSERT_FALSE(rig.driver.survey(surveys));
    GPT2_CNT = T0_US;
    TEST_ASSERT_TRUE(rig.driver.begin());
    TEST_ASSERT_FALSE(rig.driver.survey(nullptr));
    // A ball arrives on channel 1, and the survey measures both channels.
    rig.value[1] = 80;
    rig.wobble[1] = 3;
    const uint32_t before = rig.cycles;
    TEST_ASSERT_TRUE(rig.driver.survey(surveys));
    TEST_ASSERT_EQUAL_UINT32(IrSensing::CAL_READINGS, rig.cycles - before);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, float(CLEAR), surveys[0].mean);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 0.0f, surveys[0].noise);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 80.0f, surveys[1].mean);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 3.0f, surveys[1].noise);
    for (uint8_t c = 2; c < IrSensing::CHANNELS; ++c) {
        TEST_ASSERT_EQUAL_FLOAT(0.0f, surveys[c].mean);
        TEST_ASSERT_EQUAL_FLOAT(0.0f, surveys[c].noise);
    }
    // The ball was reported while the survey ran.
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());
    TEST_ASSERT_TRUE(rig.out[0].type == DriverEventType::BALL_DETECTED);
    TEST_ASSERT_EQUAL_UINT8(1, rig.out[0].source);
    // The thresholds stay as the start set them.
    IrCalibration c = {};
    TEST_ASSERT_TRUE(rig.driver.calibration(1, c));
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, THRESHOLD, c.threshold);
}

static void testSurveyStart() {
    Rig rig;
    const IrChannelEntry entries[] = {entry(0, 0), entry(1, 1)};
    IrSurvey surveys[IrSensing::CHANNELS];
    rig.driver.configure(entries, 2);
    TEST_ASSERT_FALSE(rig.driver.startSurvey());
    TEST_ASSERT_TRUE(rig.driver.takeSurvey(surveys) == IrSurveyStatus::NONE);
    GPT2_CNT = T0_US;
    TEST_ASSERT_TRUE(rig.driver.begin());
    // A ball lies on channel 1 while the survey runs, and nothing waits for the readings.
    rig.value[1] = 80;
    rig.wobble[1] = 3;
    const uint32_t idles = rig.phases.idles;
    TEST_ASSERT_TRUE(rig.driver.startSurvey());
    TEST_ASSERT_FALSE(rig.driver.startSurvey());
    TEST_ASSERT_FALSE(rig.driver.survey(surveys));
    TEST_ASSERT_TRUE(rig.driver.takeSurvey(surveys) == IrSurveyStatus::RUNNING);
    rig.run(IrSensing::CAL_READINGS - 1);
    TEST_ASSERT_TRUE(rig.driver.takeSurvey(surveys) == IrSurveyStatus::RUNNING);
    rig.run(1);
    TEST_ASSERT_TRUE(rig.driver.takeSurvey(surveys) == IrSurveyStatus::DONE);
    TEST_ASSERT_EQUAL_UINT32(idles, rig.phases.idles);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, float(CLEAR), surveys[0].mean);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 80.0f, surveys[1].mean);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 3.0f, surveys[1].noise);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, surveys[2].mean);
    TEST_ASSERT_TRUE(rig.driver.takeSurvey(surveys) == IrSurveyStatus::NONE);
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());
    // Readings that stop arriving fail the survey once twice their time has passed.
    TEST_ASSERT_TRUE(rig.driver.startSurvey());
    const uint32_t neededUs = IrSensing::CAL_READINGS * 2 * rig.phases.phasesUs.back();
    GPT2_CNT = GPT2_CNT + neededUs;
    TEST_ASSERT_TRUE(rig.driver.takeSurvey(surveys) == IrSurveyStatus::RUNNING);
    GPT2_CNT = GPT2_CNT + neededUs + US_PER_S;
    TEST_ASSERT_TRUE(rig.driver.takeSurvey(surveys) == IrSurveyStatus::FAILED);
    TEST_ASSERT_TRUE(rig.driver.takeSurvey(surveys) == IrSurveyStatus::NONE);
    TEST_ASSERT_TRUE(rig.driver.startSurvey());
}

static void testLatest() {
    Rig rig;
    // Channel 3 comes without figures, so it is read and has no thresholds.
    const IrChannelEntry entries[] = {entry(0, 0), {3, 0, 0, 1, IrSensor::NONE, false}};
    float value = -1.0f;
    rig.driver.configure(entries, 2);
    TEST_ASSERT_FALSE(rig.driver.latest(0, value));
    GPT2_CNT = T0_US;
    TEST_ASSERT_TRUE(rig.driver.begin());
    TEST_ASSERT_TRUE(rig.driver.latest(0, value));
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, float(CLEAR), value);
    // Each cycle sets both values anew, the channel without figures included.
    rig.value[0] = 85;
    rig.value[3] = 47;
    rig.run(1);
    TEST_ASSERT_TRUE(rig.driver.latest(0, value));
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 85.0f, value);
    TEST_ASSERT_TRUE(rig.driver.latest(3, value));
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 47.0f, value);
    // A dark reading that moves between the two dark phases leaves half a step.
    rig.phase(true);
    rig.dark[0] = DARK + 1;
    rig.phase(false);
    TEST_ASSERT_TRUE(rig.driver.latest(0, value));
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 84.5f, value);
    // A channel that is not registered, and one out of range, have no value.
    value = -1.0f;
    TEST_ASSERT_FALSE(rig.driver.latest(5, value));
    TEST_ASSERT_FALSE(rig.driver.latest(IrSensing::CHANNELS, value));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, value);
}

static void testShortBlock() {
    Rig rig;
    const IrChannelEntry entries[] = {entry(0, 0), entry(1, 1)};
    rig.driver.configure(entries, 2);
    // Every fourth cycle of the calibration ends ahead of the second channel. That cycle and the
    // one after it, which lacks the channel's dark reading from before, give the channel no
    // value. It reads a ball's value in both, which must not enter its mean.
    rig.phases.onIdle = [&rig] {
        const uint32_t step = rig.cycles % 4;
        rig.read = step == 0 ? 1 : 2;
        rig.value[1] = step <= 1 ? BALL : CLEAR;
        rig.cycle();
    };
    GPT2_CNT = T0_US;
    TEST_ASSERT_TRUE(rig.driver.begin());
    rig.phases.onIdle = [&rig] { rig.cycle(); };
    rig.read = 2;
    rig.value[1] = CLEAR;
    IrCalibration c = {};
    TEST_ASSERT_TRUE(rig.driver.calibration(1, c));
    TEST_ASSERT_FALSE(c.failed);
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, 1.0f, c.scale);
    TEST_ASSERT_EQUAL_HEX16(0, rig.driver.failed().parts);
    rig.run(2);

    // With the second channel left out, a ball on it goes unseen and one on the first is seen.
    rig.read = 1;
    rig.value[0] = BALL;
    rig.value[1] = BALL;
    rig.run(4);
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());
    TEST_ASSERT_EQUAL_UINT8(0, rig.out[0].source);
    TEST_ASSERT_EQUAL_INT(int(IrState::CLEAR), int(rig.state(1)));
    // Read whole again, the second channel needs its dark, lit and dark readings, then two values.
    rig.read = 2;
    rig.run(1);
    TEST_ASSERT_EQUAL_UINT32(0, rig.taken());
    rig.run(2);
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());
    TEST_ASSERT_TRUE(rig.out[0].type == DriverEventType::BALL_DETECTED);
    TEST_ASSERT_EQUAL_UINT8(1, rig.out[0].source);
    // The driver hands on how many readings the phases left out.
    rig.phases.missedCount = 4;
    TEST_ASSERT_EQUAL_UINT32(4, rig.driver.missed());
}

static void testMissedWarning() {
    constexpr uint32_t FIRST = 7;         // readings left out before the first warning
    constexpr uint32_t LATER = 13;        // readings left out within the minute after it
    constexpr uint32_t START_MS = 1000;   // the time of the first warning
    Rig rig;
    const IrChannelEntry entries[] = {entry(0)};
    rig.driver.configure(entries, 1);
    GPT2_CNT = T0_US;
    TEST_ASSERT_TRUE(rig.driver.begin());
    fakeMillis = START_MS;
    // The lines begin() wrote reach the file first.
    logged("");
    const size_t before = logA.content.size();
    // Nothing left out writes nothing.
    rig.driver.update();
    logged("");
    TEST_ASSERT_EQUAL_size_t(before, logA.content.size());
    // The first readings left out are warned of at once.
    rig.phases.missedCount = FIRST;
    rig.driver.update();
    TEST_ASSERT_TRUE(
        logged(" W ir the phases left out 7 readings, since their phase ended first\n"));
    // Further ones wait for the minute to pass, then come as one warning with their count.
    rig.phases.missedCount = FIRST + LATER;
    fakeMillis = START_MS + IrSensing::MISSED_WARNING_MS - 1;
    rig.driver.update();
    TEST_ASSERT_FALSE(logged(" W ir the phases left out 13 readings"));
    fakeMillis = START_MS + IrSensing::MISSED_WARNING_MS;
    rig.driver.update();
    TEST_ASSERT_TRUE(
        logged(" W ir the phases left out 13 readings, since their phase ended first\n"));
    // Once a minute has passed with nothing further left out, nothing is written.
    const size_t after = logA.content.size();
    fakeMillis = START_MS + 3 * IrSensing::MISSED_WARNING_MS;
    rig.driver.update();
    logged("");
    TEST_ASSERT_EQUAL_size_t(after, logA.content.size());
    fakeMillis = 0;
}

static void testFake() {
    constexpr uint8_t SEEN = 3;    // a channel whose sensor reads its build values
    constexpr uint8_t BLIND = 9;   // a channel whose sensor gives no light at all
    Rig rig;
    const IrChannelEntry entries[] = {entry(SEEN, 0), entry(BLIND, 1)};
    // An entry for the start before begin(), which takes no fake.
    TEST_ASSERT_FALSE(rig.driver.fake(SEEN, IrFake::BALL));
    rig.driver.configure(entries, 2);
    rig.value[BLIND] = 0;
    GPT2_CNT = T0_US;
    TEST_ASSERT_TRUE(rig.driver.begin());
    TEST_ASSERT_EQUAL_HEX16(1u << BLIND, rig.driver.failed().parts);
    TEST_ASSERT_FALSE(rig.driver.fake(0, IrFake::BALL));
    TEST_ASSERT_FALSE(rig.driver.fake(IrSensing::CHANNELS, IrFake::BALL));

    // A faked ball takes the two readings in a row a real one takes, then stays.
    TEST_ASSERT_TRUE(rig.driver.fake(SEEN, IrFake::BALL));
    rig.run(1);
    TEST_ASSERT_EQUAL_UINT32(0, rig.taken());
    rig.run(1);
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());
    TEST_ASSERT_TRUE(rig.out[0].type == DriverEventType::BALL_DETECTED);
    TEST_ASSERT_EQUAL_UINT8(SEEN, rig.out[0].source);
    float value = 0;
    TEST_ASSERT_TRUE(rig.driver.latest(SEEN, value));
    TEST_ASSERT_FLOAT_WITHIN(CLOSE, float(BALL), value);
    rig.run(5);
    TEST_ASSERT_EQUAL_UINT32(0, rig.taken());
    // A faked clear track releases it, with the time it stayed.
    TEST_ASSERT_TRUE(rig.driver.fake(SEEN, IrFake::CLEAR));
    rig.run(2);
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());
    TEST_ASSERT_TRUE(rig.out[0].type == DriverEventType::BALL_RELEASED);
    TEST_ASSERT_EQUAL_UINT32(7 * CYCLE_US / US_PER_MS,
                             payload<DriverEventType::BALL_RELEASED>(rig.out[0]));

    // OFF hands the channel its sensor again, whose ball is detected as before.
    TEST_ASSERT_TRUE(rig.driver.fake(SEEN, IrFake::OFF));
    rig.hold(SEEN, BALL, 2);
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());
    TEST_ASSERT_TRUE(rig.out[0].type == DriverEventType::BALL_DETECTED);
    rig.hold(SEEN, CLEAR, 2);
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());

    // A channel without light, failed since begin(), reports a faked ball and is no longer
    // reported failed while the fake lasts.
    const uint32_t faultCycles = (IrSensing::FAULT_MS * US_PER_MS + CYCLE_US - 1) / CYCLE_US;
    rig.run(faultCycles);
    TEST_ASSERT_TRUE(rig.driver.fake(BLIND, IrFake::BALL));
    rig.run(2);
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());
    TEST_ASSERT_TRUE(rig.out[0].type == DriverEventType::BALL_DETECTED);
    TEST_ASSERT_EQUAL_UINT8(BLIND, rig.out[0].source);
    TEST_ASSERT_TRUE(rig.driver.fake(BLIND, IrFake::CLEAR));
    rig.run(2);
    TEST_ASSERT_EQUAL_UINT32(1, rig.taken());
    TEST_ASSERT_TRUE(rig.out[0].type == DriverEventType::BALL_RELEASED);
    TEST_ASSERT_EQUAL_INT(int(IrState::CLEAR), int(rig.state(BLIND)));
}

void setUp() {}
void tearDown() {}

int main() {
    logger.begin(LogFileStart{}, LogFileStart{});
    UNITY_BEGIN();
    RUN_TEST(testPhasePlan);
    RUN_TEST(testReleaseMargin);
    RUN_TEST(testEntries);
    RUN_TEST(testBeginFails);
    RUN_TEST(testCalibration);
    RUN_TEST(testMargin);
    RUN_TEST(testHysteresis);
    RUN_TEST(testSettling);
    RUN_TEST(testEmitterLost);
    RUN_TEST(testInverted);
    RUN_TEST(testDrain);
    RUN_TEST(testSurvey);
    RUN_TEST(testSurveyStart);
    RUN_TEST(testLatest);
    RUN_TEST(testShortBlock);
    RUN_TEST(testMissedWarning);
    RUN_TEST(testFake);
    return UNITY_END();
}
