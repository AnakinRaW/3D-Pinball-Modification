// An award list of a game file's rules, which hands out awards one at a time, such as Extra Ball,
// 2x Scoring and Light Lock behind the scoop. It hands them out in their order or shuffled. A
// shuffled list gives no award twice before it has given every one. After the last award it
// starts over. A shuffled list then shuffles again.
//
// Design: docs/firmware/game-files.md, Award lists.
#pragma once
#include "game/rules/engine/rule.h"

class AwardList : public Rule {
public:
    /// The most awards of a list.
    static constexpr uint8_t AWARDS_MAX = 16;   // a decision: a mystery award's list

    /// Creates a list that starts at its first award for every player.
    ///
    /// @param count     The awards, from 1 to AWARDS_MAX, named by their numbers from 0.
    /// @param shuffled  Hands the awards out in an order drawn from the variables' generator.
    /// @param given     awards.<name>.given, carrying the number of the award given.
    AwardList(RuleContext& context, uint8_t count, bool shuffled, EventId given);

    /// Hands out the next award of the player up.
    ///
    /// @return  The award's number, counted from 0.
    uint8_t next();

    /// Gets the award next() hands out next, such as for a slide that shows it.
    ///
    /// @return  0 for a shuffled list before its first reset, which deals its order.
    uint8_t upcoming() const;

protected:
    void resetPlayer(uint8_t p) override;

private:
    struct State {
        uint8_t order[AWARDS_MAX] = {};   // the awards in the order they go out
        uint8_t position = 0;             // the next award's place in the order
        bool ready = false;               // the order is set
    };

    /// Sets the order of a new round, which does not open with the award that closed the last.
    void deal(State& s);

    const uint8_t awards;
    const bool shuffled;
    const EventId given;
    State states[PLAYERS];
};
