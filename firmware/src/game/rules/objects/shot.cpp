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

void Shot::hears(EventMask& into) const {
    into.add(hit.id);
}

void Shot::event(const RuleEvent& e) {
    if (!hit.matches(e)) {
        return;
    }
    State& s = states[player()];
    s.hitOnce = true;
    s.hitUs = e.time;
    rules.scheduler.raise(events.hit);
    if (lit()) {
        const uint8_t at = topAt();
        rules.scheduler.raise(events.collected, s.marks.marks[at].color, 0, s.marks.marks[at].key);
        if (!stay && (s.marks.marks[at].style & STAY) == 0) {
            remove(at);
            tell();
        }
    }
}

void Shot::light(uint8_t color, uint8_t key, uint8_t priority, uint8_t style, uint16_t periodMs) {
    Marks& m = states[player()].marks;
    for (uint8_t i = 0; i < m.count; ++i) {
        if (m.marks[i].key == key) {
            remove(i);
            break;
        }
    }
    if (m.count >= MARKS_MAX) {
        uint8_t lowest = 0;
        for (uint8_t i = 1; i < m.count; ++i) {
            if (m.marks[i].priority < m.marks[lowest].priority) {
                lowest = i;
            }
        }
        remove(lowest);
    }
    m.marks[m.count++] = Mark{color, key, priority, style, periodMs};
    tell();
}

bool Shot::litBy(uint8_t key) const {
    const Marks& m = states[player()].marks;
    for (uint8_t i = 0; i < m.count; ++i) {
        if (m.marks[i].key == key) {
            return true;
        }
    }
    return false;
}

void Shot::unlight() {
    Marks& m = states[player()].marks;
    if (m.count > 0) {
        m.count = 0;
        tell();
    }
}

void Shot::release(uint8_t key) {
    Marks& m = states[player()].marks;
    for (uint8_t i = 0; i < m.count; ++i) {
        if (m.marks[i].key == key) {
            remove(i);
            tell();
            return;
        }
    }
}

void Shot::take(const Marks& marks) {
    states[player()].marks = marks;
    tell();
}

uint8_t Shot::topAt() const {
    const Marks& m = states[player()].marks;
    uint8_t best = 0;
    // The later of two equal priorities wins, so the scan keeps the last.
    for (uint8_t i = 1; i < m.count; ++i) {
        if (m.marks[i].priority >= m.marks[best].priority) {
            best = i;
        }
    }
    return best;
}

void Shot::remove(uint8_t at) {
    Marks& m = states[player()].marks;
    for (uint8_t i = at; i + 1 < m.count; ++i) {
        m.marks[i] = m.marks[i + 1];
    }
    m.count = uint8_t(m.count - 1);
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
    const bool shown = p == player() && states[p].marks.count > 0;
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
