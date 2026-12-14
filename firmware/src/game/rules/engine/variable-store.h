// Keeps the variables of a game file: each player's score, the lanes of a ball, a count all
// players share, a count that outlasts power-off. Every variable holds a 64-bit number or a list
// of them, with a value for each of up to four players. A variable a slide shows gets an LVGL
// subject, which follows every change and shows the value of the player up as decimal digits.
//
// Design: docs/firmware/game-files.md, Variables.
#pragma once
#include <lvgl.h>
#include <stddef.h>
#include <stdint.h>

/// Who owns a variable's value and when it returns to its start value.
enum class Scope : uint8_t {
    PLAYER,    // a value for each player, for the whole game
    BALL,      // a value for each player, back to its start at each of the player's balls
    GAME,      // one value all players share, for the whole game
    MACHINE,   // one value that outlasts the game and power-off
};

/// How reading a file of the machine's variables ended.
enum class MachineRead : uint8_t {
    READ,      // the text held the values
    BROKEN,    // the text is no YAML file with a section at its top
    NO_HEAP,   // the heap had no room for libyaml's buffers, so the text was not looked at
};

class VariableStore {
public:
    /// The most players a game has.
    static constexpr uint8_t PLAYERS = 4;   // game-abstraction.md: at most four players
    /// The most variables a game declares.
    ///
    /// A game with the rules of a modern machine declares about 100 variables: a score, a bonus
    /// and its multiplier, the progress of each mode and the states of its multiballs.
    static constexpr uint8_t VARIABLES = 128;
    /// The most numbers all variables hold together, a list's entries counted each.
    ///
    /// 128 single variables and eight lists of 16 entries fill it. Each slot costs 32 bytes, one
    /// value for each player.
    static constexpr uint16_t SLOTS = 256;
    /// The most numbers that slides show at once.
    ///
    /// A slide shows a few numbers, such as the score, the ball and a jackpot. 32 serve the
    /// slides of every mode that runs at once. A subject lies in LVGL's heap. Its digits lie in
    /// the store.
    static constexpr uint8_t SUBJECTS = 32;
    /// The characters of a 64-bit number's digits with its sign and the closing 0 byte.
    static constexpr size_t DIGITS_BYTES = 21;
    /// The most numbers the machine's variables hold together.
    ///
    /// A machine variable keeps a count across games, such as the games played, or a campaign's
    /// progress for each hero. The limit sizes the tree that reads and writes their file.
    static constexpr uint8_t MACHINE_SLOTS = 64;   // a decision: four lists of 16 entries
    /// The most entries of a list.
    static constexpr uint8_t LIST_MAX = 16;   // a decision: one for each hero or mission of a game
    /// The id that names no variable.
    static constexpr uint8_t NONE = UINT8_MAX;

    VariableStore() = default;
    VariableStore(const VariableStore&) = delete;
    VariableStore& operator=(const VariableStore&) = delete;

    /// Forgets every variable and gives every subject back to LVGL's heap, as before a new game's
    /// file loads.
    ///
    /// @note  The main loop only, after the slides that showed a subject are gone.
    void clear();

    /// Declares a variable with its start value, which every player and every entry gets.
    ///
    /// @param name   Its name, such as "score". The text stays in place as long as the variable,
    ///               since the store keeps the pointer.
    /// @param size   1 for a number, up to LIST_MAX for a list.
    /// @return       The variable's id, or NONE for a name declared before, a size of 0 or past
    ///               LIST_MAX, where the store holds VARIABLES or has no SLOTS left, and for a
    ///               machine variable past MACHINE_SLOTS.
    uint8_t declare(const char* name, Scope scope, int64_t start, uint8_t size = 1);

    /// Gives one entry of a list a separate start value, which every player gets at once and
    /// again whenever the variable returns to its start.
    ///
    /// @param entry  The entry, counted from 0.
    /// @return       False for an unknown variable or an entry outside it, which changes nothing.
    bool setStart(uint8_t variable, uint8_t entry, int64_t value);

    /// Returns every entry of a variable to its start value, for the player up where the scope
    /// gives each player a value.
    ///
    /// @return  False for an unknown variable, which changes nothing.
    bool restart(uint8_t variable);

    /// Gets why declare() would refuse a variable, as words for a mistake of the game.
    ///
    /// @return  nullptr where declare() takes it.
    const char* refusal(const char* name, Scope scope, uint8_t size) const;

    /// Names a second variable as the multiplier of every addition to a variable.
    ///
    /// @param variable  The variable the additions go to.
    /// @param by        The multiplier, a number. A multiplier of a multiplier adds no step.
    /// @param per       The multiplier's value that multiplies by 1, at least 1. A multiplier of 15
    ///                  per 10 multiplies by 1.5, and the product rounds toward 0.
    /// @return          False where either id names no variable, @p by is a list or @p per is
    ///                  below 1.
    bool multiply(uint8_t variable, uint8_t by, int64_t per = 1);

    /// Switches the multipliers of the additions on or off, such as off while the bonus counts.
    void multiplying(bool on) { multiplies = on; }

    /// Gets a variable's id by its name, NONE for a name not declared.
    ///
    /// @param name    The name, @p length characters long.
    uint8_t find(const char* name, size_t length) const;

    /// Gets the slot of a variable's first entry, which expressions read and write.
    uint16_t slot(uint8_t variable) const { return variables[variable].slot; }

    /// Gets how many entries a variable holds, 1 for a number.
    uint8_t size(uint8_t variable) const { return variables[variable].size; }

    /// Gets how many variables are declared.
    uint8_t count() const { return declared; }

    /// Sets every value of a new game: each player's and the game's variables return to their
    /// start values and the generator takes its seed. The machine's variables keep theirs.
    ///
    /// @param seed  The generator's seed, which a replay records. 0 gives the seed 1.
    void startGame(uint32_t seed);

    /// Returns the ball variables of the player up to their start values.
    void startBall();

    /// Makes a player the player up, whose values expressions read and the subjects show.
    ///
    /// @param player  Counted from 0. A player at or past PLAYERS changes nothing.
    void setPlayer(uint8_t player);

    /// Gets the player up, counted from 0.
    uint8_t player() const { return up; }

    /// Gets the value of a slot for the player up.
    ///
    /// @return  0 for a slot past the declared ones.
    int64_t get(uint16_t slot) const { return get(slot, up); }

    /// Gets the value of a slot for a player, such as each player's score once Play ends.
    ///
    /// A game and a machine variable give the same value for every player.
    ///
    /// @return  0 for a slot past the declared ones and a player at or past PLAYERS.
    int64_t get(uint16_t slot, uint8_t player) const;

    /// Sets the value of a slot for the player up and the slot's subject.
    ///
    /// A slot past the declared ones changes nothing.
    void set(uint16_t slot, int64_t value);

    /// Sets the value of a slot for a player, as set() does for the player up.
    ///
    /// A game and a machine variable take the value for every player. A player at or past PLAYERS
    /// changes nothing.
    void set(uint16_t slot, uint8_t player, int64_t value);

    /// Adds to the value of a slot, times its variable's multiplier. The sum saturates at the
    /// range of a 64-bit number.
    ///
    /// With a multiplier at 3, adding 100 adds 300.
    void add(uint16_t slot, int64_t value);

    /// Draws a whole number from the generator, @p low and @p high included.
    ///
    /// The draws follow from the seed alone, so a replay draws the same numbers. @p high below
    /// @p low swaps the two.
    int64_t random(int64_t low, int64_t high);

    /// Gets the subject that shows a slot's value. The first call for a slot makes it.
    ///
    /// The subject is a string subject that holds the value as decimal digits, such as
    /// "-1500". It takes every change of the slot and, on a change of the player up, that
    /// player's value. A label shows it through a binding with the format "%s".
    ///
    /// @return  nullptr for a slot past the declared ones, once SUBJECTS are made, and where LVGL's
    ///          heap has no room.
    /// @note    The main loop only, which runs LVGL. The subject lies in LVGL's heap until
    ///          clear().
    lv_subject_t* subject(uint16_t slot);

    /// Reads the machine's variables from the text of their file, a section of names and numbers.
    ///
    /// A name no machine variable has, a value of no whole number and a list's entry past the
    /// list are left out. A variable the text lacks keeps its value.
    ///
    /// @note  libyaml takes its buffers from the heap for the parse.
    MachineRead readMachine(const char* yaml, size_t bytes);

    /// Writes the machine's variables as the text of their file. A list stands as a list of
    /// numbers.
    ///
    /// @return  False where the text takes more than @p room.
    bool writeMachine(char* out, size_t room, size_t& bytes) const;

private:
    struct Variable {
        const char* name = nullptr;
        uint16_t slot = 0;
        uint8_t size = 1;
        Scope scope = Scope::PLAYER;
        uint8_t times = NONE;   // the multiplier's id
        int64_t per = 1;        // the multiplier's value that multiplies by 1
    };

    /// Gets the column a slot's value lies in for a player: the player's for player and ball
    /// variables, 0 for the others.
    uint8_t column(uint16_t slot, uint8_t player) const;

    /// Sets a slot's subject to the value the player up sees.
    void show(uint16_t slot);

    /// Sets a subject's digits to a slot's value for the player up.
    void showIn(uint8_t subject);

    /// Takes the generator's next word of 32 bits, xorshift32 after Marsaglia.
    uint32_t nextWord();

    Variable variables[VARIABLES];
    uint8_t owner[SLOTS] = {};    // the variable each slot belongs to
    int64_t starts[SLOTS] = {};   // the start value of each slot
    int64_t values[SLOTS][PLAYERS] = {};
    uint8_t declared = 0;
    uint16_t slots = 0;         // the slots taken
    uint8_t machineSlots = 0;   // the slots the machine's variables take
    uint8_t up = 0;
    bool multiplies = true;   // the additions take their multipliers
    uint32_t state = 1;       // the generator's state
    lv_subject_t* subjects[SUBJECTS] = {};
    uint16_t subjectSlot[SUBJECTS] = {};               // the slot each subject shows
    char subjectDigits[SUBJECTS][DIGITS_BYTES] = {};   // the text each subject shows
    uint8_t subjectCount = 0;
};
