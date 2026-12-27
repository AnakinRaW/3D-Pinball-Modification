#include "solenoid-driver.h"
#include "core/pins.h"
#include "core/clock.h"
#include "logging/debug-log.h"
#include "logging/debug-trace.h"
#include "logging/logger.h"
#include <Arduino.h>
#include <inttypes.h>

static_assert(sizeof pins::SOLENOID_TRIGGERS == SolenoidDriver::COILS, "one trigger pin per coil");
static_assert(sizeof pins::SOLENOID_SENSES == SolenoidDriver::SENSES,
              "one sense pin per sensed solenoid");

/// The driver that has begun and holds the pins and their interrupts, nullptr before.
static SolenoidDriver* holder = nullptr;

template <uint8_t SOLENOID> void SolenoidDriver::onEdge() {
    holder->edge(SOLENOID);
}

FLASHMEM bool SolenoidDriver::begin() {
    if (begun) {
        return begunOk;
    }
    begun = true;
    if (holder != nullptr) {
        logWarning("solenoid", "another solenoid driver holds the pins, so this one fires no coil");
        return false;
    }
    holder = this;
    holding = true;
    begunOk = setUp();
    if (!begunOk) {
        // The trigger pins stay low, and a later driver may take them.
        holder = nullptr;
        holding = false;
    }
    return begunOk;
}

FLASHMEM bool SolenoidDriver::setUp() {
    // The pull-downs on the coil board hold every coil off until now. The level is written before
    // the pin becomes an output, so no coil sees a pulse while the pins are set up.
    for (const uint8_t pin : pins::SOLENOID_TRIGGERS) {
        digitalWriteFast(pin, LOW);
        pinMode(pin, OUTPUT);
        digitalWriteFast(pin, LOW);
    }
    if (!queue.attach(storage, QUEUE_DEPTH, out)) {
        logWarning("solenoid", "the event queue takes no further queue, so no coil fires");
        return false;
    }
    if (!tick.attach([this] { release(); }, DriverTick::PERIOD_US)) {
        logWarning("solenoid", "the driver tick refused the end of the pulls, so no coil fires");
        return false;
    }
    const uint32_t now = nowUs();
    for (uint8_t c = 0; c < COILS; ++c) {
        released[c] = now - COOL_US;
    }
    ready = true;

    // Every coil pulls once, as the stock machine does at power-on. A coil still on LATE_US past
    // the longest pull shows that the driver tick does not end the pulls. That coil is switched
    // off here, and no coil fires again, so a restart cannot repeat a pull that nothing ends.
    for (uint8_t c = 0; c < COILS; ++c) {
        fire(c);
        delayMicroseconds(PULL_MAX_US + LATE_US);
        if (pulling(c)) {
            ready = false;
            stop(c, nowUs());
            logWarning("solenoid", "coil %u was still on after %" PRIu32 " us, so no coil fires", c,
                       PULL_MAX_US + LATE_US);
            return false;
        }
        delayMicroseconds(COOL_US - LATE_US);
    }

    for (const uint8_t pin : pins::SOLENOID_SENSES) {
        pinMode(pin, INPUT);
    }
    // A contact open at the start counts as open long enough, and a contact closed at the start
    // counts toward a fault from now on.
    const uint32_t sensed = nowUs();
    for (uint8_t s = 0; s < SENSES; ++s) {
        opened[s] = sensed - COOL_US;
        closedAt[s] = sensed;
        closed[s] = digitalReadFast(pins::SOLENOID_SENSES[s]) == HIGH;
    }
    sensing = true;
    // attachInterrupt() also turns each pad's hysteresis on, which keeps the filtered edge of a
    // sense line from firing the interrupt more than once.
    attachInterrupt(digitalPinToInterrupt(pins::SOLENOID_SENSES[0]), onEdge<0>, CHANGE);
    attachInterrupt(digitalPinToInterrupt(pins::SOLENOID_SENSES[1]), onEdge<1>, CHANGE);
    attachInterrupt(digitalPinToInterrupt(pins::SOLENOID_SENSES[2]), onEdge<2>, CHANGE);
    return true;
}

FLASHMEM void SolenoidDriver::configure(const Settings& settings) {
    // One warning names every pull time out of range, with the first of them.
    uint8_t outside = 0;
    uint8_t first = 0;
    for (uint8_t c = 0; c < COILS; ++c) {
        uint32_t ms = settings.pullMs[c];
        if (ms < PULL_MIN_MS || ms > PULL_MAX_MS) {
            if (outside == 0) {
                first = c;
            }
            ++outside;
            ms = ms < PULL_MIN_MS ? PULL_MIN_MS : PULL_MAX_MS;
        }
        pullUs[c] = ms * US_PER_MS;
    }
    if (outside != 0) {
        logWarning("solenoid",
                   "pull_ms.%u %" PRIu32 " lies outside %" PRIu32 " to %" PRIu32 ", %u in all",
                   first, settings.pullMs[first], PULL_MIN_MS, PULL_MAX_MS, outside);
    }
}

bool SolenoidDriver::fire(uint8_t coil) {
    if (coil >= COILS) {
        DEBUG_LOG("solenoid: there is no coil %u\n", coil);
        return false;
    }
    // A contact's interrupt may start the same coil between the check and the switch.
    noInterrupts();
    const bool started = start(coil, nowUs());
    interrupts();
    if (!started) {
        DEBUG_LOG("solenoid: coil %u is on, cools down or has no begun driver\n", coil);
    }
    return started;
}

uint8_t SolenoidDriver::overdue() const {
    if (!holding) {
        return 0;
    }
    uint8_t coils = 0;
    for (uint8_t c = 0; c < COILS; ++c) {
        if (pulling(c) && elapsedUs(since[c], PULL_MAX_US + LATE_US)) {
            coils |= uint8_t(1u << c);
        }
    }
    return coils;
}

bool SolenoidDriver::pullSense(uint8_t solenoid, InputPull pull) {
    if (solenoid >= SENSES || !sensing) {
        DEBUG_LOG("solenoid: no pull on sense line %u\n", solenoid);
        return false;
    }
    pullInput(pins::SOLENOID_SENSES[solenoid], pull);
    return true;
}

bool SolenoidDriver::ballOn(uint8_t solenoid) const {
    if (solenoid >= SENSES) {
        DEBUG_LOG("solenoid: there is no sensed solenoid %u\n", solenoid);
        return false;
    }
    // The pull-down holds the line LOW, and a ball on the shell pulls it to the foil's HIGH.
    return sensing && digitalReadFast(pins::SOLENOID_SENSES[solenoid]) == HIGH;
}

Fault SolenoidDriver::failed() const {
    PartMask parts = 0;
    for (uint8_t s = 0; s < SENSES; ++s) {
        if (ballOn(s) && elapsedMs(closedAt[s], FAIL_MS)) {
            parts |= PartMask(1u << s);
        }
    }
    return {parts, 0};
}

void SolenoidDriver::edge(uint8_t solenoid) {
    // The level is read rather than taken from the edge's direction. Two edges closer together
    // than the interrupt's response give one call or two, each reading the level that holds.
    const uint32_t now = nowUs();
    if (digitalReadFast(pins::SOLENOID_SENSES[solenoid]) != HIGH) {
        opened[solenoid] = now;
        closed[solenoid] = false;
        return;
    }
    // A closing read twice belongs to the same closing.
    if (closed[solenoid]) {
        return;
    }
    closed[solenoid] = true;
    closedAt[solenoid] = now;
    // A contact that reopened inside the cool-down is bouncing or held by the ball, so its closing
    // fires nothing.
    if (!armed || !elapsedUs(opened[solenoid], COOL_US)) {
        return;
    }
    if (!start(solenoid, now)) {
        DEBUG_TRACE("solenoid coil busy", solenoid, 0);
        return;
    }
    out->publish<DriverEventType::SOLENOID_HIT>(now, solenoid, NoPayload{});
}

bool SolenoidDriver::start(uint8_t coil, uint32_t now) {
    if (!ready || pulling(coil) || !elapsedUs(released[coil], COOL_US)) {
        return false;
    }
    // The time is written first, so whoever finds the coil on finds the start of this pull.
    since[coil] = now;
    digitalWriteFast(pins::SOLENOID_TRIGGERS[coil], HIGH);
    started[coil] = started[coil] + 1;
    return true;
}

void SolenoidDriver::stop(uint8_t coil, uint32_t now) {
    // The time is written first, so whoever finds the coil off finds the end of this pull.
    released[coil] = now;
    digitalWriteFast(pins::SOLENOID_TRIGGERS[coil], LOW);
}

void SolenoidDriver::release() {
    // A driver whose begin() failed has stopped every coil it started, and another driver may
    // hold the pins since.
    if (!ready) {
        return;
    }
    // The tick comes every PERIOD_US, so ending a pull one period early keeps it inside its pull
    // time. configure() holds every pull time at PERIOD_US or above.
    for (uint8_t c = 0; c < COILS; ++c) {
        if (pulling(c) && elapsedUs(since[c], pullUs[c] - DriverTick::PERIOD_US)) {
            stop(c, nowUs());
        }
    }
}

bool SolenoidDriver::pulling(uint8_t coil) const {
    return (*portOutputRegister(pins::SOLENOID_TRIGGERS[coil]) &
            digitalPinToBitMask(pins::SOLENOID_TRIGGERS[coil])) != 0;
}
