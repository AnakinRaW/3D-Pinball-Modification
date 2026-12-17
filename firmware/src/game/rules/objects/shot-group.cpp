#include "shot-group.h"
#include "core/clock.h"

namespace {

constexpr uint32_t US_PER_MS = 1000;
constexpr uint8_t ROVE = 0;   // the timer's tag

}   // namespace

ShotGroup::ShotGroup(RuleContext& context, Shot* const* shots, uint8_t count, Events events)
    : Rule(context), shotCount(count < SHOTS_MAX ? count : SHOTS_MAX), events(events) {
    for (uint8_t i = 0; i < shotCount; ++i) {
        this->shots[i] = shots[i];
        shots[i]->watch(*this);
    }
}

void ShotGroup::lightAll(uint8_t color, uint8_t key, uint8_t priority, uint8_t style,
                         uint16_t periodMs) {
    quiet = true;
    for (uint8_t i = 0; i < shotCount; ++i) {
        shots[i]->light(color, key, priority, style, periodMs);
    }
    quiet = false;
    check();
}

void ShotGroup::unlightAll() {
    quiet = true;
    for (uint8_t i = 0; i < shotCount; ++i) {
        shots[i]->unlight();
    }
    quiet = false;
    check();
}

void ShotGroup::releaseAll(uint8_t key) {
    quiet = true;
    for (uint8_t i = 0; i < shotCount; ++i) {
        shots[i]->release(key);
    }
    quiet = false;
    check();
}

void ShotGroup::rove() {
    if (shotCount < 2) {
        return;
    }
    Shot::Marks looks[SHOTS_MAX];
    for (uint8_t i = 0; i < shotCount; ++i) {
        looks[i] = shots[i]->marks();
    }
    quiet = true;
    for (uint8_t i = 0; i < shotCount; ++i) {
        shots[i]->take(looks[(i + shotCount - 1) % shotCount]);
    }
    quiet = false;
    check();
}

void ShotGroup::rove(uint8_t key) {
    if (shotCount < 2) {
        return;
    }
    // The layer's mark on each shot, where it has one.
    Shot::Mark moved[SHOTS_MAX] = {};
    bool has[SHOTS_MAX] = {};
    for (uint8_t i = 0; i < shotCount; ++i) {
        const Shot::Marks& m = shots[i]->marks();
        for (uint8_t k = 0; k < m.count; ++k) {
            if (m.marks[k].key == key) {
                moved[i] = m.marks[k];
                has[i] = true;
            }
        }
    }
    quiet = true;
    for (uint8_t i = 0; i < shotCount; ++i) {
        shots[i]->release(key);
    }
    for (uint8_t i = 0; i < shotCount; ++i) {
        if (has[i]) {
            shots[(i + 1) % shotCount]->light(moved[i].color, key, moved[i].priority);
        }
    }
    quiet = false;
    check();
}

void ShotGroup::lightRandom(uint8_t color, uint8_t key, uint8_t priority, uint8_t style,
                            uint16_t periodMs) {
    const uint8_t out = static_cast<uint8_t>(shotCount - litCount(key));
    if (out == 0) {
        return;
    }
    auto pick = static_cast<int32_t>(rules.variables.random(0, out - 1));
    for (uint8_t i = 0; i < shotCount; ++i) {
        if (!shots[i]->litBy(key) && pick-- == 0) {
            shots[i]->light(color, key, priority, style, periodMs);
            return;
        }
    }
}

void ShotGroup::roveEvery(uint32_t ms, uint8_t key) {
    State& s = states[player()];
    s.roveKey = key;
    rules.scheduler.cancelAll(*this);
    if (ms == 0) {
        s.roveUs = 0;
        return;
    }
    s.roveUs = (ms < ROVE_MIN_MS ? ROVE_MIN_MS : (ms > ROVE_MAX_MS ? ROVE_MAX_MS : ms)) * US_PER_MS;
    nextUs = now() + s.roveUs;
    rules.scheduler.start(*this, ROVE, nextUs);
}

uint8_t ShotGroup::litCount() const {
    uint8_t n = 0;
    for (uint8_t i = 0; i < shotCount; ++i) {
        n = static_cast<uint8_t>(n + (shots[i]->lit() ? 1 : 0));
    }
    return n;
}

uint8_t ShotGroup::litCount(uint8_t key) const {
    uint8_t n = 0;
    for (uint8_t i = 0; i < shotCount; ++i) {
        n = static_cast<uint8_t>(n + (shots[i]->litBy(key) ? 1 : 0));
    }
    return n;
}

void ShotGroup::count(LayerLit (&layers)[LAYERS_MAX]) const {
    for (LayerLit& l : layers) {
        l = LayerLit{};
    }
    for (uint8_t i = 0; i < shotCount; ++i) {
        const Shot::Marks& m = shots[i]->marks();
        for (uint8_t k = 0; k < m.count; ++k) {
            const uint8_t key = m.marks[k].key;
            uint8_t at = 0;
            while (at < LAYERS_MAX && layers[at].key != key && layers[at].key != NO_LAYER) {
                ++at;
            }
            // A layer past LAYERS_MAX goes uncounted, so it raises neither end.
            if (at < LAYERS_MAX) {
                layers[at].key = key;
                ++layers[at].lit;
            }
        }
    }
}

void ShotGroup::changed(const Shot&) {
    if (!quiet) {
        check();
    }
}

void ShotGroup::hears(EventMask& into) const {
    for (uint8_t i = 0; i < shotCount; ++i) {
        into.add(shots[i]->raises().hit);
        into.add(shots[i]->raises().collected);
    }
}

void ShotGroup::event(const RuleEvent& e) {
    for (uint8_t i = 0; i < shotCount; ++i) {
        const Shot::Events& shot = shots[i]->raises();
        if (e.id == shot.hit && shot.hit != NO_EVENT) {
            rules.scheduler.raise(events.hit, e.value, i);
        } else if (e.id == shot.collected && shot.collected != NO_EVENT) {
            rules.scheduler.raise(events.collected, e.value, i, e.layer);
        }
    }
}

void ShotGroup::fired(uint8_t, uint32_t time) {
    rove(states[player()].roveKey);
    nextUs = time + states[player()].roveUs;
    rules.scheduler.start(*this, ROVE, nextUs);
}

void ShotGroup::leave() {
    State& s = states[player()];
    if (s.roveUs > 0) {
        s.nextInUs = before(now(), nextUs) ? nextUs - now() : 0;
        rules.scheduler.cancelAll(*this);
    }
}

void ShotGroup::enter() {
    State& s = states[player()];
    seenPlayer = player();
    count(s.layers);
    if (s.roveUs > 0) {
        nextUs = now() + s.nextInUs;
        rules.scheduler.start(*this, ROVE, nextUs);
    }
}

void ShotGroup::resetPlayer(uint8_t p) {
    states[p] = State{};
    if (p == player()) {
        // A new game starts with the player in hand, so the next check counts that player's
        // changes whoever played last.
        seenPlayer = p;
        rules.scheduler.cancelAll(*this);
        count(states[p].layers);
    }
}

void ShotGroup::check() {
    State& s = states[player()];
    LayerLit now[LAYERS_MAX];
    count(now);
    // A shot tells of a new player's state before the group's enter() may run. That state is no
    // change the player made, so it raises nothing.
    if (player() != seenPlayer) {
        seenPlayer = player();
        for (uint8_t i = 0; i < LAYERS_MAX; ++i) {
            s.layers[i] = now[i];
        }
        return;
    }
    // A layer that reached every shot completes the group for that layer.
    for (const LayerLit& l : now) {
        if (l.key == NO_LAYER || l.lit != shotCount) {
            continue;
        }
        uint8_t was = 0;
        for (const LayerLit& before : s.layers) {
            was = before.key == l.key ? before.lit : was;
        }
        if (was != shotCount) {
            rules.scheduler.raise(events.complete, 0, 0, l.key);
        }
    }
    // A layer that had lights and has none left cleared the group for that layer.
    for (const LayerLit& before : s.layers) {
        if (before.key == NO_LAYER || before.lit == 0) {
            continue;
        }
        bool left = false;
        for (const LayerLit& l : now) {
            left = left || l.key == before.key;
        }
        if (!left) {
            rules.scheduler.raise(events.cleared, 0, 0, before.key);
        }
    }
    for (uint8_t i = 0; i < LAYERS_MAX; ++i) {
        s.layers[i] = now[i];
    }
}
