#include "accrual.h"

Accrual::Accrual(RuleContext& context, const EventMatch* steps, uint8_t count, bool repeat,
                 Events events)
    : Rule(context), stepCount(count < STEPS_MAX ? count : STEPS_MAX), repeat(repeat),
      events(events) {
    for (uint8_t i = 0; i < stepCount; ++i) {
        this->steps[i] = steps[i];
    }
}

void Accrual::event(const RuleEvent& e) {
    State& s = states[player()];
    if (s.stopped || stepCount == 0) {
        return;
    }
    uint8_t added = 0;
    for (uint8_t i = 0; i < stepCount; ++i) {
        if (steps[i].matches(e) && (s.seen & (1U << i)) == 0) {
            added = static_cast<uint8_t>(added | (1U << i));
        }
    }
    if (added == 0) {
        return;
    }
    s.seen = static_cast<uint8_t>(s.seen | added);
    rules.scheduler.raise(events.advanced, collected());
    const uint8_t all = static_cast<uint8_t>((1U << stepCount) - 1);
    if (s.seen == all) {
        s.seen = 0;
        s.stopped = !repeat;
        rules.scheduler.raise(events.done, stepCount);
    }
}

uint8_t Accrual::collected() const {
    uint8_t n = 0;
    for (uint8_t bits = states[player()].seen; bits != 0; bits = uint8_t(bits & (bits - 1U))) {
        ++n;
    }
    return n;
}

bool Accrual::holds(uint8_t step) const {
    return step < stepCount && (states[player()].seen & (1U << step)) != 0;
}

void Accrual::resetPlayer(uint8_t p) {
    states[p] = State{};
}
