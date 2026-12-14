#include "counter.h"

Counter::Counter(RuleContext& context, const EventMatch* counts, uint8_t count, int32_t target,
                 bool repeat, Events events)
    : Rule(context), countCount(count < EVENTS_MAX ? count : EVENTS_MAX),
      target(target < 1 ? 1 : target), repeat(repeat), events(events) {
    for (uint8_t i = 0; i < countCount; ++i) {
        this->counts[i] = counts[i];
    }
}

void Counter::hears(EventMask& into) const {
    for (uint8_t i = 0; i < countCount; ++i) {
        into.add(counts[i].id);
    }
}

void Counter::event(const RuleEvent& e) {
    for (uint8_t i = 0; i < countCount; ++i) {
        if (takes(this->counts[i], e)) {
            count(uint8_t(i + 1));
            return;
        }
    }
}

void Counter::advance() {
    count(0);
}

void Counter::count(uint8_t source) {
    State& s = states[player()];
    if (s.stopped) {
        return;
    }
    ++s.count;
    rules.scheduler.raise(events.counted, s.count, source);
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
