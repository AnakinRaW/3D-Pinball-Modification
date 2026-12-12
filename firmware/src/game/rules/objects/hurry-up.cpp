#include "hurry-up.h"
#include "core/clock.h"
#include "game/rules/engine/saturating.h"

namespace {

constexpr uint32_t US_PER_MS = 1000;
constexpr uint8_t STEP = 0;   // the timer's tag

}   // namespace

HurryUp::HurryUp(RuleContext& context, uint16_t slot, int64_t from, int64_t to, uint32_t overMs,
                 EventId done)
    : Rule(context), slot(slot), from(from), to(to),
      steps(static_cast<uint16_t>(
          overMs < STEP_MS ? 1 : (overMs > SPAN_MAX_MS ? SPAN_MAX_MS : overMs) / STEP_MS)),
      done(done) {}

void HurryUp::start() {
    start(from);
}

void HurryUp::start(int64_t value) {
    State& s = states[player()];
    s.active = true;
    s.from = value;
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
    const int64_t fall = saturatingSubtract(s.from, to);
    const int64_t fallen = fall / steps * s.step + fall % steps * s.step / steps;
    rules.variables.set(slot, saturatingSubtract(s.from, fallen));
    if (s.step >= steps) {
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
