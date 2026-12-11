#include "choice.h"
#include "core/clock.h"

namespace {

constexpr uint32_t US_PER_MS = 1000;
constexpr uint8_t TIME = 0;   // the timer's tag

}   // namespace

Choice::Choice(RuleContext& context, uint8_t options, uint8_t defaultOption, uint32_t timeMs,
               EventId picked)
    : Rule(context), options(options < OPTIONS_MAX ? options : OPTIONS_MAX),
      defaultOption(defaultOption),
      timeUs((timeMs < TIME_MAX_MS ? timeMs : TIME_MAX_MS) * US_PER_MS), picked(picked) {}

void Choice::open() {
    State& s = states[player()];
    s.open = options > 0;
    rules.scheduler.cancelAll(*this);
    if (s.open && timeUs > 0) {
        endUs = now() + timeUs;
        rules.scheduler.start(*this, TIME, endUs);
    }
}

bool Choice::pick(uint8_t option) {
    State& s = states[player()];
    if (!s.open || option >= options) {
        return false;
    }
    s.open = false;
    rules.scheduler.cancelAll(*this);
    rules.scheduler.raise(picked, option, option);
    return true;
}

void Choice::fired(uint8_t, uint32_t) {
    pick(defaultOption);
}

void Choice::leave() {
    State& s = states[player()];
    if (s.open && timeUs > 0) {
        s.leftUs = before(now(), endUs) ? endUs - now() : 0;
        rules.scheduler.cancelAll(*this);
    }
}

void Choice::enter() {
    const State& s = states[player()];
    if (s.open && timeUs > 0) {
        endUs = now() + s.leftUs;
        rules.scheduler.start(*this, TIME, endUs);
    }
}

void Choice::resetPlayer(uint8_t p) {
    states[p] = State{};
    if (p == player()) {
        rules.scheduler.cancelAll(*this);
    }
}
