#include "shot.h"
#include "core/clock.h"

namespace {

constexpr uint32_t US_PER_MS = 1000;

}   // namespace

Shot::Shot(RuleContext& context, EventMatch hit, bool stay, Events events)
    : Rule(context), hit(hit), stay(stay), events(events) {}

bool Shot::watch(ShotWatcher& watcher) {
    if (watcherCount >= WATCHERS_MAX) {
        return false;
    }
    watchers[watcherCount++] = &watcher;
    return true;
}

void Shot::event(const RuleEvent& e) {
    if (!hit.matches(e)) {
        return;
    }
    State& s = states[player()];
    s.hitOnce = true;
    s.hitUs = e.time;
    rules.scheduler.raise(events.hit);
    if (s.lit) {
        rules.scheduler.raise(events.collected, s.color);
        if (!stay) {
            unlight();
        }
    }
}

void Shot::light(uint8_t color, uint8_t key) {
    State& s = states[player()];
    s.lit = true;
    s.color = color;
    s.key = key;
    tell();
}

void Shot::unlight() {
    State& s = states[player()];
    if (s.lit) {
        s.lit = false;
        s.color = DEFAULT_COLOR;
        tell();
    }
}

void Shot::release(uint8_t key) {
    if (states[player()].key == key) {
        unlight();
    }
}

int32_t Shot::agoMs() const {
    const State& s = states[player()];
    if (!s.hitOnce || before(now(), s.hitUs)) {
        return INT32_MAX;
    }
    return static_cast<int32_t>((now() - s.hitUs) / US_PER_MS);
}

void Shot::enter() {
    tell();
}

void Shot::resetPlayer(uint8_t p) {
    const bool shown = p == player() && states[p].lit;
    states[p] = State{};
    if (shown) {
        tell();
    }
}

void Shot::tell() {
    for (uint8_t i = 0; i < watcherCount; ++i) {
        watchers[i]->changed(*this);
    }
}
