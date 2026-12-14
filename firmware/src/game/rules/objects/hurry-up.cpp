#include "hurry-up.h"
#include "core/clock.h"
#include "game/rules/engine/saturating.h"

namespace {

constexpr uint32_t US_PER_MS = 1000;
constexpr uint8_t STEP = 0;   // the timer's tag

}   // namespace

HurryUp::HurryUp(RuleContext& context, uint16_t slot, int64_t from, int64_t to, uint32_t overMs,
                 EventId done)
    : Rule(context), slot(slot), from(from), to(to), overMs(overMs), done(done) {}

uint16_t HurryUp::stepsOver(uint32_t spanMs) {
    return static_cast<uint16_t>(
        spanMs < STEP_MS ? 1 : (spanMs > SPAN_MAX_MS ? SPAN_MAX_MS : spanMs) / STEP_MS);
}

void HurryUp::start() {
    start(from, to, overMs);
}

void HurryUp::start(int64_t value) {
    start(value, to, overMs);
}

void HurryUp::start(int64_t value, int64_t end, uint32_t spanMs) {
    State& s = states[player()];
    s.active = true;
    s.from = value;
    s.to = end;
    s.steps = stepsOver(spanMs);
    s.step = 0;
    rules.variables.set(slot, value);
    nextUs = now() + STEP_MS * US_PER_MS;
    rules.scheduler.start(*this, STEP, nextUs);
}

void HurryUp::stop() {
    states[player()].active = false;
    rules.scheduler.cancelAll(*this);
}

bool HurryUp::running() const {
    return states[player()].active;
}

void HurryUp::fired(uint8_t, uint32_t time) {
    State& s = states[player()];
    ++s.step;
    // Each step lands on the line from the start to the end value, so rounding never adds up and
    // the last step lands on the end value. The fall splits into whole steps and a rest, so the
    // product with the steps taken stays inside 64 bits for every pair of values.
    const int64_t fall = saturatingSubtract(s.from, s.to);
    const int64_t fallen = fall / s.steps * s.step + fall % s.steps * s.step / s.steps;
    rules.variables.set(slot, saturatingSubtract(s.from, fallen));
    if (s.step >= s.steps) {
        s.active = false;
        rules.scheduler.raise(done);
        return;
    }
    nextUs = time + STEP_MS * US_PER_MS;
    rules.scheduler.start(*this, STEP, nextUs);
}

void HurryUp::leave() {
    State& s = states[player()];
    if (s.active) {
        s.nextInUs = before(now(), nextUs) ? nextUs - now() : 0;
        rules.scheduler.cancelAll(*this);
    }
}

void HurryUp::enter() {
    const State& s = states[player()];
    if (s.active) {
        nextUs = now() + s.nextInUs;
        rules.scheduler.start(*this, STEP, nextUs);
    }
}

void HurryUp::resetPlayer(uint8_t p) {
    states[p] = State{};
    if (p == player()) {
        rules.scheduler.cancelAll(*this);
    }
}
