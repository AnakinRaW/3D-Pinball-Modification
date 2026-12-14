#include "sequence.h"
#include "core/clock.h"

namespace {

constexpr uint32_t US_PER_MS = 1000;
constexpr uint8_t WINDOW = 0;   // the timer's tag

}   // namespace

Sequence::Sequence(RuleContext& context, const EventMatch* steps, uint8_t count, bool ordered,
                   uint32_t windowMs, bool repeat, Events events, const EventMatch* breaks,
                   uint8_t breakCount)
    : Rule(context), stepCount(count < STEPS_MAX ? count : STEPS_MAX),
      breakCount(breaks == nullptr ? 0 : (breakCount < STEPS_MAX ? breakCount : STEPS_MAX)),
      ordered(ordered), windowUs((windowMs < WINDOW_MAX_MS ? windowMs : WINDOW_MAX_MS) * US_PER_MS),
      repeat(repeat), events(events) {
    for (uint8_t i = 0; i < stepCount; ++i) {
        this->steps[i] = steps[i];
    }
    for (uint8_t i = 0; i < this->breakCount; ++i) {
        this->breaks[i] = breaks[i];
    }
}

void Sequence::hears(EventMask& into) const {
    for (uint8_t i = 0; i < stepCount; ++i) {
        into.add(steps[i].id);
    }
    for (uint8_t i = 0; i < breakCount; ++i) {
        into.add(breaks[i].id);
    }
}

void Sequence::event(const RuleEvent& e) {
    State& s = states[player()];
    if (s.stopped || stepCount == 0) {
        return;
    }
    // The step the event took, which the events carry as their source from 1. A run in any order
    // that ends takes each step once.
    const bool collects = !ordered && events.done != NO_EVENT;
    uint8_t step = UINT8_MAX;
    if (ordered) {
        const uint8_t at = uint8_t(s.run % stepCount);
        step = takes(steps[at], e) ? at : UINT8_MAX;
    } else {
        for (uint8_t i = 0; i < stepCount && step == UINT8_MAX; ++i) {
            const bool taken = collects && (s.seen & (1U << i)) != 0;
            step = !taken && takes(steps[i], e) ? i : UINT8_MAX;
        }
    }
    if (step == UINT8_MAX) {
        for (uint8_t i = 0; i < breakCount; ++i) {
            if (s.run > 0 && takes(breaks[i], e)) {
                breakRun();
                return;
            }
        }
        return;
    }
    const uint8_t source = uint8_t(step + 1);
    if (s.run < UINT16_MAX) {
        ++s.run;
    }
    s.seen = uint8_t(s.seen | (1U << step));
    rules.scheduler.raise(events.advanced, s.run, source);
    if (events.done != NO_EVENT && s.run >= stepCount) {
        s.run = 0;
        s.seen = 0;
        s.stopped = !repeat;
        rules.scheduler.cancelAll(*this);
        rules.scheduler.raise(events.done, stepCount, source);
        return;
    }
    if (windowUs > 0) {
        endUs = now() + windowUs;
        rules.scheduler.start(*this, WINDOW, endUs);
    }
}

void Sequence::fired(uint8_t, uint32_t) {
    breakRun();
}

void Sequence::breakRun() {
    State& s = states[player()];
    const uint16_t run = s.run;
    s.run = 0;
    s.seen = 0;
    rules.scheduler.cancelAll(*this);
    rules.scheduler.raise(events.broken, run);
}

void Sequence::leave() {
    State& s = states[player()];
    if (s.run > 0 && windowUs > 0) {
        s.leftUs = before(now(), endUs) ? endUs - now() : 0;
        rules.scheduler.cancelAll(*this);
    }
}

void Sequence::enter() {
    const State& s = states[player()];
    if (s.run > 0 && windowUs > 0) {
        endUs = now() + s.leftUs;
        rules.scheduler.start(*this, WINDOW, endUs);
    }
}

void Sequence::resetPlayer(uint8_t p) {
    states[p] = State{};
    if (p == player()) {
        rules.scheduler.cancelAll(*this);
    }
}
