#include "game-timer.h"
#include "core/clock.h"

namespace {

constexpr uint32_t US_PER_MS = 1000;

/// Gets the span from @p now to @p due, 0 where @p due has passed.
uint32_t spanTo(uint32_t due, uint32_t now) {
    return before(now, due) ? due - now : 0;
}

}   // namespace

GameTimer::GameTimer(RuleContext& context, uint32_t durationMs, uint32_t tickMs, Events events)
    : Rule(context), durationUs((durationMs < SPAN_MAX_MS ? durationMs : SPAN_MAX_MS) * US_PER_MS),
      tickUs(tickMs == 0 ? 0 : (tickMs > TICK_MIN_MS ? tickMs : TICK_MIN_MS) * US_PER_MS),
      events(events) {}

void GameTimer::start() {
    start(durationUs / US_PER_MS);
}

void GameTimer::start(uint32_t ms) {
    State& s = states[player()];
    if (s.active) {
        return;
    }
    s.active = true;
    s.held = false;
    s.leftUs = (ms < SPAN_MAX_MS ? ms : SPAN_MAX_MS) * US_PER_MS;
    s.tickInUs = tickUs;
    schedule();
}

void GameTimer::restart() {
    stop();
    start();
}

void GameTimer::restart(uint32_t ms) {
    stop();
    start(ms);
}

void GameTimer::stop() {
    states[player()].active = false;
    rules.scheduler.cancelAll(*this);
}

void GameTimer::pause() {
    State& s = states[player()];
    if (s.active && !s.held) {
        freeze();
        s.held = true;
    }
}

void GameTimer::resume() {
    State& s = states[player()];
    if (s.active && s.held) {
        s.held = false;
        schedule();
    }
}

void GameTimer::add(int32_t ms) {
    State& s = states[player()];
    if (!s.active) {
        return;
    }
    const bool wasScheduled = scheduled();
    if (wasScheduled) {
        freeze();
    }
    const int64_t left = int64_t(s.leftUs) + int64_t(ms) * US_PER_MS;
    const int64_t most = int64_t(SPAN_MAX_MS) * US_PER_MS;
    s.leftUs = static_cast<uint32_t>(left < 0 ? 0 : (left > most ? most : left));
    if (s.leftUs == 0 && !s.held) {
        s.active = false;
        rules.scheduler.raise(events.done);
        return;
    }
    if (wasScheduled) {
        schedule();
    }
}

uint32_t GameTimer::remainingMs() const {
    const State& s = states[player()];
    if (!s.active) {
        return 0;
    }
    const uint32_t leftUs = scheduled() ? spanTo(dueUs, now()) : s.leftUs;
    return leftUs / US_PER_MS;
}

bool GameTimer::running() const {
    return scheduled();
}

bool GameTimer::paused() const {
    const State& s = states[player()];
    return s.active && s.held;
}

void GameTimer::fired(uint8_t tag, uint32_t time) {
    State& s = states[player()];
    if (tag == DONE_TAG) {
        s.active = false;
        rules.scheduler.cancel(*this, TICK_TAG);
        rules.scheduler.raise(events.done);
        return;
    }
    rules.scheduler.raise(events.tick, static_cast<int32_t>(spanTo(dueUs, time) / US_PER_MS));
    nextTickUs = time + tickUs;
    if (before(nextTickUs, dueUs)) {
        rules.scheduler.start(*this, TICK_TAG, nextTickUs);
    }
}

void GameTimer::leave() {
    if (scheduled()) {
        freeze();
    }
}

void GameTimer::enter() {
    if (scheduled()) {
        schedule();
    }
}

void GameTimer::resetPlayer(uint8_t p) {
    states[p] = State{};
    if (p == player()) {
        rules.scheduler.cancelAll(*this);
    }
}

bool GameTimer::scheduled() const {
    const State& s = states[player()];
    return s.active && !s.held;
}

void GameTimer::schedule() {
    const State& s = states[player()];
    dueUs = now() + s.leftUs;
    rules.scheduler.start(*this, DONE_TAG, dueUs);
    // Without a tick before the end, the next tick stands at the end, so freeze() keeps none.
    nextTickUs = dueUs;
    if (tickUs > 0 && s.tickInUs < s.leftUs) {
        nextTickUs = now() + s.tickInUs;
        rules.scheduler.start(*this, TICK_TAG, nextTickUs);
    }
}

void GameTimer::freeze() {
    State& s = states[player()];
    s.leftUs = spanTo(dueUs, now());
    s.tickInUs = spanTo(nextTickUs, now());
    if (s.tickInUs == 0) {
        s.tickInUs = tickUs;
    }
    rules.scheduler.cancelAll(*this);
}
