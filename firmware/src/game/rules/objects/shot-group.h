// A group of shots of a game file's rules, such as the three top lanes. It lights or puts out
// all its shots at once, moves the lit shots on to the next, lights one at random and roves on a
// timer. It raises an event once every shot is lit and one once none is left lit.
//
// Design: docs/firmware/game-files.md, Shots.
#pragma once
#include "game/rules/objects/shot.h"

class ShotGroup : public Rule, public ShotWatcher {
public:
    /// The most shots of a group.
    static constexpr uint8_t SHOTS_MAX = 8;   // a decision: every shot the playfield offers
    /// The shortest interval of roving, so roving cannot crowd out every other event.
    static constexpr uint32_t ROVE_MIN_MS = 50;   // a decision: twenty steps a second
    /// The longest interval of roving, as a timer's longest time.
    static constexpr uint32_t ROVE_MAX_MS = 30UL * 60 * 1000;

    /// The events the group raises.
    struct Events {
        EventId complete = NO_EVENT;   // group.<name>.complete, once every shot is lit
        EventId cleared = NO_EVENT;    // group.<name>.cleared, once the last lit shot goes out
    };

    /// Creates a group of shots and watches each.
    ///
    /// @param shots  The shots, up to SHOTS_MAX, in the order roving moves along. The group keeps
    ///               the pointers, so the shots stay in place as long as the group.
    ShotGroup(RuleContext& context, Shot* const* shots, uint8_t count, Events events);

    /// Lights every shot of the player up for a layer, as Shot::light() does.
    void lightAll(uint8_t color, uint8_t key, uint8_t priority = 0);

    /// Puts every shot of the player up out for every layer.
    void unlightAll();

    /// Puts out what the layer with @p key lit on every shot of the player up.
    void releaseAll(uint8_t key);

    /// Moves the lights of each shot of the player up to the next shot, the last to the first,
    /// every layer's together.
    void rove();

    /// Lights one of the shots of the player up that are out, drawn from the variables'
    /// generator. Where every shot is lit, nothing changes.
    void lightRandom(uint8_t color, uint8_t key, uint8_t priority = 0);

    /// Roves the shots of the player up at an interval, or stops roving.
    ///
    /// @param ms  The interval, between ROVE_MIN_MS and ROVE_MAX_MS. 0 stops roving.
    void roveEvery(uint32_t ms);

    /// Gets how many shots of the player up are lit.
    uint8_t litCount() const;

    void changed(const Shot& shot) override;
    void fired(uint8_t tag, uint32_t time) override;
    void leave() override;
    void enter() override;

protected:
    void resetPlayer(uint8_t p) override;

private:
    struct State {
        uint8_t lit = 0;         // the lit shots at the last check
        uint32_t roveUs = 0;     // the interval of roving, 0 for none
        uint32_t nextInUs = 0;   // the time to the next step while the player is not up
    };

    /// Raises the group's events where the count of lit shots crossed an end.
    void check();

    Shot* shots[SHOTS_MAX] = {};
    const uint8_t shotCount;
    const Events events;
    State states[PLAYERS];
    uint32_t nextUs = 0;      // the next step of roving of the player up
    bool quiet = false;       // changes many shots at once, so check() waits for the end
    uint8_t seenPlayer = 0;   // the player whose count of lit shots the last check saw
};
