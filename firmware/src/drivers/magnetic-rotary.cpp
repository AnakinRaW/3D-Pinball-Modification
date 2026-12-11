#include "magnetic-rotary.h"
#include "core/clock.h"
#include "logging/debug-trace.h"
#include "logging/logger.h"
#include <Arduino.h>

constexpr uint8_t ADDRESS = 0x36;   // AS5600 datasheet: the slave address
/// AS5600 datasheet, Figure 21: the registers the driver reads
constexpr uint8_t STATUS = 0x0B;
constexpr uint8_t RAW_ANGLE = 0x0C;   // the high byte
constexpr uint8_t AGC = 0x1A;
/// AS5600 datasheet, Figure 21: the bits of STATUS
constexpr uint8_t MAGNET_DETECTED = 0x20;     // MD
constexpr uint8_t MAGNET_TOO_WEAK = 0x10;     // ML
constexpr uint8_t MAGNET_TOO_STRONG = 0x08;   // MH
/// AS5600 datasheet, Figure 21: RAW ANGLE(11:8) in the lower four bits of the high byte
constexpr uint32_t ANGLE_HIGH_MASK = 0x0F;
constexpr uint32_t BYTE_BITS = 8;
constexpr int32_t HALF_TURN = MagneticRotaryDriver::STEPS / 2;

/// Gets the angle that RAW ANGLE's two bytes hold.
///
/// @param bytes  RAW ANGLE, high byte first.
static uint16_t angleOf(const uint8_t* bytes) {
    return uint16_t((uint32_t(bytes[0]) & ANGLE_HIGH_MASK) << BYTE_BITS | uint32_t(bytes[1]));
}

FLASHMEM MagneticRotaryDriver::MagneticRotaryDriver(io::I2cBus& bus, EventQueue& queue,
                                                    DriverTick& ticker)
    : bus(bus), queue(queue), ticker(ticker), readStatus(ADDRESS, &STATUS, 1, &statusByte, 1, {}),
      readAgc(ADDRESS, &AGC, 1, &agcByte, 1, {}),
      pointAtAngle(ADDRESS, &RAW_ANGLE, 1, angleBytes, ANGLE_BYTES, {}),
      readAngle(ADDRESS, nullptr, 0, angleBytes, ANGLE_BYTES,
                [this](uint32_t errors) { done(errors, false); }),
      watchStatus(ADDRESS, &STATUS, 1, &watchedStatus, 1,
                  [this](uint32_t errors) { statusDone(errors); }),
      watchAgc(ADDRESS, &AGC, 1, &watchedAgc, 1, [this](uint32_t errors) { agcDone(errors); }),
      repoint(ADDRESS, &RAW_ANGLE, 1, angleBytes, ANGLE_BYTES,
              [this](uint32_t errors) { done(errors, true); }) {}

/// Packs STATUS and AGC into the word lastMagnet keeps.
static uint16_t magnetWord(uint8_t status, uint8_t agc) {
    return uint16_t(uint32_t(status) << BYTE_BITS | agc);
}

FLASHMEM bool MagneticRotaryDriver::begin() {
    if (begun) {
        return begunOk;
    }
    begun = true;
    if (!queue.attach(storage, QUEUE_DEPTH, out)) {
        logWarning("rotary", "the event queue refused the rotor events");
        return false;
    }
    // The tick asks for reads only once begin() has set the first angle and the magnet. After a
    // read of the magnet it points the AS5600 back at its angle first.
    if (!ticker.attach(
            [this] {
                if (!begunOk || magnetReading) {
                    return;
                }
                bus.request(pointerAway ? repoint : readAngle);
            },
            DriverTick::PERIOD_US)) {
        logWarning("rotary", "the driver tick refused the rotary reads");
        return false;
    }
    // RAW ANGLE is read last, since the AS5600 keeps its pointer on the high byte of RAW ANGLE
    // after a read there, so each later read needs no write of the pointer (datasheet, Automatic
    // Increment of the Address Pointer).
    uint32_t errors = bus.requestAndWait(readStatus);
    if (errors == 0) {
        errors = bus.requestAndWait(readAgc);
    }
    if (errors == 0) {
        errors = bus.requestAndWait(pointAtAngle);
    }
    if (errors != 0) {
        // A sensor missing at the start counts as failed until the next start, so the fault shows
        // from the device monitor's first check on.
        lastErrors = errors;
        missing = true;
        logWarning("rotary", "the AS5600 does not answer, error flags 0x%lx",
                   static_cast<unsigned long>(errors));
        return false;
    }
    // readAngle is attached last, so the bus serves the magnet's reads ahead of it.
    bus.attach(watchStatus);
    bus.attach(watchAgc);
    bus.attach(repoint);
    bus.attach(readAngle);
    lastMagnet = magnetWord(statusByte, agcByte);
    found.detected = (statusByte & MAGNET_DETECTED) != 0;
    found.tooWeak = (statusByte & MAGNET_TOO_WEAK) != 0;
    found.tooStrong = (statusByte & MAGNET_TOO_STRONG) != 0;
    found.agc = agcByte;
    lastAngle = angleOf(angleBytes);
    lastGoodUs = nowUs();
    if (!found.detected) {
        logWarning("rotary", "the AS5600 sees no magnet, so the sea lion reports nothing");
    } else if (found.tooWeak) {
        logWarning("rotary", "the magnet is too far from the AS5600, gain %u", unsigned(found.agc));
    } else if (found.tooStrong) {
        logWarning("rotary", "the magnet is too close to the AS5600, gain %u", unsigned(found.agc));
    } else {
        logInfo("rotary", "the magnet sits at a gain of %u", unsigned(found.agc));
    }
    begunOk = true;
    return true;
}

Fault MagneticRotaryDriver::failed() const {
    if (missing) {
        return {1, lastErrors};
    }
    if (!begunOk || !elapsedMs(lastGoodUs, FAIL_MS)) {
        return {};
    }
    return {1, lastErrors};
}

MagnetState MagneticRotaryDriver::magnet() const {
    if (!begunOk) {
        return found;
    }
    // One load gives STATUS and AGC from the same read.
    const uint16_t word = lastMagnet;
    const uint8_t status = uint8_t(word >> BYTE_BITS);
    return {(status & MAGNET_DETECTED) != 0, (status & MAGNET_TOO_WEAK) != 0,
            (status & MAGNET_TOO_STRONG) != 0, uint8_t(word)};
}

void MagneticRotaryDriver::done(uint32_t errors, bool pointed) {
    // An angle read that ends while the pointer lies off RAW ANGLE read another register, which
    // gives no angle. It ran on a request made before the read of the magnet.
    if (!pointed && pointerAway) {
        return;
    }
    if (errors != 0) {
        // The read is dropped, and the next tick asks for a new one. A run of failed reads is
        // traced once at its start and once at its end.
        lastErrors = errors;
        if (!failing) {
            failing = true;
            DEBUG_TRACE("rotary read failed", int32_t(errors), 0);
        }
        return;
    }
    if (failing) {
        failing = false;
        DEBUG_TRACE("rotary reads again", 0, 0);
    }
    const uint32_t now = nowUs();
    lastGoodUs = now;
    if (pointed) {
        pointerAway = false;
    }
    if (magnetWatched) {
        angleReads = angleReads + 1;
        if (angleReads >= MAGNET_READS) {
            // STATUS and AGC move the pointer, and the tick points it back once both have ended.
            angleReads = 0;
            pointerAway = true;
            magnetReading = true;
            bus.request(watchStatus);
        }
    }
    // Without a magnet the angle is noise, so the driver reads on for failed() and keeps still.
    if (!found.detected) {
        return;
    }
    const uint16_t angle = angleOf(angleBytes);
    // The difference modulo a turn, taken between minus and plus half a turn, is the step the rod
    // turned since the last reading, also across the angle's wrap from STEPS - 1 to 0.
    const int32_t step =
        (int32_t(angle) - int32_t(lastAngle) + STEPS + HALF_TURN) % STEPS - HALF_TURN;
    lastAngle = angle;
    steps = steps + uint32_t(step);
    report(now);
}

void MagneticRotaryDriver::statusDone(uint32_t errors) {
    if (errors != 0) {
        // The magnet keeps its last reading, and the tick points the AS5600 back.
        magnetReading = false;
        return;
    }
    bus.request(watchAgc);
}

void MagneticRotaryDriver::agcDone(uint32_t errors) {
    if (errors == 0) {
        lastMagnet = magnetWord(watchedStatus, watchedAgc);
    }
    magnetReading = false;
}

void MagneticRotaryDriver::report(uint32_t now) {
    const uint32_t position = steps;
    const int32_t moved = int32_t(position - published);
    if (moved >= DEAD_STEPS || moved <= -DEAD_STEPS) {
        // An event the full queue refuses is tried again after the next read, with the position
        // by then.
        if (out->publish<DriverEventType::ROTOR_MOVED>(now, SENSOR, position)) {
            published = position;
            moving = true;
            stillReads = 0;
        }
        return;
    }
    if (!moving) {
        return;
    }
    stillReads = stillReads + 1;
    if (stillReads >= STILL_READS &&
        out->publish<DriverEventType::ROTOR_STOPPED>(now, SENSOR, position)) {
        published = position;
        moving = false;
    }
}
