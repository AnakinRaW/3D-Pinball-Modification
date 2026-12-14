#include "accrual.h"

Accrual::Accrual(RuleContext& context, const EventMatch* steps, uint8_t count, bool repeat,
                 Events events)
    : Rule(context), stepCount(count < STEPS_MAX ? count : STEPS_MAX), repeat(repeat),
      events(events) {
    for (uint8_t i = 0; i < stepCount; ++i) {
        this->steps[i] = steps[i];
    }
}

void Accrual::hears(EventMask& into) const {
    for (uint8_t i = 0; i < stepCount; ++i) {
        into.add(steps[i].id);
    }
}

void Accrual::event(const RuleEvent& e) {
    uint16_t added = 0;
    for (uint8_t i = 0; i < stepCount; ++i) {
        if (takes(steps[i], e)) {
            added = static_cast<uint16_t>(added | (1U << i));
        }
    }
    add(added);
}

void Accrual::collect(uint8_t step) {
    const State& s = states[player()];
    uint8_t at = step;
    if (at >= stepCount) {
        at = 0;
        while (at < stepCount && (s.seen & (1U << at)) != 0) {
            ++at;
        }
    }
    if (at < stepCount) {
        add(static_cast<uint16_t>(1U << at));
    }
}

void Accrual::add(uint16_t added) {
    State& s = states[player()];
    added = static_cast<uint16_t>(added & ~unsigned(s.seen));
    if (s.stopped || stepCount == 0 || added == 0) {
        return;
    }
    s.seen = static_cast<uint16_t>(s.seen | added);
    rules.scheduler.raise(events.advanced, collected());
    const auto all = static_cast<uint16_t>((1UL << stepCount) - 1);
    if (s.seen == all) {
        s.seen = 0;
        s.stopped = !repeat;
        rules.scheduler.raise(events.done, stepCount);
    }
}

uint8_t Accrual::collected() const {
    uint8_t n = 0;
    for (uint16_t bits = states[player()].seen; bits != 0; bits = uint16_t(bits & (bits - 1U))) {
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
