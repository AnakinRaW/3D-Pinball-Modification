// The base of the classes that carry a game file's rules, such as a timer, a counter or a shot.
// A rule takes events and the time, raises events through the scheduler and keeps a state for
// each player. Only the state of the player up changes. Its timers stand still while another
// player is up.
//
// Design: docs/firmware/game-files.md, Modes.
#pragma once
#include "game/rules/engine/rule-event.h"
#include "game/rules/engine/scheduler.h"
#include "game/rules/engine/variable-store.h"
#include <stdint.h>

/// What every rule of a game reaches: the scheduler and the variables with the player up.
struct RuleContext {
    Scheduler& scheduler;
    VariableStore& variables;
};

class Rule : public TimerClient {
public:
    /// The most players a rule keeps a state for.
    static constexpr uint8_t PLAYERS = VariableStore::PLAYERS;

    explicit Rule(RuleContext& context) : rules(context) {}
    Rule(const Rule&) = delete;
    Rule& operator=(const Rule&) = delete;

    /// Takes an event of the game, which a rule that waits for no event leaves alone.
    virtual void event(const RuleEvent& e) { (void)e; }

    /// Takes one of the rule's timers. A rule without timers starts none.
    void fired(uint8_t tag, uint32_t time) override {
        (void)tag;
        (void)time;
    }

    /// Stops the timers of the player up, before another player comes up.
    ///
    /// @note  The game calls it on every rule, then sets the new player, then calls enter().
    virtual void leave() {}

    /// Runs on the timers of the player who has come up.
    virtual void enter() {}

    /// Returns the state of the player up to its start, as when its mode starts.
    void reset() { resetPlayer(player()); }

    /// Returns the state of every player to its start, as when a game starts.
    void resetAll() {
        for (uint8_t p = 0; p < PLAYERS; ++p) {
            resetPlayer(p);
        }
    }

protected:
    ~Rule() = default;

    /// Returns a player's state to its start and stops the timers it holds.
    ///
    /// @param p  Counted from 0, below PLAYERS.
    virtual void resetPlayer(uint8_t p) = 0;

    /// Gets the player up, counted from 0.
    uint8_t player() const { return rules.variables.player(); }

    /// Gets the time of the event or the timer in hand.
    uint32_t now() const { return rules.scheduler.time(); }

    RuleContext& rules;
};
