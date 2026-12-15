#include "award-list.h"

namespace {

/// The award a draw passes over when no award went out before it.
constexpr uint8_t NO_AWARD = AwardList::AWARDS_MAX;

}   // namespace

AwardList::AwardList(RuleContext& context, uint8_t count, Order order, EventId given,
                     const uint8_t* weights, const uint16_t* when)
    : Rule(context), awards(count == 0 ? 1 : (count > AWARDS_MAX ? AWARDS_MAX : count)),
      order(order), given(given) {
    for (uint8_t i = 0; i < AWARDS_MAX; ++i) {
        this->when[i] = when != nullptr && i < awards ? when[i] : EventMatch::ALWAYS;
    }
    bool any = false;
    for (uint8_t i = 0; i < awards && weights != nullptr; ++i) {
        this->weights[i] = weights[i];
        any = any || weights[i] > 0;
    }
    for (uint8_t i = 0; i < awards && !any; ++i) {
        this->weights[i] = 1;
    }
}

uint8_t AwardList::next() {
    return pass(true);
}

void AwardList::skip() {
    pass(false);
}

uint8_t AwardList::pass(bool give) {
    State& s = states[player()];
    if (!s.ready) {
        deal(s);
    }
    if (order == Order::WEIGHTED) {
        if (!opens(s.order[0])) {
            draw(s, NO_AWARD, true);
        }
        if (!opens(s.order[0])) {
            return NONE;
        }
    } else {
        // An award whose condition fails keeps its place for the next award. A round without an
        // award that holds ends, and the new round is searched from its start.
        uint8_t at = firstOpen(s);
        if (at == NONE && s.position > 0) {
            deal(s);
            at = firstOpen(s);
        }
        if (at == NONE) {
            return NONE;
        }
        const uint8_t found = s.order[at];
        for (uint8_t i = at; i > s.position; --i) {
            s.order[i] = s.order[i - 1];
        }
        s.order[s.position] = found;
    }
    const uint8_t award = s.order[s.position];
    if (order == Order::WEIGHTED) {
        draw(s, award);
    } else {
        ++s.position;
        if (s.position >= awards) {
            deal(s);
        }
    }
    if (give) {
        rules.scheduler.raise(given, award, award);
    }
    return award;
}

uint8_t AwardList::upcoming() const {
    const State& s = states[player()];
    if (!s.ready) {
        return 0;
    }
    const uint8_t at = order == Order::WEIGHTED ? NONE : firstOpen(s);
    // The position stays below the awards. The bound stands here again for the static analysis.
    const uint8_t place = at != NONE ? at : s.position;
    return s.order[place < AWARDS_MAX ? place : 0];
}

uint8_t AwardList::firstOpen(const State& s) const {
    const uint8_t n = awards < AWARDS_MAX ? awards : AWARDS_MAX;
    for (uint8_t i = s.position; i < n; ++i) {
        if (opens(s.order[i])) {
            return i;
        }
    }
    return NONE;
}

void AwardList::resetPlayer(uint8_t p) {
    // The reset deals the new order at once, at a moment the game's events fix, so a slide that
    // reads the upcoming award draws nothing from the generator.
    states[p] = State{};
    deal(states[p]);
}

void AwardList::deal(State& s) {
    if (order == Order::WEIGHTED) {
        draw(s, NO_AWARD);
        return;
    }
    // The constructor holds the count between 1 and AWARDS_MAX. The bound stands here again so
    // the static analysis sees every index inside the array.
    const uint8_t n = awards < AWARDS_MAX ? awards : AWARDS_MAX;
    const bool again = s.ready;
    const uint8_t last = again && n > 0 ? s.order[n - 1] : 0;
    for (uint8_t i = 0; i < n; ++i) {
        s.order[i] = i;
    }
    if (order == Order::SHUFFLED) {
        // Fisher and Yates' shuffle: each place takes one of the awards not yet placed. The
        // generator gives 0 to i, which the remainder keeps for the static analysis.
        for (uint8_t i = static_cast<uint8_t>(n - 1); i > 0 && i < n; --i) {
            const uint8_t j = static_cast<uint8_t>(rules.variables.random(0, i) % (i + 1));
            const uint8_t t = s.order[i];
            s.order[i] = s.order[j];
            s.order[j] = t;
        }
        if (again && n > 1 && s.order[0] == last) {
            s.order[0] = s.order[1];
            s.order[1] = last;
        }
    }
    s.position = 0;
    s.ready = true;
}

void AwardList::draw(State& s, uint8_t last, bool open) {
    const uint8_t n = awards < AWARDS_MAX ? awards : AWARDS_MAX;
    // The weight of each award in this draw.
    auto weight = [&](uint8_t i) -> int32_t {
        return i == last || (open && !opens(i)) ? 0 : weights[i];
    };
    // At most AWARDS_MAX weights of 255 each, so the total fits a draw of 32 bits.
    int32_t total = 0;
    for (uint8_t i = 0; i < n; ++i) {
        total += weight(i);
    }
    s.position = 0;
    s.ready = true;
    if (total == 0) {
        // Only the award given last has a weight, so it goes out again.
        s.order[0] = last < n ? last : 0;
        return;
    }
    // Each award takes a stretch of the draws as long as its weight.
    auto pick = static_cast<int32_t>(rules.variables.random(0, total - 1));
    for (uint8_t i = 0; i < n; ++i) {
        if (pick < weight(i)) {
            s.order[0] = i;
            return;
        }
        pick -= weight(i);
    }
}
