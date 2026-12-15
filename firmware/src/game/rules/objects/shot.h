// A shot of a game file's rules: a place on the playfield the player aims at, such as a lane or
// the scoop. A shot is off or lit in a color, separately for each player and for each mode's
// layer, so two modes can light one shot in two colors. The layer of the highest priority shows
// and collects. Every hit raises an event. A hit on a lit shot raises a second one for the top
// layer and puts out what that layer lit, unless the shot stays lit. Watchers, such as its group
// and its lamp, learn every change of the state the player up sees.
//
// Design: docs/firmware/game-files.md, Shots.
#pragma once
#include "game/rules/engine/rule.h"

class Shot;

/// Learns every change of a shot's state that the player up sees.
class ShotWatcher {
public:
    /// Takes a change, also the one a change of the player up brings.
    virtual void changed(const Shot& shot) = 0;

protected:
    ~ShotWatcher() = default;
};

class Shot : public Rule {
public:
    /// The most watchers of a shot: its groups and its lamp.
    static constexpr uint8_t WATCHERS_MAX = 3;
    /// The color of a shot lit in the color its lamp shows by default.
    static constexpr uint8_t DEFAULT_COLOR = 0;
    /// The most layers that light one shot at once.
    // A decision: the base, a mode qualifying, a mode running, a jackpot, a hurry-up, an extra ball
    // and two to spare.
    static constexpr uint8_t MARKS_MAX = 8;

    /// How a light shows: steady, blinking or pulsing, and whether a hit leaves it lit.
    enum Style : uint8_t {
        STEADY = 0,
        BLINK = 1,
        PULSE = 2,
        EFFECTS = 3,   // the bits of the effect
        STAY = 4,      // a hit collects the light and leaves it lit
    };

    /// What one layer lit: its color, its style, the time of one blink and the layer.
    struct Mark {
        uint8_t color = DEFAULT_COLOR;
        uint8_t key = 0;
        uint8_t priority = 0;
        uint8_t style = STEADY;
        uint16_t periodMs = 0;   // one blink or one pulse, 0 for the shot's
    };

    /// Every layer's light on the shot, in the order they were lit.
    struct Marks {
        Mark marks[MARKS_MAX];
        uint8_t count = 0;
    };

    /// The events the shot raises.
    struct Events {
        EventId hit = NO_EVENT;   // shot.<name>.hit
        // shot.<name>.collected, a hit while lit, for the layer whose light it collected
        EventId collected = NO_EVENT;
    };

    /// Creates a shot that is off for every player.
    ///
    /// @param hit   The event that hits it.
    /// @param stay  Keeps it lit after a hit, rather than putting it out.
    Shot(RuleContext& context, EventMatch hit, bool stay, Events events);

    /// Adds a watcher.
    ///
    /// @return  False once WATCHERS_MAX watch.
    bool watch(ShotWatcher& watcher);

    void event(const RuleEvent& e) override;
    void hears(EventMask& into) const override;

    /// Lights the shot of the player up in a color, for a mode's layer.
    ///
    /// A layer that lit the shot before takes the new color. Past MARKS_MAX layers, the light of
    /// the lowest priority goes out.
    ///
    /// @param color     The color's number, DEFAULT_COLOR for the lamp's.
    /// @param key       The key of the mode's layer.
    /// @param priority  The layer's priority. Of equal priorities, the layer lit last shows.
    /// @param style     An effect of Style, with STAY where a hit leaves the light lit.
    /// @param periodMs  The time of one blink or one pulse, 0 for the shot's.
    void light(uint8_t color, uint8_t key, uint8_t priority = 0, uint8_t style = STEADY,
               uint16_t periodMs = 0);

    /// Puts the shot of the player up out for every layer.
    void unlight();

    /// Puts out what the layer with @p key lit on the shot of the player up, as the mode's unlight
    /// and its end do.
    void release(uint8_t key);

    /// Gets whether any layer lit the shot of the player up.
    bool lit() const { return states[player()].marks.count > 0; }

    /// Gets whether the layer with @p key lit the shot of the player up.
    bool litBy(uint8_t key) const;

    /// Gets the color the top layer lit the shot of the player up in.
    uint8_t color() const { return lit() ? top().color : DEFAULT_COLOR; }

    /// Gets the key of the top layer that lit the shot of the player up.
    uint8_t key() const { return lit() ? top().key : 0; }

    /// Gets every layer's light on the shot of the player up.
    const Marks& marks() const { return states[player()].marks; }

    /// Gets the events the shot raises.
    const Events& raises() const { return events; }

    /// Gives the shot of the player up the lights of @p marks, as a group's roving moves them.
    void take(const Marks& marks);

    /// Gets the milliseconds since the last hit of the player up.
    ///
    /// @return  INT32_MAX before the first hit, and past about 35 minutes, where the clock's
    ///          times stop comparing right.
    int32_t agoMs() const;

    void enter() override;

protected:
    void resetPlayer(uint8_t p) override;

private:
    struct State {
        Marks marks;
        bool hitOnce = false;
        uint32_t hitUs = 0;   // the time of the last hit
    };

    /// Gets the place of the top layer's light among the marks of the player up.
    uint8_t topAt() const;

    /// Gets the top layer's light of the player up, which lit() has to hold.
    const Mark& top() const { return states[player()].marks.marks[topAt()]; }

    /// Removes a light of the player up by its place.
    void remove(uint8_t at);

    /// Tells every watcher of a change.
    void tell();

    const EventMatch hit;
    const bool stay;
    const Events events;
    State states[PLAYERS];
    ShotWatcher* watchers[WATCHERS_MAX] = {};
    uint8_t watcherCount = 0;
};
