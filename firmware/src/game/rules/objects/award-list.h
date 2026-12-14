// An award list of a game file's rules, which hands out awards one at a time, such as Extra Ball,
// 2x Scoring and Light Lock behind the scoop. It hands them out in their order, shuffled or drawn
// by weight. A shuffled list gives no award twice before it has given every one. After the last
// award it starts over and shuffles again. A weighted list draws each award by its weight, as a
// mystery award does, and never gives the same award twice in a row. An award with a condition
// goes out only while its condition holds. A list or a shuffled round passes over it and keeps it
// for the next award, and a draw leaves it out.
//
// Design: docs/firmware/game-files.md, Award lists.
#pragma once
#include "game/rules/engine/rule.h"

class AwardList : public Rule {
public:
    /// The most awards of a list.
    static constexpr uint8_t AWARDS_MAX = 16;   // a decision: a mystery award's list
    /// The number next() gives where no award's condition holds.
    static constexpr uint8_t NONE = AWARDS_MAX;

    /// The order the awards go out in.
    enum class Order : uint8_t {
        LISTED,     // in the order of the list
        SHUFFLED,   // in an order drawn for each round
        WEIGHTED,   // each award drawn by its weight
    };

    /// Creates a list that starts at its first award for every player.
    ///
    /// @param count    The awards, from 1 to AWARDS_MAX, named by their numbers from 0.
    /// @param order    SHUFFLED and WEIGHTED draw from the variables' generator.
    /// @param given    awards.<name>.given, carrying the number of the award given.
    /// @param weights  An award's share of the draws of a WEIGHTED list, one for each award. The
    ///                 list copies them. An award of weight 0 never goes out. Weights that are all
    ///                 0, or none, give every award the weight 1.
    /// @param when     An award's condition, one for each award, EventMatch::ALWAYS for none.
    ///                 nullptr gives no award a condition. The list copies them.
    AwardList(RuleContext& context, uint8_t count, Order order, EventId given,
              const uint8_t* weights = nullptr, const uint16_t* when = nullptr);

    /// Hands out the next award of the player up whose condition holds, and raises its event.
    ///
    /// @return  The award's number, counted from 0, NONE where no award's condition holds,
    ///          which raises nothing.
    uint8_t next();

    /// Passes over the award next() would hand out, as next() does, but gives nothing and raises
    /// nothing.
    void skip();

    /// Gets the award next() hands out next, such as for a slide that shows it.
    ///
    /// @return  0 for a drawn list before its first reset, which draws its order. A list whose
    ///          awards' conditions all fail gives the award next in its order.
    uint8_t upcoming() const;

protected:
    void resetPlayer(uint8_t p) override;

private:
    /// Moves past the next award whose condition holds, and raises its event where @p give.
    ///
    /// @return  The award's number, NONE where no award's condition holds.
    uint8_t pass(bool give);

    struct State {
        uint8_t order[AWARDS_MAX] = {};   // the awards in the order they go out
        uint8_t position = 0;             // the next award's place in the order
        bool ready = false;               // the order is set
    };

    /// Sets the order of a new round, which does not open with the award that closed the last.
    void deal(State& s);

    /// Draws a weighted list's next award into the first place of its order.
    ///
    /// @param last  The award given last, which the draw passes over while another can go out.
    /// @param open  True leaves out the awards whose condition fails.
    void draw(State& s, uint8_t last, bool open = false);

    /// Gets the place in the order, from the next award on, of the first award whose condition
    /// holds, NONE for none.
    uint8_t firstOpen(const State& s) const;

    /// Gets whether an award's condition holds.
    bool opens(uint8_t award) const { return conditionHolds(when[award]); }

    const uint8_t awards;
    const Order order;
    const EventId given;
    uint8_t weights[AWARDS_MAX] = {};
    uint16_t when[AWARDS_MAX] = {};
    State states[PLAYERS];
};
