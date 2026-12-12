#include "counter.h"

Counter::Counter(RuleContext& context, const EventMatch* counts, uint8_t count, int32_t target,
                 bool repeat, Events events)
    : Rule(context), countCount(count < EVENTS_MAX ? count : EVENTS_MAX),
      target(target < 1 ? 1 : target), repeat(repeat), events(events) {
    for (uint8_t i = 0; i < countCount; ++i) {
        this->counts[i] = counts[i];
    }
}

void Counter::event(const RuleEvent& e) {
    State& s = states[player()];
    if (s.stopped) {
        return;
    }
    bool counts = false;
    for (uint8_t i = 0; i < countCount && !counts; ++i) {
        counts = this->counts[i].matches(e);
    }
    if (!counts) {
        return;
    }
    ++s.count;
    rules.scheduler.raise(events.counted, s.count);
    if (s.count >= target) {
        s.count = 0;
        s.stopped = !repeat;
        rules.scheduler.raise(events.done, target);
    }
}

void Counter::setTarget(int32_t value) {
    target = value < 1 ? 1 : value;
}

void Counter::resetPlayer(uint8_t p) {
    states[p] = State{};
}
