// What a game of rules declares: its variables, its phases, its modes with their handlers, and the
// objects of its rules, such as a timer or a shot. Names, events and expressions stand as text. The
// builder of a game in C++ fills it, and the loader of game.yml will fill it in the same way. Every
// name, event and expression stays text until GameInterpreter checks the game, so a game in C++
// passes the same check as a file. Each entry keeps where it stands, the file, the line and the
// column, for the mistakes the check reports.
//
// Design: docs/firmware/game-files.md.
#pragma once
#include "game/machine-parts.h"
#include "game/rules/engine/variable-store.h"
#include "game/score-kind.h"
#include "game/rules/interpreter/game-names.h"
#include "game/rules/objects/award-list.h"
#include <stdint.h>

/// Where an entry of a game stands: a file with a line and a column, or a game in C++ by its id
/// with line and column 0.
struct EntryPlace {
    const char* file = "";
    uint16_t line = 0;
    uint16_t column = 0;
};

/// The kinds of objects a game's rules hold.
enum class RuleKind : uint8_t {
    TIMER,      // timer.<name>: counts down and ticks
    COUNTER,    // counter.<name>: counts events toward a target
    ACCRUAL,    // accrual.<name>: collects events in any order
    SEQUENCE,   // sequence.<name>: follows events within a time of each other
    SHOT,       // shot.<name>: a place the player aims at, game-wide
    GROUP,      // group.<name>: shots lit and put out together, game-wide
    AWARDS,     // awards.<name>: hands out awards one at a time
    HURRY,      // hurry.<variable>: lets a variable fall over a time
    COMBO,      // combo.<name>: counts shots hit each within a time of the one before, game-wide
    CHOICE,     // choice.<name>: options on the mode's slide, of which the player picks one
};

/// How many kinds RuleKind has.
constexpr uint8_t RULE_KINDS = uint8_t(RuleKind::CHOICE) + 1;

struct GameDefinition {
    /// The most modes a game declares, the base mode included.
    static constexpr uint8_t MODES = 64;   // a decision: the modes of two games of 30 modes
    /// The most objects of rules a game declares.
    static constexpr uint8_t OBJECTS = 128;   // a decision: a few timers, counters and shots a mode
    /// The most handlers of the modes together, the delayed ones included.
    static constexpr uint16_t HANDLERS = 640;   // a decision: ten events a mode
    /// The most entries of the modes' lamps together. A lamp that several modes light counts once
    /// for each of them.
    static constexpr uint8_t MODE_LAMPS = 96;
    /// The most texts the lists of the entries hold together: the events of a handler, a counter
    /// or a mode's start, the shots of a group, and the action lines.
    static constexpr uint16_t TEXTS = 2048;   // a decision: four lines for each handler
    /// The most weights of the award lists together.
    static constexpr uint8_t WEIGHTS = 128;
    /// The room for the names of events the builder joins from their parts, such as
    /// timer.clock.done, each with its end.
    static constexpr uint16_t JOINED_BYTES = 4096;   // a decision: 256 names of 16 characters
    /// The longest name of an event with its condition, its end included.
    static constexpr uint8_t JOINED_NAME_BYTES = 128;
    /// The settings of a game, which fill a page of the host's settings.
    static constexpr uint8_t SETTINGS = 8;   // a decision: one page of the host
    /// The lines of a game's rule card.
    static constexpr uint8_t CARD_LINES = 8;   // a decision: an apron card's lines
    /// The balls each player plays unless the game sets them.
    static constexpr uint8_t BALLS = 3;   // a decision: as most pinball machines
    /// The balls of a game that plays until its goal, balls: unlimited.
    static constexpr uint8_t UNLIMITED = 0;
    /// The options of a game, its modes picked before it starts.
    static constexpr uint8_t OPTIONS = 3;   // a decision: one row of chips each on the setup page
    /// The fewest and the most choices of an option.
    static constexpr uint8_t CHOICES_MIN = 2;
    static constexpr uint8_t CHOICES = 4;   // a decision: four chips fill a row
    /// The start values the choices give the variables, together.
    static constexpr uint8_t PRESETS = 32;   // a decision: a few for each choice
    /// The most lists of high scores a game keeps, one for each setup that keeps one.
    static constexpr uint8_t SCORE_LISTS = 16;   // a decision: the lists the card keeps for a game
    /// The mode that stands for the game, for an object no mode holds.
    static constexpr uint8_t GAME = UINT8_MAX;

    /// A list of texts: where it starts in texts and how many it holds.
    struct Texts {
        uint16_t first = 0;
        uint16_t count = 0;
    };

    struct Variable {
        const char* name = nullptr;
        int64_t start = 0;
        Scope scope = Scope::PLAYER;
        uint8_t size = 1;
        Texts starts;                     // a list's start values, one to an entry, none for one
        const char* times = nullptr;      // the multiplier's name, nullptr for none
        int64_t per = 1;                  // the multiplier's value that multiplies by 1
        const char* champion = nullptr;   // the title of its champion category, nullptr for none
        const char* title = nullptr;      // a machine variable's title on the page of the game's
                                          // statistics, nullptr where the page leaves it out
        EntryPlace at;
    };

    /// Intro or Post-game: the actions at its beginning and the condition that ends it.
    struct Phase {
        Texts actions;
        const char* doneWhen = nullptr;   // nullptr ends the phase at once
        EntryPlace at;
    };

    struct Mode {
        const char* name = nullptr;
        uint8_t priority = 1;
        bool runsPlay = false;               // runs: play, kept through a ball's end
        bool once = false;                   // once: game, started at most once for each player
        bool bonus = false;                  // kind: bonus, started by each ball's end
        const char* group = nullptr;         // such as missions, nullptr for none
        uint32_t timeoutMs = 0;              // 0 for none
        const char* timeoutLine = nullptr;   // the timeout as an expression, nullptr for none
        const char* doneWhen = nullptr;      // nullptr for none
        const char* slide = nullptr;         // the slide's name, nullptr for none
        const char* lights = nullptr;        // the light show's name, nullptr for none
        Texts startOn;
        Texts stopOn;
        EntryPlace at;
    };

    struct Object {
        RuleKind kind = RuleKind::TIMER;
        const char* name = nullptr;   // a hurry-up's variable
        uint8_t mode = GAME;
        // A timer's or a choice's time, a sequence's or a combo's window, a hurry-up's span, a
        // shot's period of one blink.
        uint32_t ms = 0;
        uint32_t tickMs = 0;            // a timer's tick
        int64_t from = 0;               // a hurry-up's start value
        int64_t to = 0;                 // a hurry-up's end value
        int32_t target = 0;             // a counter's target, the awards of a list
        const char* line = nullptr;     // a counter's target or a hurry-up's start as an expression
        const char* msLine = nullptr;   // a timer's time or a hurry-up's span as an expression
        const char* toLine = nullptr;   // a hurry-up's end value as an expression
        bool repeat = false;            // a counter, an accrual and a sequence
        bool flag = false;              // a sequence's or a combo's order, a shot that stays lit
        bool machine = false;           // a shot or a group the machine config offers
        const char* event = nullptr;    // the event that hits a shot, a choice's default option
        const char* lamp = nullptr;     // the lamp or group that marks a shot, nullptr for none
        AwardList::Order order = AwardList::Order::LISTED;
        uint8_t firstWeight = 0;
        uint8_t weightCount = 0;
        Texts texts;        // the events counted, collected or followed, shots, a choice's buttons
        Texts conditions;   // the condition of each option of a choice or each award of a list,
                            // nullptr for none
        Texts breaks;       // the events that break a sequence's run
        EntryPlace at;
    };

    struct Handler {
        uint8_t mode = 0;
        const char* event = nullptr;
        bool take = false;
        uint32_t afterMs = 0;   // runs the actions this long after the event, 0 at once
        Texts actions;
        EntryPlace at;
    };

    /// A lamp or a group a mode lights while it runs, or while a condition holds. Of the entries
    /// of one lamp in one mode, the first whose condition holds lights it.
    struct ModeLamp {
        uint8_t mode = 0;
        const char* lamp = nullptr;
        LampColor color = LampColor::WHITE;
        EntryPlace at;
        const char* when = nullptr;   // the condition, nullptr for the whole of the mode
        LampEffect effect = LampEffect::STEADY;
        bool paired = false;               // a blink or a pulse names its second color
        LampColor with = LampColor::OFF;   // the second color, where paired
        uint32_t periodMs = 0;             // one blink or pulse, 0 for the default
    };

    /// The list of high scores a setup keeps.
    using Scores = ScoreKind;

    /// A setting, which the operator sets on the game's page of the host's settings.
    struct Setting {
        const char* name = nullptr;
        const char* label = nullptr;   // what the host's page shows
        int32_t start = 0;             // the default, an option's number where it has options
        int32_t min = 0;               // a number's range, the options' numbers for options
        int32_t max = 0;
        Texts options;         // the options' names, none for a number
        bool shared = false;   // scores: shared, its values share one list of high scores
        EntryPlace at;
    };

    /// What ends a player's game early: a condition that wins it, a time that ends it, or both.
    struct Goal {
        bool named = false;            // the game or the choice names a goal
        const char* reach = nullptr;   // the condition that wins, nullptr for none
        uint32_t withinMs = 0;         // the time a player's game lasts, 0 for none
        bool pauseOnDrain = false;     // pause: drain, the clock stands from a drain to a launch
        EntryPlace at;
    };

    /// A start value a choice gives a variable for the game.
    struct Preset {
        const char* variable = nullptr;
        int64_t value = 0;
        EntryPlace at;
    };

    /// A choice of an option: what the setup page shows of it and what it changes.
    struct Choice {
        const char* name = nullptr;
        const char* label = nullptr;   // the chip's text, in capitals
        const char* about = nullptr;   // one sentence, nullptr for none
        uint8_t firstPreset = 0;       // its start values in presets
        uint8_t presetCount = 0;
        bool setsBalls = false;
        uint8_t balls = 0;   // the balls of each player where it sets them, or UNLIMITED
        Goal goal;           // replaces the game's goal where it is named
        bool setsScores = false;
        Scores scores = Scores::SCORE;   // the list where it sets one
        EntryPlace at;
    };

    /// An option: a mode of the game the player picks before the game, one choice of several.
    struct Option {
        const char* name = nullptr;
        const char* label = nullptr;   // the row's text on the setup page
        uint8_t start = 0;             // the default choice's number
        bool shared = false;           // scores: shared, its choices share one list
        Choice choices[CHOICES];
        uint8_t choiceCount = 0;
        EntryPlace at;
    };

    /// A line of the rule card: a feature in capitals, a sentence on it, the shots or groups whose
    /// badges it places and the mode whose steps explain it.
    struct CardLine {
        const char* title = nullptr;
        const char* text = nullptr;
        Texts shots;
        const char* explore = nullptr;   // nullptr for none
        const char* when = nullptr;      // the condition that shows the line, nullptr for always
        EntryPlace at;
    };

    /// Forgets every entry.
    void clear();

    /// Where the entries of the whole game stand, such as its players: game.yml, or the id of a
    /// game in C++.
    const char* file = "";
    uint8_t players = 1;                  // the most players the game takes
    uint8_t balls = BALLS;                // the balls each player plays, or UNLIMITED
    const char* ballsSetting = nullptr;   // the setting that gives the balls, nullptr for balls
    MachineParts needs;                   // the parts the game cannot do without
    Goal goal;                            // the goal unless a picked choice names one
    Scores scores = Scores::SCORE;        // the list unless a picked choice names one
    Setting settings[SETTINGS];
    uint8_t settingCount = 0;
    Option options[OPTIONS];
    uint8_t optionCount = 0;
    Preset presets[PRESETS];
    uint8_t presetCount = 0;
    Variable variables[VariableStore::VARIABLES];
    uint8_t variableCount = 0;
    Phase intro;
    Phase postGame;
    Mode modes[MODES];
    uint8_t modeCount = 0;
    Object objects[OBJECTS];
    uint8_t objectCount = 0;
    Handler handlers[HANDLERS];
    uint16_t handlerCount = 0;
    ModeLamp lamps[MODE_LAMPS];
    uint8_t lampCount = 0;
    const char* texts[TEXTS] = {};
    uint16_t textCount = 0;
    uint8_t weights[WEIGHTS] = {};
    uint8_t weightCount = 0;
    CardLine card[CARD_LINES];
    uint8_t cardCount = 0;
    char names[JOINED_BYTES] = {};   // the joined names, one after the other, each with its end
    uint16_t nameBytes = 0;
    /// The first table an entry found full, nullptr while every entry found room.
    const char* full = nullptr;
};
