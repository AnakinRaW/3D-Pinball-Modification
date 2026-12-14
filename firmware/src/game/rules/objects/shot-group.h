// A group of shots of a game file's rules, such as the three top lanes. It lights or puts out
// all its shots at once, moves the lit shots on to the next, lights one at random and roves on a
// timer. For each mode's layer it raises an event once that layer lit every shot and one once
// that layer has none left lit. It raises an event for each hit and each collection of one of
// its shots, which carries the shot's place.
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
    /// The most layers whose lights the group follows at once for complete and cleared.
    static constexpr uint8_t LAYERS_MAX = 8;   // a decision: more modes than light one group

    /// The events the group raises.
    struct Events {
        // complete and cleared carry the layer whose lights reached every shot or left the last.
        EventId complete = NO_EVENT;   // group.<name>.complete, once a layer lit every shot
        EventId cleared = NO_EVENT;    // group.<name>.cleared, once a layer's last light goes out
        // hit and collected take as their source the shot's place in the group, counted from 0.
        EventId hit = NO_EVENT;   // group.<name>.hit, carrying the shot's hit value
        // group.<name>.collected, carrying the color collected and the layer it was collected for
        EventId collected = NO_EVENT;
    };

    /// Creates a group of shots and watches each.
    ///
    /// @param shots  The shots, up to SHOTS_MAX, in the order roving moves along. The group keeps
    ///               the pointers, so the shots stay in place as long as the group.
    ShotGroup(RuleContext& context, Shot* const* shots, uint8_t count, Events events);

    /// Lights every shot of the player up for a layer, as Shot::light() does.
    void lightAll(uint8_t color, uint8_t key, uint8_t priority = 0, uint8_t style = Shot::STEADY,
                  uint16_t periodMs = 0);

    /// Puts every shot of the player up out for every layer.
    void unlightAll();

    /// Puts out what the layer with @p key lit on every shot of the player up.
    void releaseAll(uint8_t key);

    /// Moves the lights of each shot of the player up to the next shot, the last to the first,
    /// every layer's together.
    void rove();

    /// Moves what the layer with @p key lit on each shot of the player up to the next shot, the
    /// last to the first. The other layers' lights stay.
    void rove(uint8_t key);

    /// Lights one of the shots of the player up that the layer with @p key has not lit, drawn
    /// from the variables' generator. Where the layer lit every shot, nothing changes.
    void lightRandom(uint8_t color, uint8_t key, uint8_t priority = 0, uint8_t style = Shot::STEADY,
                     uint16_t periodMs = 0);

    /// Roves the shots of the player up at an interval, or stops roving.
    ///
    /// @param ms   The interval, between ROVE_MIN_MS and ROVE_MAX_MS. 0 stops roving.
    /// @param key  The layer whose lights move, as rove(key) moves them.
    void roveEvery(uint32_t ms, uint8_t key);

    /// Gets the shot at a place, counted from 0.
    ///
    /// @return  nullptr for a place outside the group.
    Shot* shotAt(uint8_t place) const { return place < shotCount ? shots[place] : nullptr; }

    /// Gets how many shots of the player up are lit, by any layer.
    uint8_t litCount() const;

    /// Gets how many shots of the player up the layer with @p key lit.
    uint8_t litCount(uint8_t key) const;

    void event(const RuleEvent& e) override;
    void hears(EventMask& into) const override;
    void changed(const Shot& shot) override;
    void fired(uint8_t tag, uint32_t time) override;
    void leave() override;
    void enter() override;

protected:
    void resetPlayer(uint8_t p) override;

private:
    /// How many shots one layer lit at the last check.
    struct LayerLit {
        uint8_t key = NO_LAYER;
        uint8_t lit = 0;
    };

    struct State {
        LayerLit layers[LAYERS_MAX];   // the layers with a light on the group at the last check
        uint32_t roveUs = 0;           // the interval of roving, 0 for none
        uint8_t roveKey = 0;           // the layer whose lights roving moves
        uint32_t nextInUs = 0;         // the time to the next step while the player is not up
    };

    /// Raises the group's events where a layer's count of lit shots crossed an end.
    void check();

    /// Writes the layers with a light on the group of the player up and their counts into
    /// @p layers, without raising.
    void count(LayerLit (&layers)[LAYERS_MAX]) const;

    Shot* shots[SHOTS_MAX] = {};
    const uint8_t shotCount;
    const Events events;
    State states[PLAYERS];
    uint32_t nextUs = 0;      // the next step of roving of the player up
    bool quiet = false;       // changes many shots at once, so check() waits for the end
    uint8_t seenPlayer = 0;   // the player whose count of lit shots the last check saw
};
