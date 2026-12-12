#include "award-list.h"

namespace {

/// The award a draw passes over when no award went out before it.
constexpr uint8_t NO_AWARD = AwardList::AWARDS_MAX;

}   // namespace

AwardList::AwardList(RuleContext& context, uint8_t count, Order order, EventId given,
                     const uint8_t* weights)
    : Rule(context), awards(count == 0 ? 1 : (count > AWARDS_MAX ? AWARDS_MAX : count)),
      order(order), given(given) {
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
    State& s = states[player()];
    if (!s.ready) {
        deal(s);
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
    rules.scheduler.raise(given, award, award);
    return award;
}

uint8_t AwardList::upcoming() const {
    const State& s = states[player()];
    return s.ready ? s.order[s.position] : 0;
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

void AwardList::draw(State& s, uint8_t last) {
    const uint8_t n = awards < AWARDS_MAX ? awards : AWARDS_MAX;
    // At most AWARDS_MAX weights of 255 each, so the total fits a draw of 32 bits.
    int32_t total = 0;
    for (uint8_t i = 0; i < n; ++i) {
        total += i == last ? 0 : weights[i];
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
        const int32_t weight = i == last ? 0 : weights[i];
        if (pick < weight) {
            s.order[0] = i;
            return;
        }
        pick -= weight;
    }
}
