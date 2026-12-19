#include "ir-sensing.h"
#include "core/clock.h"
#include "logging/debug-log.h"
#include "logging/debug-trace.h"
#include "logging/logger.h"
#include <inttypes.h>
#include <math.h>
#include <string.h>

namespace {

constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t PHASES_PER_CYCLE = 2;   // a dark phase and a lit one
// A value is the lit reading less the mean of the two dark readings around it. It is kept in half
// steps, so that mean needs no fraction.
constexpr int32_t HALVES = 2;
// collect() waits twice the time its readings take, and a few milliseconds on top for a start in
// the middle of a millisecond.
constexpr uint32_t WAIT_FACTOR = 2;
constexpr uint32_t WAIT_SLACK_MS = 10;
constexpr double THOUSANDTHS = 1000.0;   // a figure in a debug line, which formats no fraction
// The detection threshold lies midway between a channel's clear value and its ball value, so half
// their gap is the room on either side of it.
constexpr double HALF = 0.5;

}   // namespace

IrSensor irSensorNamed(const char* name) {
    for (uint8_t i = 1; name != nullptr && i < uint8_t(IrSensor::COUNT); ++i) {
        if (strcmp(IR_SENSOR_NAMES[i], name) == 0) {
            return IrSensor(i);
        }
    }
    return IrSensor::NONE;
}

void IrSensing::configure(const IrChannelEntry* entries, uint8_t n) {
    if (begun) {
        return;
    }
    count = 0;
    outOfRange = 0;
    repeated = 0;
    unbuilt = 0;
    contrary = 0;
    named = 0;
    uint32_t sensorsNamed = 0;   // bit n for the sensor IrSensor(n)
    for (uint8_t& place : placeOf) {
        place = NONE;
    }
    for (uint8_t i = 0; entries != nullptr && i < n; ++i) {
        const IrChannelEntry& e = entries[i];
        if (e.channel >= CHANNELS) {
            if (outOfRange++ == 0) {
                firstOutOfRange = i;
            }
            continue;
        }
        if (placeOf[e.channel] != NONE) {
            if (repeated++ == 0) {
                firstRepeated = i;
            }
            continue;
        }
        const bool figures = e.ballBuild != e.clearBuild && e.ballBuild <= IrPhases::FULL_SCALE &&
                             e.clearBuild <= IrPhases::FULL_SCALE;
        if (!figures && unbuilt++ == 0) {
            firstUnbuilt = i;
        }
        // An inverted channel's ball lowers its value, any other channel's ball raises it.
        const bool along = (e.ballBuild < e.clearBuild) == e.inverted;
        if (figures && !along && contrary++ == 0) {
            firstContrary = i;
        }
        const bool built = figures && along;
        IrSensor sensor = e.sensor < IrSensor::COUNT ? e.sensor : IrSensor::NONE;
        const uint32_t sensorBit = 1u << uint32_t(sensor);
        if (sensor != IrSensor::NONE && (sensorsNamed & sensorBit) != 0) {
            if (named++ == 0) {
                firstNamed = i;
            }
            sensor = IrSensor::NONE;
        }
        sensorsNamed |= sensorBit;
        // The slot goes in behind every slot of the same or a lower order, so the slots stay in
        // the read order.
        uint8_t at = count;
        while (at > 0 && slots[at - 1].order > e.order) {
            slots[at] = slots[at - 1];
            --at;
        }
        slots[at] = {e.channel, e.order, built, e.inverted, sensor, e.clearBuild, e.ballBuild};
        placeOf[e.channel] = at;
        ++count;
    }
    for (uint8_t at = 0; at < count; ++at) {
        placeOf[slots[at].number] = at;
    }
}

void IrSensing::reportEntries() const {
    if (outOfRange != 0) {
        logWarning("ir", "ir.channels names no channel in %u entries, first entry %u", outOfRange,
                   firstOutOfRange);
    }
    if (repeated != 0) {
        logWarning("ir", "ir.channels repeats a channel in %u entries, first entry %u", repeated,
                   firstRepeated);
    }
    if (unbuilt != 0) {
        logWarning("ir",
                   "ir.channels lacks a ball value apart from the clear value in %u entries, "
                   "first entry %u",
                   unbuilt, firstUnbuilt);
    }
    if (contrary != 0) {
        logWarning("ir",
                   "ir.channels gives a ball value on the wrong side of the clear value for the "
                   "entry's inverted in %u entries, first entry %u",
                   contrary, firstContrary);
    }
    if (named != 0) {
        logWarning("ir",
                   "ir.channels names a sensor an earlier entry named in %u entries, first "
                   "entry %u",
                   named, firstNamed);
    }
}

bool IrSensing::begin() {
    if (begun) {
        return begunOk;
    }
    begun = true;
    reportEntries();
    // A driver without a channel takes no queue, since it never publishes.
    if (count == 0) {
        logWarning("ir", "no channel is registered");
        return false;
    }
    if (!queue.attach(storage, QUEUE_DEPTH, out)) {
        logWarning("ir", "the event queue takes no further queue");
        return false;
    }
    if (!phases.begin(onPhase, this)) {
        logWarning("ir", "the converters' bus and the phase timer are held");
        return false;
    }
    // Channel n sits on converter input n.
    uint8_t inputs[CHANNELS];
    for (uint8_t at = 0; at < count; ++at) {
        inputs[at] = slots[at].number;
    }
    uint16_t lacking = 0;
    for (uint8_t choice = 0; choice < uint8_t(IrPhaseChoice::COUNT); ++choice) {
        if (!planIrPhase(count, IrPhaseChoice(choice), plan)) {
            logWarning("ir", "the read block of %u channels fits no phase", count);
            return false;
        }
        cycleUs = PHASES_PER_CYCLE * plan.phaseUs;
        faultCycles = (FAULT_MS * US_PER_MS + cycleUs - 1) / cycleUs;
        litRead = 0;
        darkRead = 0;
        cycles = 0;
        if (!phases.start(plan.phaseUs, plan.firstReadUs, inputs, count) ||
            !collect(SETTLE_CYCLES)) {
            phases.stop();
            logWarning("ir", "no readings arrive from the converters");
            return false;
        }
        lacking = calibrate();
        if (lacking == 0 || choice + 1 == uint8_t(IrPhaseChoice::COUNT)) {
            break;
        }
        // A longer phase lets the sensors settle further, which widens the room between a
        // channel's clear value and its ball value.
        DEBUG_LOG("ir: the thresholds lack room at a phase of %" PRIu32 " us, a longer one follows",
                  plan.phaseUs);
        phases.stop();
    }
    if (lacking != 0) {
        uint8_t channels = 0;
        uint8_t first = NONE;
        for (uint8_t at = 0; at < count; ++at) {
            if ((lacking & (1u << at)) == 0) {
                continue;
            }
            calibrations[at].failed = true;
            failedAtStart = PartMask(failedAtStart | (1u << slots[at].number));
            causesAtStart |= NO_ROOM;
            if (channels++ == 0) {
                first = slots[at].number;
            }
        }
        logWarning("ir",
                   "the thresholds lack room at every phase on %u channels, first "
                   "channel %u",
                   channels, first);
    }
    for (uint8_t at = 0; at < count; ++at) {
        states[at] = uint8_t(IrState::CLEAR);
        changedCycle[at] = cycles;
        inARow[at] = 0;
        lowCycles[at] = 0;
    }
    lowMask = 0;
    running = true;
    begunOk = true;
    DEBUG_LOG("ir: %u channels at a phase of %" PRIu32 " us, noise %ld thousandths of a step",
              count, plan.phaseUs, lround(double(noiseSteps) * THOUSANDTHS));
    return true;
}

void IrSensing::startCollect(uint32_t settleCycles) {
    // The interrupt leaves the sums alone while collectLeft is 0.
    collectLeft = 0;
    for (uint8_t at = 0; at < count; ++at) {
        sum[at] = 0;
        sumSquares[at] = 0;
    }
    settleLeft = settleCycles;
    const uint32_t neededMs = (settleCycles + CAL_READINGS) * cycleUs / US_PER_MS;
    collectLimitMs = WAIT_FACTOR * neededMs + WAIT_SLACK_MS;
    collectStartUs = nowUs();
    collectLeft = CAL_READINGS;
}

bool IrSensing::collect(uint32_t settleCycles) {
    startCollect(settleCycles);
    // Each idle pass takes a millisecond, so the passes count the time limit.
    for (uint32_t pass = 0; pass < collectLimitMs && collectLeft != 0; ++pass) {
        phases.idle();
    }
    if (collectLeft != 0) {
        collectLeft = 0;
        DEBUG_LOG("ir: the readings did not arrive within %" PRIu32 " ms", collectLimitMs);
        return false;
    }
    return true;
}

IrSurvey IrSensing::surveyOf(uint8_t at) const {
    const double mean = double(sum[at]) / CAL_READINGS;
    const double variance = double(sumSquares[at]) / CAL_READINGS - mean * mean;
    return {float(mean / HALVES), float(sqrt(variance > 0.0 ? variance : 0.0) / HALVES)};
}

uint16_t IrSensing::calibrate() {
    const double margin = irReleaseMargin(plan.phaseUs);
    uint8_t noiseAt = NONE;
    failedAtStart = 0;
    causesAtStart = 0;
    for (uint8_t at = 0; at < count; ++at) {
        const Slot& slot = slots[at];
        IrCalibration& c = calibrations[at];
        c = {};
        if (!slot.built) {
            c.failed = true;
            failedAtStart = PartMask(failedAtStart | (1u << slot.number));
            causesAtStart |= NO_BUILD_VALUES;
            continue;
        }
        // The channel calibrates against the build value it reads nearer to, as a ratio: under
        // the geometric middle of the two that is the clear value, above it the ball value.
        const double mean = double(surveyOf(at).mean);
        // A broken beam reads near zero, which gives no ratio, so an inverted channel compares
        // with the arithmetic middle and keeps the scale 1 while a ball breaks it.
        const bool nearClear = slot.inverted
                                   ? mean * HALVES > double(slot.clearBuild) + slot.ballBuild
                                   : mean * mean < double(slot.clearBuild) * slot.ballBuild;
        const double build = nearClear ? slot.clearBuild : slot.ballBuild;
        double scale = slot.inverted && !nearClear ? 1.0 : mean / build;
        if (scale < 1.0 / double(NEAR_FACTOR) || scale > double(NEAR_FACTOR)) {
            c.failed = true;
            failedAtStart = PartMask(failedAtStart | (1u << slot.number));
            causesAtStart |= FAR_FROM_BUILD;
            scale = 1.0;
        } else if (nearClear && noiseAt == NONE) {
            noiseAt = at;
        }
        c.scale = float(scale);
        c.clear = float(slot.clearBuild * scale);
        c.ball = float(slot.ballBuild * scale);
        c.threshold = float(double(c.clear + c.ball) * HALF);
    }
    // A ball's reflection flickers with the ball, so the noise comes from a channel that reads
    // clear wherever one does.
    const float measured = surveyOf(noiseAt == NONE ? 0 : noiseAt).noise;
    noiseSteps = measured > ROUNDING_NOISE ? measured : ROUNDING_NOISE;

    uint16_t lacking = 0;
    for (uint8_t at = 0; at < count; ++at) {
        IrCalibration& c = calibrations[at];
        if (!slots[at].built) {
            continue;
        }
        // The noise sets the least distance, and a quarter of the gap a wider one wherever the
        // noise is small against the ball's signal.
        const float byNoise = float(margin) * noiseSteps;
        const float gap = fabsf(c.ball - c.clear);
        const float byGap = gap * RELEASE_SHARE;
        const float back = byGap > byNoise ? byGap : byNoise;
        c.release = slots[at].inverted ? c.threshold + back : c.threshold - back;
        thresholdHalf[at] = int32_t(lround(double(c.threshold) * HALVES));
        releaseHalf[at] = int32_t(lround(double(c.release) * HALVES));
        // An inverted channel reads a dark emitter as a ball, which the fault rule cannot tell
        // apart, so its floor lies out of reach.
        faultHalf[at] = slots[at].inverted
                            ? INT32_MIN
                            : int32_t(lround(double(c.clear) * double(FAULT_SHARE) * HALVES));
        // The release threshold has to clear the clear value by CLEAR_MARGIN times the noise.
        const double room = double(gap) * HALF;
        if (!c.failed && room < (margin + double(CLEAR_MARGIN)) * double(noiseSteps)) {
            lacking = uint16_t(lacking | (1u << at));
        }
    }
    return lacking;
}

bool IrSensing::survey(IrSurvey* results) {
    if (!begunOk || results == nullptr || surveying) {
        DEBUG_LOG("ir: survey() refused, %s", !begunOk             ? "not begun"
                                              : results == nullptr ? "no results"
                                                                   : "a survey runs");
        return false;
    }
    if (!collect(0)) {
        return false;
    }
    for (uint8_t number = 0; number < CHANNELS; ++number) {
        results[number] = placeOf[number] == NONE ? IrSurvey{} : surveyOf(placeOf[number]);
    }
    return true;
}

bool IrSensing::startSurvey() {
    if (!begunOk || surveying) {
        DEBUG_LOG("ir: startSurvey() refused, %s", begunOk ? "a survey runs" : "not begun");
        return false;
    }
    startCollect(0);
    surveying = true;
    return true;
}

IrSurveyStatus IrSensing::takeSurvey(IrSurvey* results) {
    if (!surveying) {
        return IrSurveyStatus::NONE;
    }
    if (collectLeft == 0) {
        surveying = false;
        for (uint8_t number = 0; results != nullptr && number < CHANNELS; ++number) {
            results[number] = placeOf[number] == NONE ? IrSurvey{} : surveyOf(placeOf[number]);
        }
        return IrSurveyStatus::DONE;
    }
    if (elapsedMs(collectStartUs, collectLimitMs)) {
        collectLeft = 0;
        surveying = false;
        DEBUG_LOG("ir: the readings did not arrive within %" PRIu32 " ms", collectLimitMs);
        return IrSurveyStatus::FAILED;
    }
    return IrSurveyStatus::RUNNING;
}

IrState IrSensing::getState(uint8_t channel, uint32_t& heldMs) const {
    heldMs = 0;
    if (!begunOk || channel >= CHANNELS || placeOf[channel] == NONE) {
        return IrState::CLEAR;
    }
    const uint8_t at = placeOf[channel];
    // The interrupt may change the state between the two reads, so they are taken again until
    // the state has held across them.
    uint8_t state = 0;
    uint32_t since = 0;
    do {
        state = states[at];
        since = changedCycle[at];
    } while (state != states[at]);
    const uint64_t ms = uint64_t(cycles - since) * cycleUs / US_PER_MS;
    heldMs = ms > UINT32_MAX ? UINT32_MAX : uint32_t(ms);
    return IrState(state);
}

Fault IrSensing::failed() const {
    if (!begunOk) {
        return {};
    }
    const PartMask low = lowMask;
    return {PartMask(failedAtStart | low), causesAtStart | (low != 0 ? DARK : 0)};
}

bool IrSensing::latest(uint8_t channel, float& value) const {
    if (!begunOk || channel >= CHANNELS || placeOf[channel] == NONE) {
        return false;
    }
    const uint8_t at = placeOf[channel];
    if ((valued & (1u << at)) == 0) {
        return false;
    }
    value = float(latestHalf[at]) / HALVES;
    return true;
}

FLASHMEM bool IrSensing::fake(uint8_t channel, IrFake level) {
    if (!begunOk) {
        DEBUG_LOG("ir: the driver has not begun, so channel %u takes no fake\n", channel);
        return false;
    }
    if (channel >= CHANNELS || placeOf[channel] == NONE) {
        DEBUG_LOG("ir: channel %u is not read, so it takes no fake\n", channel);
        return false;
    }
    const uint8_t at = placeOf[channel];
    if (!slots[at].built) {
        DEBUG_LOG("ir: channel %u has no build values, so it takes no fake\n", channel);
        return false;
    }
    const uint32_t bit = 1u << at;
    if (level == IrFake::OFF) {
        faked = uint16_t(faked & ~bit);
        return true;
    }
    const IrCalibration& c = calibrations[at];
    const float steps = level == IrFake::BALL ? c.ball : c.clear;
    // The value is written before the bit, so the interrupt never takes a fake without its
    // value.
    fakeHalf[at] = int32_t(lround(double(steps) * HALVES));
    faked = uint16_t(faked | bit);
    return true;
}

FLASHMEM bool IrSensing::listen(uint8_t channel, Listener fn, void* owner) {
    if (fn == nullptr || channel >= CHANNELS || placeOf[channel] == NONE ||
        !slots[placeOf[channel]].built) {
        DEBUG_LOG("ir: listen() refused for channel %u", unsigned(channel));
        return false;
    }
    // The interrupt reads the place before the listener, so the listener is set first.
    listenedAt = NONE;
    listener = fn;
    listenerOwner = owner;
    listenedAt = placeOf[channel];
    return true;
}

bool IrSensing::channelOf(IrSensor sensor, uint8_t& channel) const {
    for (uint8_t at = 0; sensor != IrSensor::NONE && at < count; ++at) {
        if (slots[at].built && slots[at].sensor == sensor) {
            channel = slots[at].number;
            return true;
        }
    }
    return false;
}

uint8_t IrSensing::channels(uint8_t (&numbers)[CHANNELS]) const {
    for (uint8_t at = 0; at < count; ++at) {
        numbers[at] = slots[at].number;
    }
    return count;
}

bool IrSensing::calibration(uint8_t channel, IrCalibration& result) const {
    if (!begunOk || channel >= CHANNELS || placeOf[channel] == NONE) {
        return false;
    }
    result = calibrations[placeOf[channel]];
    return true;
}

void IrSensing::update() {
    const uint32_t missedNow = phases.missed();
    const uint32_t now = millis();
    if (missedNow == missedWarned || (warned && now - warnedMs < MISSED_WARNING_MS)) {
        return;
    }
    logWarning("ir", "the phases left out %" PRIu32 " readings, since their phase ended first",
               missedNow - missedWarned);
    missedWarned = missedNow;
    warnedMs = now;
    warned = true;
}

void IrSensing::onPhase(void* self, bool lit, const uint16_t* readings, uint8_t read) {
    static_cast<IrSensing*>(self)->takePhase(lit, readings, read);
}

void IrSensing::takePhase(bool lit, const uint16_t* readings, uint8_t read) {
    if (lit) {
        for (uint8_t at = 0; at < read; ++at) {
            litReadings[at] = readings[at];
        }
        litRead = read;
        return;
    }
    // A value needs the channel's reading from the dark phase before, the lit phase and this
    // dark phase. A phase that ended ahead of its read block leaves its last channels out.
    uint8_t whole = read < litRead ? read : litRead;
    if (darkRead < whole) {
        whole = darkRead;
    }
    cycles = cycles + 1;
    if (whole > 0) {
        // Only a cycle that read every channel enters the collected values, so every channel's
        // sum holds the same readings.
        bool collecting = collectLeft != 0 && whole == count;
        if (collecting && settleLeft != 0) {
            settleLeft = settleLeft - 1;
            collecting = false;
        }
        const uint32_t now = nowUs();
        for (uint8_t at = 0; at < whole; ++at) {
            int32_t value = HALVES * int32_t(litReadings[at]) - darkReadings[at] - readings[at];
            if ((faked & (1u << at)) != 0) {
                value = fakeHalf[at];
            }
            latestHalf[at] = value;
            if (collecting) {
                sum[at] += value;
                sumSquares[at] += uint32_t(value * value);
            }
            // A failed channel's thresholds carry no meaning, so it reports a ball only while
            // the operator test fakes one.
            const bool trusted = !calibrations[at].failed || (faked & (1u << at)) != 0;
            if (running && slots[at].built && trusted) {
                detect(at, value, now);
            }
        }
        if (collecting) {
            collectLeft = collectLeft - 1;
        }
        valued = uint16_t(valued | ((1u << whole) - 1));
    }
    for (uint8_t at = 0; at < read; ++at) {
        darkReadings[at] = readings[at];
    }
    darkRead = read;
    litRead = 0;
}

void IrSensing::detect(uint8_t at, int32_t value, uint32_t now) {
    const uint8_t number = slots[at].number;
    const bool ball = states[at] == uint8_t(IrState::BALL);
    // A state changes only once the value has passed its threshold in ir::CONFIRMATIONS readings
    // in a row: above the detection threshold for a ball, under the release threshold for none.
    // An inverted channel takes the two the other way round. The drain's channel reports a ball
    // after one reading, since a fast ball crosses it within two.
    const bool past = slots[at].inverted
                          ? (ball ? value > releaseHalf[at] : value < thresholdHalf[at])
                          : (ball ? value < releaseHalf[at] : value > thresholdHalf[at]);
    if (!past) {
        inARow[at] = 0;
    } else if (++inARow[at] >= (slots[at].sensor == IrSensor::DRAIN && !ball
                                    ? ir::DRAIN_CONFIRMATIONS
                                    : ir::CONFIRMATIONS)) {
        inARow[at] = 0;
        const uint64_t heldMs = uint64_t(cycles - changedCycle[at]) * cycleUs / US_PER_MS;
        states[at] = uint8_t(ball ? IrState::CLEAR : IrState::BALL);
        changedCycle[at] = cycles;
        const uint32_t stayedMs = heldMs > UINT32_MAX ? UINT32_MAX : uint32_t(heldMs);
        // A released ball's second number is the milliseconds it stayed. A full queue drops the
        // event, which its trace names.
        const bool kept =
            ball ? out->publish<DriverEventType::BALL_RELEASED>(now, number, stayedMs)
                 : out->publish<DriverEventType::BALL_DETECTED>(now, number, NoPayload{});
        if (ball) {
            DEBUG_TRACE("ir ball released", number, int32_t(stayedMs));
        } else {
            DEBUG_TRACE("ir ball detected", number, 0);
        }
        if (!kept) {
            DEBUG_TRACE("ir event dropped", number, ball ? 1 : 0);
        }
        if (at == listenedAt) {
            listener(listenerOwner, !ball, now);
        }
    }
    // A ball only raises the value, so a value that stays low means the emitter gives no light.
    const uint32_t bit = 1u << number;
    // The second number of a trace is the value in half steps.
    if (value >= faultHalf[at]) {
        lowCycles[at] = 0;
        if ((lowMask & bit) != 0) {
            lowMask = PartMask(lowMask & ~bit);
            DEBUG_TRACE("ir emitter back", number, value);
        }
    } else if (lowCycles[at] < faultCycles) {
        lowCycles[at] = lowCycles[at] + 1;
        if (lowCycles[at] == faultCycles) {
            lowMask = PartMask(lowMask | bit);
            DEBUG_TRACE("ir emitter lost", number, value);
        }
    }
}
