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

void ShotGroup::lightAll(uint8_t color, uint8_t key) {
    quiet = true;
    for (uint8_t i = 0; i < shotCount; ++i) {
        shots[i]->light(color, key);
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

void ShotGroup::rove() {
    if (shotCount < 2) {
        return;
    }
    struct Look {
        bool lit;
        uint8_t color;
        uint8_t key;
    };
    Look looks[SHOTS_MAX];
    for (uint8_t i = 0; i < shotCount; ++i) {
        looks[i] = Look{shots[i]->lit(), shots[i]->color(), shots[i]->key()};
    }
    quiet = true;
    for (uint8_t i = 0; i < shotCount; ++i) {
        const Look& from = looks[(i + shotCount - 1) % shotCount];
        if (from.lit) {
            shots[i]->light(from.color, from.key);
        } else {
            shots[i]->unlight();
        }
    }
    quiet = false;
    check();
}

void ShotGroup::lightRandom(uint8_t color, uint8_t key) {
    const uint8_t out = static_cast<uint8_t>(shotCount - litCount());
    if (out == 0) {
        return;
    }
    auto pick = static_cast<int32_t>(rules.variables.random(0, out - 1));
    for (uint8_t i = 0; i < shotCount; ++i) {
        if (!shots[i]->lit() && pick-- == 0) {
            shots[i]->light(color, key);
            return;
        }
    }
}

void ShotGroup::roveEvery(uint32_t ms) {
    State& s = states[player()];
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

void ShotGroup::changed(const Shot&) {
    if (!quiet) {
        check();
    }
}

void ShotGroup::fired(uint8_t, uint32_t time) {
    rove();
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
    s.lit = litCount();
    if (s.roveUs > 0) {
        nextUs = now() + s.nextInUs;
        rules.scheduler.start(*this, ROVE, nextUs);
    }
}

void ShotGroup::resetPlayer(uint8_t p) {
    states[p] = State{};
    if (p == player()) {
        rules.scheduler.cancelAll(*this);
        states[p].lit = litCount();
    }
}

void ShotGroup::check() {
    State& s = states[player()];
    const uint8_t lit = litCount();
    // A shot tells of a new player's state before the group's enter() may run. That state is no
    // change the player made, so it raises nothing.
    if (player() != seenPlayer) {
        seenPlayer = player();
        s.lit = lit;
        return;
    }
    if (lit == s.lit) {
        return;
    }
    const uint8_t was = s.lit;
    s.lit = lit;
    if (lit == shotCount) {
        rules.scheduler.raise(events.complete);
    } else if (lit == 0 && was > 0) {
        rules.scheduler.raise(events.cleared);
    }
}
