// A choice of a game file's rules, a row of options the player picks one of by touch, such as the
// next mission. It opens when its mode starts and closes with the first pick. Once its time has run
// out, it picks its default option. Each pick raises an event with the option's number.
//
// Design: docs/firmware/game-files.md, Screen.
#pragma once
#include "game/rules/engine/rule.h"

class Choice : public Rule {
public:
    /// The most options of a choice.
    static constexpr uint8_t OPTIONS_MAX = 6;   // a decision: a row across the screen's width
    /// The longest time a choice waits, as a timer's longest time.
    static constexpr uint32_t TIME_MAX_MS = 30UL * 60 * 1000;

    /// Creates a choice that is closed for every player.
    ///
    /// @param options        Its options, from 1 to OPTIONS_MAX.
    /// @param defaultOption  The option its time picks, counted from 0, below @p options.
    /// @param timeMs         The time it waits for a pick, up to TIME_MAX_MS. 0 waits as long as
    ///                       its mode runs.
    /// @param picked         The event a pick raises, choice.<name>.picked.
    Choice(RuleContext& context, uint8_t options, uint8_t defaultOption, uint32_t timeMs,
           EventId picked);

    /// Opens the choice of the player up and starts its time, as its mode starts.
    void open();

    /// Picks an option of the open choice of the player up, which closes it.
    ///
    /// @param option  Counted from 0, below the options.
    /// @return        False where the choice is closed or the option is past its options.
    bool pick(uint8_t option);

    /// Gets whether the choice of the player up waits for a pick.
    bool waiting() const { return states[player()].open; }

    void fired(uint8_t tag, uint32_t time) override;
    void leave() override;
    void enter() override;

protected:
    void resetPlayer(uint8_t p) override;

private:
    struct State {
        bool open = false;
        uint32_t leftUs = 0;   // the time left while the player is not up
    };

    const uint8_t options;
    const uint8_t defaultOption;
    const uint32_t timeUs;
    const EventId picked;
    State states[PLAYERS];
    uint32_t endUs = 0;   // when the time of the player up runs out
};
