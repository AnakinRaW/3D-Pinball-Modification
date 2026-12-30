#include "drain.h"
#include "core/clock.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <inttypes.h>

namespace {
constexpr uint32_t US_PER_MS = 1000;
constexpr const char* WHO = "drain";
}   // namespace

bool Drain::translate(const DriverEvent& in, PinballEvents& out) {
    out = {};
    if (in.type == DriverEventType::BALL_DRAINED) {
        if (loose > 0) {
            --loose;
        }
        // The ball has nowhere to go but the store.
        owed = owed < BALLS ? uint8_t(owed + 1) : owed;
        drainedUs = in.time;
        events[0] = {in.time, EventType::BALL_DRAINED, 0, 0};
        out = {events, 1};
        return true;
    }
    if (in.type == DriverEventType::CONTACT_CLOSED) {
        // Every other contact belongs to a hit target.
        if (in.source != FRONT_SOURCE && in.source != BACK_SOURCE) {
            return false;
        }
        // Until the first update() has counted the store, a closure adds no ball.
        if (!counting) {
            return true;
        }
        count(in.time, out);
        return true;
    }
    if (in.type != DriverEventType::BALL_DETECTED && in.type != DriverEventType::BALL_RELEASED) {
        return false;
    }
    uint8_t channel = 0;
    // The beam's own readings reach the game as BALL_DRAINED from the break beam driver.
    if (ir.channelOf(IrSensor::DRAIN, channel) && in.source == channel) {
        return true;
    }
    if (!ir.channelOf(IrSensor::EXIT, channel) || in.source != channel) {
        return false;
    }
    if (in.type != DriverEventType::BALL_DETECTED) {
        return true;
    }
    // Every release lets exactly one ball past the exit, so a ball the separator did not let
    // through means two balls in one release or a fault of the channel.
    if (!underWay()) {
        logWarning(WHO, phase == Phase::CLOSING ? "a second ball passed the exit in one release"
                                                : "a ball passed the exit outside a release");
        ++loose;
        // A ball the foils still show has not left, whatever the channel reports.
        counted = counted > shown() ? uint8_t(counted - 1) : counted;
        assumed = assumed < counted ? assumed : counted;
        return true;
    }
    complete(in.time);
    out = {events, 1};
    return true;
}

bool Drain::update(uint32_t now, PinballEvents& out) {
    out = {};
    // The operator test moves the separator as well, which may let balls out unseen.
    const bool atEnd = servo.position() == ServoDriver::Position::END;
    if ((phase == Phase::IDLE && atEnd) || (phase == Phase::OPEN && !atEnd)) {
        phase = Phase::IDLE;
        counting = false;
    }
    // The first pass of the main loop comes after the start, so the foils read the balls at rest.
    if (!counting) {
        counted = shown();
        assumed = 0;
        owed = 0;
        counting = true;
    }
    return step(now, out) || count(now, out);
}

bool Drain::underWay() const {
    return phase != Phase::IDLE && !released;
}

uint8_t Drain::shown() const {
    const uint32_t closed = contacts.closed();
    return uint8_t(((closed >> FRONT_SOURCE) & 1U) + ((closed >> BACK_SOURCE) & 1U));
}

bool Drain::count(uint32_t time, PinballEvents& out) {
    const uint8_t balls = shown();
    uint8_t made = 0;
    while (counted < balls && made < MAX_EVENTS) {
        ++counted;
        owed = owed > 0 ? uint8_t(owed - 1) : owed;
        events[made] = {time, EventType::BALL_STORED, 0, counted};
        ++made;
    }
    if (counted >= BALLS) {
        owed = 0;
    }
    // Every ball the foils show is proven, so only the rest can be a mere assumption.
    const uint8_t unproven = counted > balls ? uint8_t(counted - balls) : 0;
    assumed = assumed < unproven ? assumed : unproven;
    if (made == 0 && owed > 0 && elapsedUs(drainedUs, STORE_MS * US_PER_MS)) {
        logWarning(WHO, "the foils never showed a drained ball, which counts as stored");
        ++counted;
        --owed;
        events[0] = {time, EventType::BALL_STORED, 0, counted};
        made = 1;
    }
    out = {events, made};
    return made > 0;
}

bool Drain::step(uint32_t now, PinballEvents& out) {
    if (!releasing() || !elapsedUs(sinceUs, spanUs)) {
        return false;
    }
    if (phase == Phase::JIGGLING) {
        turn(now);
        return false;
    }
    if (phase == Phase::CLOSING) {
        phase = Phase::IDLE;
        return false;
    }
    if (round < settings.rounds) {
        DEBUG_LOG("drain: the exit has seen no ball, round %u turns the separator",
                  unsigned(round + 1));
        ++round;
        leg = 0;
        phase = Phase::JIGGLING;
        turn(now);
        return false;
    }
    // A shake lets the ball out only with the front finger down, so the separator stays.
    DEBUG_LOG("drain: no ball reached the exit, the release failed");
    phase = Phase::OPEN;
    events[0] = {now, EventType::RELEASE_FAILED, 0, 0};
    out = {events, 1};
    return true;
}

uint8_t Drain::stored() const {
    return counting ? counted : shown();
}

bool Drain::ballAt(Place place) const {
    const uint8_t source = place == Place::FRONT ? FRONT_SOURCE : BACK_SOURCE;
    return ((uint32_t(contacts.closed()) >> source) & 1U) != 0;
}

uint8_t Drain::known() const {
    const uint8_t balls = uint8_t(stored() + loose + owed);
    return balls < BALLS ? balls : BALLS;
}

void Drain::confirm(uint8_t balls) {
    const uint8_t most = balls < BALLS ? balls : BALLS;
    const uint8_t before = stored();
    if (most > before) {
        assumed = uint8_t(assumed + most - before);
    }
    counted = before > most ? before : most;
    counting = true;
    // The balls that were out or on their way are among the counted ones now.
    owed = 0;
    loose = 0;
}

void Drain::reset() {
    // A ball that no turn and no shake let out may never have been there.
    const uint8_t doubtful = phase == Phase::OPEN && assumed == 0 ? 1 : assumed;
    const uint8_t balls = shown();
    const uint8_t unproven = counted > balls ? uint8_t(counted - balls) : 0;
    counted = uint8_t(counted - (doubtful < unproven ? doubtful : unproven));
    assumed = 0;
    // An open separator would let the balls of the next game roll straight through.
    if (phase != Phase::IDLE && phase != Phase::CLOSING) {
        close(nowUs());
    }
}

bool Drain::release() {
    if (releasing() || stored() == 0) {
        DEBUG_LOG("drain release refused: %s",
                  releasing() ? "a release runs" : "the store is empty");
        return false;
    }
    released = false;
    round = 0;
    const uint32_t speedDegS = servo.configured().speedDegS;
    servo.moveTo(ServoDriver::Position::END, speedDegS);
    wait(nowUs(), speedDegS);
    return true;
}

void Drain::wait(uint32_t now, uint32_t speedDegS) {
    phase = Phase::WAITING;
    sinceUs = now;
    // A slow servo needs longer than the wait to get there.
    const uint32_t travelMs = servo.travelMs(speedDegS);
    spanUs = (travelMs > settings.waitMs ? travelMs : settings.waitMs) * US_PER_MS;
}

void Drain::turn(uint32_t now) {
    // The front ball blocks the slot for the ball behind it, so the turns let no second ball out.
    const bool back = leg % 2 == 0;
    servo.moveTo(back ? ServoDriver::Position::START : ServoDriver::Position::END,
                 settings.turnSpeedDegS);
    ++leg;
    if (leg == 2 * settings.turns) {
        wait(now, settings.turnSpeedDegS);
        return;
    }
    sinceUs = now;
    // The pause stands at the end position, where a ball the turn has set rolling gets away.
    const uint32_t delayMs = back ? 0 : settings.turnDelayMs;
    spanUs = (servo.travelMs(settings.turnSpeedDegS) + delayMs) * US_PER_MS;
}

void Drain::close(uint32_t time) {
    const uint32_t speedDegS = servo.configured().speedDegS;
    servo.moveTo(ServoDriver::Position::START, speedDegS);
    phase = Phase::CLOSING;
    sinceUs = time;
    spanUs = servo.travelMs(speedDegS) * US_PER_MS;
}

void Drain::complete(uint32_t time) {
    if (counted > 0) {
        --counted;
    }
    assumed = assumed < counted ? assumed : counted;
    ++loose;
    released = true;
    close(time);
    events[0] = {time, EventType::BALL_RELEASED, 0, counted};
}
