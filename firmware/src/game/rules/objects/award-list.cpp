#include "award-list.h"

AwardList::AwardList(RuleContext& context, uint8_t count, bool shuffled, EventId given)
    : Rule(context), awards(count == 0 ? 1 : (count > AWARDS_MAX ? AWARDS_MAX : count)),
      shuffled(shuffled), given(given) {}

uint8_t AwardList::next() {
    State& s = states[player()];
    if (!s.ready) {
        deal(s);
    }
    const uint8_t award = s.order[s.position];
    ++s.position;
    if (s.position >= awards) {
        deal(s);
    }
    rules.scheduler.raise(given, award);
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
    // The constructor holds the count between 1 and AWARDS_MAX. The bound stands here again so
    // the static analysis sees every index inside the array.
    const uint8_t n = awards < AWARDS_MAX ? awards : AWARDS_MAX;
    const bool again = s.ready;
    const uint8_t last = again && n > 0 ? s.order[n - 1] : 0;
    for (uint8_t i = 0; i < n; ++i) {
        s.order[i] = i;
    }
    if (shuffled) {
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
