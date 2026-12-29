#include "game-keys.h"
#include "game/game.h"
#include "game/machine-parts.h"
#include "game/rules/engine/variable-store.h"
#include "game/rules/interpreter/game-names.h"
#include <stdint.h>
#include <string.h>

namespace {

using Key = GameKeys::Key;
using Value = GameKeys::Value;

constexpr int64_t BIGGEST = INT64_MAX;
constexpr int64_t PRIORITY_MAX = UINT8_MAX;   // a mode's priority is a byte
constexpr int64_t COUNT_MAX = INT32_MAX;      // a counter's target and an award list's count
constexpr int64_t WEIGHT_MAX = UINT8_MAX;     // an award's weight is a byte
constexpr int64_t SIZE_MAX_ENTRIES = VariableStore::LIST_MAX;   // a list variable's entries
constexpr int64_t BALLS_MAX = UINT8_MAX;

/// A key that holds one value.
constexpr Key plain(const char* name, Value value, const char* about, bool required = false) {
    return Key{name, value, about, 0, 0, nullptr, 0, nullptr, 0, Value::SECTION, required};
}

/// A key that holds a whole number or a list of them, from @p min to @p max.
constexpr Key whole(const char* name, Value value, int64_t min, int64_t max, const char* about,
                    bool required = false) {
    return Key{name, value, about, min, max, nullptr, 0, nullptr, 0, Value::SECTION, required};
}

/// A key that holds one of its choices.
template <size_t N>
constexpr Key choice(const char* name, const char* const (&choices)[N], const char* about) {
    return Key{name, Value::CHOICE,  about, 0, 0, choices, uint8_t(N), nullptr,
               0,    Value::SECTION, false};
}

/// A key that holds keys, or a value of @p shortForm in their place.
template <size_t N>
constexpr Key section(const char* name, const Key (&keys)[N], const char* about,
                      Value shortForm = Value::SECTION, int64_t min = 0, int64_t max = 0) {
    return Key{name, Value::SECTION, about,      min,       max,  nullptr,
               0,    keys,           uint8_t(N), shortForm, false};
}

/// A key whose names the game chooses, each holding @p entry.
constexpr Key named(const char* name, const Key& entry, const char* about) {
    return Key{name, Value::NAMED, about, 0, 0, nullptr, 0, &entry, 1, Value::SECTION, false};
}

/// A key that holds a list, each item holding what @p entry describes.
constexpr Key listOf(const char* name, const Key& entry, const char* about) {
    return Key{name, Value::LIST, about, 0, 0, nullptr, 0, &entry, 1, Value::SECTION, false};
}

constexpr const char* RUNS[] = {"play"};
constexpr const char* SHARED[] = {"shared"};
constexpr const char* PAUSES[] = {"drain"};
constexpr const char* ONCE[] = {"game"};
constexpr const char* KINDS[] = {"bonus"};

constexpr Key VARIABLE_KEYS[] = {
    whole("value", Value::WHOLE_OR_WHOLES, -BIGGEST, BIGGEST,
          "The value it starts at, or a list's start values, one for each entry."),
    choice("scope", GameKeys::SCOPE_NAMES,
           "How long a value lasts: a player's whole game, a ball, the game, or across games."),
    whole("size", Value::WHOLE, 1, SIZE_MAX_ENTRIES,
          "The entries of a list, such as one for each hero."),
    plain("times", Value::TEXT, "A variable that multiplies every addition to this one."),
    whole("per", Value::WHOLE, 1, BIGGEST,
          "The multiplier's value that multiplies by 1, such as 10 for a multiplier in tenths."),
    plain("title", Value::TEXT,
          "A machine variable's title on the page of the game's statistics, which shows it."),
};
constexpr Key VARIABLE = section("", VARIABLE_KEYS, "A variable, or the value it starts at.",
                                 Value::WHOLE, -BIGGEST, BIGGEST);
constexpr Key CHAMPION = plain("", Value::TEXT, "The title of the player with the best value.");
constexpr Key PHASE_KEYS[] = {
    plain("do", Value::LINES, "The actions, one to a line."),
    plain("done_when", Value::TEXT, "The condition that ends the phase."),
};
constexpr Key SHOT_KEYS[] = {
    plain("event", Value::TEXT,
          "The event that hits the shot, such as top_lane_passed:1. A shot the machine lacks needs "
          "one."),
    plain("lamp", Value::TEXT, "The lamp that marks the shot."),
    plain("stay", Value::FLAG, "Whether the shot stays lit once hit."),
    plain("period", Value::DURATION,
          "The time of one blink or one pulse of the shot's light, 1s where none."),
    plain("title", Value::TEXT, "The shot's name for a player, such as Sea lion."),
    plain("place", Value::TEXT,
          "The placement of the playfield's drawing the shot's arrow ends at, such as sea-lion."),
    choice("from", GameKeys::FLIPPER_NAMES, "The flipper the shot's arrow starts at."),
    plain("path", Value::TEXTS, "The placements the shot's arrow passes on its way."),
};
constexpr Key SHOT = section("", SHOT_KEYS,
                             "A place on the playfield the player aims at. A shot of the machine's "
                             "takes the keys given here and keeps its others.");
constexpr Key GROUP =
    plain("", Value::TEXTS, "The shots of the group, in place of the machine's group of the name.");
constexpr Key COMBO_KEYS[] = {
    plain("shots", Value::TEXTS, "The shots of the combo.", true),
    plain("within", Value::DURATION, "The time the next shot of a run has.", true),
    plain("ordered", Value::FLAG,
          "Whether the shots count in their order, round and round, or any lit one counts."),
};
constexpr Key COMBO = section("", COMBO_KEYS, "A run of shots, each within a time of the last.");

constexpr Key SETTING_KEYS[] = {
    plain("label", Value::TEXT, "What the host's page shows for the setting.", true),
    whole("default", Value::WHOLE_OR_NAME, -BIGGEST, BIGGEST,
          "The value it starts at, a number or the name of an option.", true),
    whole("min", Value::WHOLE, -BIGGEST, BIGGEST, "The smallest number it takes."),
    whole("max", Value::WHOLE, -BIGGEST, BIGGEST, "The largest number it takes."),
    plain("options", Value::TEXTS, "The names it takes, which the rules read by their number."),
    choice("scores", SHARED,
           "Its values share one list of high scores, as a setting that cannot change the score."),
};
constexpr Key SETTING = section("", SETTING_KEYS, "A setting the operator sets on the host.");

constexpr Key GOAL_KEYS[] = {
    plain("reach", Value::TEXT,
          "The condition that wins the game for a player, who then leaves play, such as "
          "score >= 1000."),
    plain("within", Value::DURATION, "The time a player's game lasts, as in a timed game."),
    choice("pause", PAUSES, "Stops the player's clock from a drain until the next launch."),
};
constexpr Key GOAL = section("goal", GOAL_KEYS, "What ends a player's game before the last ball.");
constexpr Key PRESET =
    whole("", Value::WHOLE_OR_NAME, -BIGGEST, BIGGEST,
          "The value a variable starts at in this game, or the balls of each player, unlimited "
          "for a game that plays until its goal.");
constexpr Key OPTION_CHOICE_KEYS[] = {
    plain("label", Value::TEXT, "The choice's name on the setup page, in capitals.", true),
    plain("about", Value::TEXT, "One sentence the setup page shows for the choice."),
    named("set", PRESET, "The start values of variables, and balls, for the game."),
    GOAL,
    choice("high_scores", GameKeys::SCORES_NAMES,
           "The list of high scores the choice keeps, in place of the game's."),
};
constexpr Key OPTION_CHOICE =
    section("", OPTION_CHOICE_KEYS, "A choice of the option and what it changes.");
constexpr Key OPTION_KEYS[] = {
    plain("label", Value::TEXT, "The option's name on the setup page, in capitals.", true),
    plain("default", Value::TEXT, "The choice picked until another is, the first where none."),
    named("choices", OPTION_CHOICE, "The two to four choices by their names."),
    choice("scores", SHARED,
           "Its choices share one list of high scores, as an option that cannot change the "
           "score."),
};
constexpr Key OPTION =
    section("", OPTION_KEYS, "A mode of the game, picked on the setup page before the game.");

constexpr Key CARD_LINE_KEYS[] = {
    plain("title", Value::TEXT, "The feature the line explains, in capitals.", true),
    plain("text", Value::TEXT, "One sentence on the feature.", true),
    plain("shots", Value::TEXTS, "The shots or groups whose badges the line places."),
    plain("explore", Value::TEXT, "The mode whose steps the Arcade explains under the line."),
    plain("when", Value::TEXT,
          "The condition on the picked options that shows the line, such as "
          "option.play.challenge."),
};
constexpr Key CARD_LINE = section("", CARD_LINE_KEYS, "A line of the rule card.");

constexpr Key NEED = choice("", MachineParts::NAMES, "A part of the machine.");

constexpr Key GAME_KEYS[] = {
    whole("format", Value::WHOLE, GameKeys::FORMAT, GameKeys::FORMAT,
          "The version of the format the file follows.", true),
    plain("version", Value::TEXT, "The game's version, such as 1.2.0."),
    plain("title", Value::TEXT, "The game's name on its card.", true),
    whole("players", Value::WHOLE, 1, Game::MAX_PLAYERS, "The players that may play at once."),
    whole("balls", Value::WHOLE_OR_NAME, 1, BALLS_MAX,
          "The balls of each player, the setting that gives them, or unlimited for a game that "
          "plays until its goal."),
    listOf("needs", NEED,
           "The parts of the machine the game cannot do without. The game choice marks the game on "
           "a machine without one of them."),
    named("variables", VARIABLE, "The game's variables by their names."),
    named("champions", CHAMPION, "A title for the best value of a variable, by its name."),
    section("intro", PHASE_KEYS, "What runs before Play."),
    section("post_game", PHASE_KEYS, "What runs after Play."),
    named("shots", SHOT, "The game's shots by their names, beside the machine's."),
    named("groups", GROUP, "Groups of shots by their names, beside the machine's."),
    named("combos", COMBO, "Combos by their names."),
    named("settings", SETTING, "The settings by their names."),
    GOAL,
    choice("high_scores", GameKeys::SCORES_NAMES,
           "The list of high scores the game keeps, score where none is named."),
    named("options", OPTION, "The game's modes picked before the game, by their names."),
    listOf("card", CARD_LINE, "The lines of the rule card in their order."),
};
constexpr Key GAME_FILE = section("", GAME_KEYS, "A game's game.yml.");

constexpr Key LAMP_KEYS[] = {
    choice("color", MODE_LAMP_COLOR_NAMES, "The lamp's color, off for dark."),
    plain("when", Value::TEXT, "The condition that lights it, such as rank >= 2."),
    choice("effect", LAMP_EFFECT_NAMES, "How the lamp shows its color, steady where none."),
    choice("with", MODE_LAMP_COLOR_NAMES,
           "The second color of a blink or a pulse, the lamps below or dark where none."),
    plain("period", Value::DURATION, "The time of one blink or one pulse, 1s where none."),
};
/// A section whose short form is its color.
constexpr Key LAMP = Key{"",
                         Value::SECTION,
                         "The lamp's color while the mode runs, its color and condition, or a list "
                         "of such entries, of which the first whose condition holds lights it.",
                         0,
                         0,
                         MODE_LAMP_COLOR_NAMES,
                         uint8_t(sizeof MODE_LAMP_COLOR_NAMES / sizeof MODE_LAMP_COLOR_NAMES[0]),
                         LAMP_KEYS,
                         uint8_t(sizeof LAMP_KEYS / sizeof LAMP_KEYS[0]),
                         Value::CHOICE,
                         false,
                         true};
constexpr Key TIMER_KEYS[] = {
    plain("time", Value::DURATION_OR_LINE,
          "How long the timer runs, or an expression read at each start.", true),
    plain("tick", Value::DURATION, "How often it raises its tick event."),
};
constexpr Key TIMER =
    section("", TIMER_KEYS, "A timer, or the time it runs.", Value::DURATION_OR_LINE);
constexpr Key COUNTER_KEYS[] = {
    plain("events", Value::TEXTS, "The events it counts.", true),
    whole("target", Value::WHOLE_OR_LINE, 1, COUNT_MAX,
          "The count that completes it, or an expression read at each count.", true),
    plain("repeat", Value::FLAG, "Whether it starts over once complete."),
};
constexpr Key COUNTER = section("", COUNTER_KEYS, "A counter.");
constexpr Key ACCRUAL_KEYS[] = {
    plain("events", Value::TEXTS, "The events that each have to come once.", true),
    plain("repeat", Value::FLAG, "Whether it starts over once complete."),
};
constexpr Key ACCRUAL = section("", ACCRUAL_KEYS, "An accrual.");
constexpr Key SEQUENCE_KEYS[] = {
    plain("events", Value::TEXTS, "The events of the sequence.", true),
    plain("within", Value::DURATION,
          "The time each next event of a run has, without a limit where none."),
    plain("ordered", Value::FLAG,
          "Whether the events have to come in their order, or each once in any order."),
    plain("repeat", Value::FLAG, "Whether it starts over once complete."),
    plain("break_on", Value::TEXTS, "The events that break a run, such as a wrong shot."),
};
constexpr Key SEQUENCE = section("", SEQUENCE_KEYS, "A sequence.");
constexpr Key AWARD_WHEN = plain("", Value::TEXT, "The condition that lets the award go out.");
constexpr Key AWARD_KEYS[] = {
    whole("count", Value::WHOLE, 1, COUNT_MAX, "How many awards the list holds.", true),
    choice("order", GameKeys::ORDER_NAMES, "The order the awards come in."),
    whole("weights", Value::WHOLES, 0, WEIGHT_MAX, "Each award's weight, for weighted."),
    named("when", AWARD_WHEN, "The condition that lets an award go out, by the award's number."),
};
constexpr Key AWARDS = section("", AWARD_KEYS, "An award list.");
constexpr Key HURRY_KEYS[] = {
    whole("from", Value::WHOLE_OR_LINE, -BIGGEST, BIGGEST,
          "The value at the mode's start, or an expression read there.", true),
    whole("to", Value::WHOLE_OR_LINE, -BIGGEST, BIGGEST,
          "The value it falls to, or an expression read at its start.", true),
    plain("over", Value::DURATION_OR_LINE,
          "The time it falls over, or an expression read at its start.", true),
};
constexpr Key HURRY = section("", HURRY_KEYS, "A variable that falls over a time.");
constexpr Key OPTION_WHEN = plain("", Value::TEXT, "The condition that shows the option.");
constexpr Key CHOICE_KEYS[] = {
    plain("options", Value::TEXTS, "The buttons of the mode's slide the player picks from.", true),
    plain("default", Value::TEXT, "The option the time picks, the first where none is named."),
    plain("time", Value::DURATION, "The time the choice waits, as long as the mode where none."),
    named("when", OPTION_WHEN, "The condition that shows an option, by the option's name."),
};
constexpr Key CHOICE = section("", CHOICE_KEYS, "Options the player picks one of by touch.");

constexpr Key STEP_KEYS[] = {
    plain("text", Value::TEXT,
          "One sentence of the step, with figures in braces such as {hits.target}.", true),
    plain("shots", Value::TEXTS, "The shots or groups the step marks."),
    plain("object", Value::TEXT, "The object of the mode whose figures the step shows."),
};
constexpr Key STEP = section("", STEP_KEYS, "A step of the mode's explanation.");

constexpr Key MODE_KEYS[] = {
    whole("priority", Value::WHOLE, 0, PRIORITY_MAX, "The mode's place above the others."),
    plain("start_on", Value::TEXTS, "The events that start the mode."),
    plain("stop_on", Value::TEXTS, "The events that stop the mode."),
    plain("timeout", Value::DURATION_OR_LINE,
          "The time after which the mode stops, or an expression read at its start."),
    choice("runs", RUNS, "Runs through the whole of Play."),
    choice("once", ONCE, "Runs once a game."),
    plain("group", Value::TEXT, "A group of modes, of which one runs at a time."),
    plain("done_when", Value::TEXT, "The condition that completes the mode."),
    plain("slide", Value::FILE, "The slide the mode shows, a file of slides/."),
    plain("lights", Value::LIGHTS, "The light show the mode plays, a file of lights/."),
    named("lamps", LAMP, "The lamps the mode lights, by their names."),
    named("timers", TIMER, "The mode's timers by their names."),
    named("counters", COUNTER, "The mode's counters by their names."),
    named("accruals", ACCRUAL, "The mode's accruals by their names."),
    named("sequences", SEQUENCE, "The mode's sequences by their names."),
    named("awards", AWARDS, "The mode's award lists by their names."),
    named("hurry", HURRY, "Variables that fall over a time, by their names."),
    named("choices", CHOICE, "The mode's choices by their names."),
    plain("on", Value::HANDLERS, "What the mode does on each event."),
    choice("kind", KINDS, "The bonus, which runs between a ball's end and the next ball."),
    plain("title", Value::TEXT, "The mode's name for a player, such as Sea Lion Rescue."),
    plain("about", Value::TEXT, "One sentence on what the mode is about."),
    listOf("steps", STEP, "The steps that explain the mode, in their order."),
};
constexpr Key MODE_FILE = section("", MODE_KEYS, "A mode's file in modes/.");

constexpr Key HANDLER_KEYS[] = {
    plain("do", Value::TIMED_LINES, "The actions, one to a line.", true),
    plain("take", Value::FLAG, "Whether the event stops here, so no mode below sees it."),
};
constexpr Key HANDLER = section("", HANDLER_KEYS, "What a mode does on an event.");

}   // namespace

const GameKeys::Key& GameKeys::gameFile() {
    return GAME_FILE;
}

const GameKeys::Key& GameKeys::modeFile() {
    return MODE_FILE;
}

const GameKeys::Key& GameKeys::handler() {
    return HANDLER;
}

const GameKeys::Key* GameKeys::find(const Key& section, const char* name) {
    if (section.value != Value::SECTION) {
        return nullptr;
    }
    for (uint8_t i = 0; i < section.keyCount; ++i) {
        if (strcmp(section.keys[i].name, name) == 0) {
            return &section.keys[i];
        }
    }
    return nullptr;
}

const GameKeys::Key* GameKeys::entry(const Key& section, const char* name) {
    const Key* key = find(section, name);
    return key != nullptr && (key->value == Value::NAMED || key->value == Value::LIST) ? key->keys
                                                                                       : nullptr;
}
