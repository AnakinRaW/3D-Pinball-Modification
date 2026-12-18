// The keys of a game's files, game.yml and a mode's file: what each key holds, its range and a
// sentence on it. The loader checks every key of a file against them, and the Arcade writes the
// JSON Schema of the files from them, so the editor and the firmware take the same keys.
//
// Design: docs/firmware/game-files.md.
#pragma once
#include <stddef.h>
#include <stdint.h>

class GameKeys {
public:
    /// What a key holds.
    enum class Value : uint8_t {
        WHOLE,              // a whole number from min to max
        WHOLE_OR_NAME,      // a whole number from min to max, or a name such as a setting's
        WHOLE_OR_LINE,      // a whole number from min to max, or an expression such as a variable
        DURATION,           // a time such as 1500ms, 20s or 2min, or a whole number of milliseconds
        DURATION_OR_LINE,   // a DURATION, or an expression of milliseconds such as rescue_s * 1s
        TEXT,               // a text
        TEXTS,              // a text or a list of texts, such as events
        FLAG,               // true or false
        CHOICE,             // one of the choices
        FILE,               // the name of a .yml file
        LIGHTS,             // the name of a .lights file
        WHOLES,             // a list of whole numbers from min to max
        WHOLE_OR_WHOLES,    // a whole number from min to max, or a list of them
        LINES,              // an action line or a list of them
        TIMED_LINES,   // LINES, whose list may hold items such as "after 1500ms" with later lines
        SECTION,       // the keys of keys
        NAMED,         // names the game chooses, each holding what keys[0] describes
        LIST,          // a list whose items each hold what keys[0] describes
        HANDLERS,      // events, each holding lines, a list with lines for later, or a section
        NEWER,         // a key of the format that a newer firmware reads
    };

    /// One key of a file or of a section.
    struct Key {
        const char* name;   // "" for the entry of a NAMED key
        Value value;
        const char* about;   // one sentence for the editor
        int64_t min;         // WHOLE and WHOLES: the smallest number, also of the short form
        int64_t max;         // WHOLE and WHOLES: the largest number, also of the short form
        const char* const* choices;   // CHOICE: the names it takes
        uint8_t choiceCount;
        const Key* keys;   // SECTION: its keys. NAMED: its entry, one key.
        uint8_t keyCount;
        /// What a SECTION may stand as in place of its keys, such as a timer's time. SECTION
        /// where it may not.
        Value shortForm;
        bool required;   // the key has to stand in its section
        /// SECTION: it may also stand as a list of its sections, such as a lamp's entries.
        bool listed = false;
    };

    /// The first format the firmware reads, which game.yml names in format.
    static constexpr int64_t FORMAT = 1;
    /// The longest time a key takes.
    static constexpr uint32_t LONGEST_MS = 1800000;   // game-files.md: a timer holds 30 minutes
    /// The prefix of an item of a handler's list whose lines run later, such as "after 1500ms".
    static constexpr const char* AFTER = "after ";
    /// The names of a variable's scopes, in the order of Scope.
    static constexpr const char* SCOPE_NAMES[] = {"player", "ball", "game", "machine"};
    /// The flippers a shot's arrow starts at.
    static constexpr const char* FLIPPER_NAMES[] = {"left", "right"};
    /// The names of an award list's orders, in the order of AwardList::Order.
    static constexpr const char* ORDER_NAMES[] = {"listed", "shuffled", "weighted"};
    /// The names of the lists of high scores, in the order of GameDefinition::Scores.
    static constexpr const char* SCORES_NAMES[] = {"score", "time", "none"};
    /// The value of balls that plays until the goal.
    static constexpr const char* UNLIMITED = "unlimited";

    /// Gets the keys at the top of game.yml, as one SECTION.
    static const Key& gameFile();

    /// Gets the keys at the top of a mode's file, as one SECTION.
    static const Key& modeFile();

    /// Gets the keys of a handler written as a section, as one SECTION.
    static const Key& handler();

    /// Gets a key of a SECTION by its name.
    ///
    /// @return  nullptr where the section has no such key, or where @p section is no SECTION.
    static const Key* find(const Key& section, const char* name);

    /// Gets the entry of a NAMED or a LIST key of a SECTION, such as a timer of a mode's timers
    /// or a line of the rule card.
    ///
    /// @return  nullptr where the section has no such NAMED or LIST key.
    static const Key* entry(const Key& section, const char* name);
};
