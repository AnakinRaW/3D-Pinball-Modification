// The names a game in C++ gives its modes and the objects of its rules, the events its rules take
// and the colors its lamps take. A name stands once, as a constant:
//
//   constexpr TimerName CLOCK{"clock"};
//   game.mode(BASE).timer(CLOCK, 3000).on(CLOCK.done(), {"score += 100"});
//
// Every later use goes through the constant, so a misspelled name or event fails to compile. The
// builder writes them as the text game.yml holds, so a game in C++ passes the same check as a file.
//
// Design: docs/firmware/game-files.md.
#pragma once
#include "game/pinball-event.h"
#include <stdint.h>

/// An event the rules of a game take: a pinball event, the start of Play, or an event a mode or
/// an object of the rules raises.
class GameEvent {
public:
    /// The source of an event from any source.
    static constexpr int16_t ANY_SOURCE = -1;

    /// A pinball event from any source, such as EventType::SCREEN_TAPPED.
    constexpr GameEvent(EventType type)   // NOLINT(google-explicit-constructor)
        : GameEvent(PINBALL_EVENT_NAMES[uint16_t(type)], nullptr, nullptr) {}

    /// A pinball event from one source, such as the toggle switch's position 1.
    constexpr GameEvent(EventType type, uint8_t source)
        : GameEvent(PINBALL_EVENT_NAMES[uint16_t(type)], nullptr, nullptr, source) {}

    /// The start of Play, play.started.
    static constexpr GameEvent playStarted() { return GameEvent("play", "started", nullptr); }

    /// The end of a ball, ball.ended.
    static constexpr GameEvent ballEnded() { return GameEvent("ball", "ended", nullptr); }
    /// The first contact on the playfield after a ball came from the store.
    static constexpr GameEvent ballLaunched() { return GameEvent("ball", "launched", nullptr); }
    /// A second ball came into play.
    static constexpr GameEvent multiballStarted() {
        return GameEvent("multiball", "started", nullptr);
    }
    /// One ball is left in play after a multiball.
    static constexpr GameEvent multiballEnded() { return GameEvent("multiball", "ended", nullptr); }

    /// A player reached the goal of the game.
    static constexpr GameEvent goalReached() { return GameEvent("goal", "reached", nullptr); }

    /// An event by the name a game file gives it, such as "timer.clock.done". Only the check finds
    /// a mistake in it.
    static constexpr GameEvent named(const char* name) { return GameEvent(name, nullptr, nullptr); }

    /// Gets the event's name in up to three parts, which a dot joins: a pinball event's name
    /// alone, play and started, or the kind, the name and the event of an object.
    const char* part(uint8_t i) const { return parts[i]; }

    /// Gets the source the event has to come from, ANY_SOURCE for any.
    int16_t source() const { return from; }

    /// Gets the event taken only while a condition holds, such as "ball == 1", as game.yml writes
    /// it in braces after the event.
    constexpr GameEvent when(const char* condition) const {
        GameEvent e = *this;
        e.test = condition;
        return e;
    }

    /// Gets the condition, nullptr for an event taken always.
    const char* condition() const { return test; }

private:
    friend struct ModeName;
    friend struct TimerName;
    friend struct CounterName;
    friend struct AccrualName;
    friend struct SequenceName;
    friend struct ShotName;
    friend struct GroupName;
    friend struct AwardsName;
    friend struct HurryName;
    friend struct ComboName;
    friend struct ChoiceName;
    friend struct ButtonName;

    constexpr GameEvent(const char* kind, const char* name, const char* event,
                        int16_t source = ANY_SOURCE)
        : parts{kind, name, event}, from(source) {}

    const char* parts[3];
    int16_t from;
    const char* test = nullptr;
};

/// A mode's name.
struct ModeName {
    const char* name;

    /// The mode's completion, once its condition held.
    constexpr GameEvent completed() const { return GameEvent("mode", name, "completed"); }
    /// The mode's failure, by its stop, its time limit or the end of its ball.
    constexpr GameEvent failed() const { return GameEvent("mode", name, "failed"); }
    /// The mode's start, which its handlers already take.
    constexpr GameEvent started() const { return GameEvent("mode", name, "started"); }
    /// The mode's end, after its completion or its failure, carrying 1 for a completion.
    constexpr GameEvent ended() const { return GameEvent("mode", name, "ended"); }
};

/// A timer's name.
struct TimerName {
    const char* name;

    constexpr GameEvent done() const { return GameEvent("timer", name, "done"); }
    constexpr GameEvent tick() const { return GameEvent("timer", name, "tick"); }
};

/// A counter's name.
struct CounterName {
    const char* name;

    /// The counter counted an event, its count in event.value.
    constexpr GameEvent counted() const { return GameEvent("counter", name, "counted"); }
    /// The counter reached its target.
    constexpr GameEvent done() const { return GameEvent("counter", name, "done"); }
};

/// An accrual's name.
struct AccrualName {
    const char* name;

    /// The accrual collected an event it had not collected before.
    constexpr GameEvent advanced() const { return GameEvent("accrual", name, "advanced"); }
    /// The accrual collected every event.
    constexpr GameEvent done() const { return GameEvent("accrual", name, "done"); }
};

/// A sequence's name.
struct SequenceName {
    const char* name;

    /// The sequence followed a step.
    constexpr GameEvent advanced() const { return GameEvent("sequence", name, "advanced"); }
    /// The sequence followed its last step.
    constexpr GameEvent done() const { return GameEvent("sequence", name, "done"); }
    /// The time for the next step ran out.
    constexpr GameEvent broken() const { return GameEvent("sequence", name, "broken"); }
};

/// A shot's name.
struct ShotName {
    const char* name;

    /// The shot's event hit it, lit or not.
    constexpr GameEvent hit() const { return GameEvent("shot", name, "hit"); }
    /// The shot's event hit it while it was lit.
    constexpr GameEvent collected() const { return GameEvent("shot", name, "collected"); }
};

/// A shot group's name.
struct GroupName {
    const char* name;

    /// Every shot of the group is lit.
    constexpr GameEvent complete() const { return GameEvent("group", name, "complete"); }
    /// The group's last lit shot went out.
    constexpr GameEvent cleared() const { return GameEvent("group", name, "cleared"); }
    /// A shot of the group was hit, its place in the group the source.
    constexpr GameEvent hit() const { return GameEvent("group", name, "hit"); }
    /// A lit shot of the group was hit, its place in the group the source.
    constexpr GameEvent collected() const { return GameEvent("group", name, "collected"); }
};

/// A combo's name.
struct ComboName {
    const char* name;

    /// The combo's run grew by a shot, its length in event.value.
    constexpr GameEvent advanced() const { return GameEvent("combo", name, "advanced"); }
    /// The time for the next shot ran out, the run's length in event.value.
    constexpr GameEvent broken() const { return GameEvent("combo", name, "broken"); }
};

/// A choice's name.
struct ChoiceName {
    const char* name;

    /// The player picked an option, or its time picked the default, the option's number in
    /// event.value.
    constexpr GameEvent picked() const { return GameEvent("choice", name, "picked"); }
};

/// The name of a button on a slide of the game.
struct ButtonName {
    const char* name;

    /// The player pressed the button.
    constexpr GameEvent pressed() const { return GameEvent("button", name, "pressed"); }
};

/// An award list's name.
struct AwardsName {
    const char* name;

    /// The list gave an award, its number in event.value.
    constexpr GameEvent given() const { return GameEvent("awards", name, "given"); }
};

/// The name of a variable a hurry-up lets fall.
struct HurryName {
    const char* variable;

    /// The variable reached its end value.
    constexpr GameEvent done() const { return GameEvent("hurry", variable, "done"); }
};

/// The colors a mode's lamps take.
enum class LampColor : uint8_t {
    WHITE,
    RED,
    GREEN,
    BLUE,
    AMBER,
    RAINBOW,   // spreads its colors along the lamps it lights
    OFF,       // a mode's lamp lit dark, which hides the modes below
};

/// The name of each color in an action line, in the order of LampColor.
inline constexpr const char* LAMP_COLOR_NAMES[] = {"white", "red",   "green",
                                                   "blue",  "amber", "rainbow"};
static_assert(sizeof LAMP_COLOR_NAMES / sizeof LAMP_COLOR_NAMES[0] ==
                  uint8_t(LampColor::RAINBOW) + 1,
              "every lamp color has a name");

/// The name of each color of a mode's lamp, in the order of LampColor, off included.
inline constexpr const char* MODE_LAMP_COLOR_NAMES[] = {"white", "red",     "green", "blue",
                                                        "amber", "rainbow", "off"};
static_assert(sizeof MODE_LAMP_COLOR_NAMES / sizeof MODE_LAMP_COLOR_NAMES[0] ==
                  uint8_t(LampColor::OFF) + 1,
              "every color of a mode's lamp has a name");

/// How a mode's lamp shows its color.
enum class LampEffect : uint8_t {
    STEADY,
    BLINK,   // on and off, or between its two colors, over its period
    PULSE,   // fades to its second color and back, or to dark, over its period
};

/// The name of each effect of a mode's lamp, in the order of LampEffect.
inline constexpr const char* LAMP_EFFECT_NAMES[] = {"steady", "blink", "pulse"};
static_assert(sizeof LAMP_EFFECT_NAMES / sizeof LAMP_EFFECT_NAMES[0] ==
                  uint8_t(LampEffect::PULSE) + 1,
              "every lamp effect has a name");
