#include "hurry-up.h"
#include "core/clock.h"

namespace {

constexpr uint32_t US_PER_MS = 1000;
constexpr uint8_t STEP = 0;   // the timer's tag

}   // namespace

HurryUp::HurryUp(RuleContext& context, uint16_t slot, int32_t from, int32_t to, uint32_t overMs,
                 EventId done)
    : Rule(context), slot(slot), from(from), to(to),
      steps(static_cast<uint16_t>(
          overMs < STEP_MS ? 1 : (overMs > SPAN_MAX_MS ? SPAN_MAX_MS : overMs) / STEP_MS)),
      done(done) {}

void HurryUp::start() {
    State& s = states[player()];
    s.active = true;
    s.step = 0;
    rules.variables.set(slot, from);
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
    // the last step lands on the end value.
    const int64_t fallen = (int64_t(from) - to) * s.step / steps;
    rules.variables.set(slot, static_cast<int32_t>(from - fallen));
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
