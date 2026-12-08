// A shot of a game file's rules: a place on the playfield the player aims at, such as a lane or
// the scoop. A shot is off or lit in a color, separately for each player. It remembers which
// mode's layer lit it. Every hit raises an event. A hit on a lit shot raises a second one and puts
// the shot out, unless the shot stays lit. Watchers, such as its group and its lamp, learn
// every change of the state the player up sees.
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

    /// The events the shot raises.
    struct Events {
        EventId hit = NO_EVENT;         // shot.<name>.hit
        EventId collected = NO_EVENT;   // shot.<name>.collected, a hit while lit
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

    /// Lights the shot of the player up in a color, for a mode's layer.
    ///
    /// @param color  The color's number, DEFAULT_COLOR for the lamp's.
    /// @param key    The key of the mode's layer.
    void light(uint8_t color, uint8_t key);

    /// Puts the shot of the player up out.
    void unlight();

    /// Puts the shot of the player up out where the mode of a layer lit it, as when the mode ends.
    void release(uint8_t key);

    /// Gets whether the shot of the player up is lit.
    bool lit() const { return states[player()].lit; }

    /// Gets the color the shot of the player up is lit in.
    uint8_t color() const { return states[player()].color; }

    /// Gets the key of the layer whose mode lit the shot of the player up.
    uint8_t key() const { return states[player()].key; }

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
        bool lit = false;
        uint8_t color = DEFAULT_COLOR;
        uint8_t key = 0;
        bool hitOnce = false;
        uint32_t hitUs = 0;   // the time of the last hit
    };

    /// Tells every watcher of a change.
    void tell();

    const EventMatch hit;
    const bool stay;
    const Events events;
    State states[PLAYERS];
    ShotWatcher* watchers[WATCHERS_MAX] = {};
    uint8_t watcherCount = 0;
};
