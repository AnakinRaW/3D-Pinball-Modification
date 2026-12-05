// Keeps a game's list of high scores and the names the players have entered, and reads and writes
// each as the text of its YAML file: the list in /games/<id>/highscores.yml and the names in
// /names.yml at the card's root.
//
// Design: docs/firmware/game-abstraction.md, What the host expects of a game.
#pragma once
#include <stddef.h>
#include <stdint.h>

/// The most letters of a name, each from A to Z.
constexpr uint8_t NAME_LETTERS = 10;   // host-screens.md: a name's letters
/// A name with its 0 byte.
constexpr size_t NAME_BYTES = NAME_LETTERS + 1;

/// Gets whether a text is a name: 1 to NAME_LETTERS letters, each from A to Z.
bool isName(const char* text);

/// How the reading of a file's text ended.
enum class FileRead : uint8_t {
    READ,      // the text held the file's entries
    BROKEN,    // the text is no YAML file with the entries
    NO_HEAP,   // the heap had no room for libyaml's buffers, so the text was not looked at
};

/// A game's list of high scores, the best first.
class HighScoreList {
public:
    static constexpr uint8_t PLACES = 5;    // host-screens.md: a game's list
    static constexpr uint8_t PLAYERS = 4;   // game-abstraction.md: at most four players
    /// The name of an entry whose player skipped the name.
    static constexpr const char* SKIPPED = "???";

    /// A place of the list.
    struct Entry {
        char name[NAME_BYTES] = {};
        uint32_t score = 0;
        bool fresh = false;   // entered by the last enter()
    };

    /// Empties the list.
    void clear();

    /// Reads the list from the text of highscores.yml, in place of what it held.
    ///
    /// An entry without a name, without a score of digits or past PLACES is left out, and the
    /// entries are sorted with the best first. Any result but READ leaves the list empty.
    ///
    /// @note  libyaml takes its buffers from the heap for the parse.
    FileRead read(const char* yaml, size_t bytes);

    /// Writes the list as the text of highscores.yml.
    ///
    /// @return  False where the text takes more than @p room.
    bool write(char* out, size_t room, size_t& bytes) const;

    /// Enters the scores of a game's players and gets the place each made.
    ///
    /// A score above 0 makes a place where the list has room or the score beats its last entry.
    /// An equal score stands below the one entered before it. The entries of this call are fresh
    /// and carry SKIPPED until name() names them. The earlier entries lose their mark.
    ///
    /// @param scores  The players' scores in their order.
    /// @param count   The players, up to PLAYERS.
    /// @param places  Set to each player's place, 1 to PLACES, or 0 where the score made none.
    void enter(const int32_t* scores, uint8_t count, uint8_t* places);

    /// Names the fresh entry at a place.
    ///
    /// @param place  From 1 to count(). A place without a fresh entry stays as it is.
    /// @param name   A name as isName() takes it. Any other text leaves the entry as it is.
    void name(uint8_t place, const char* name);

    /// Gets how many places hold an entry.
    uint8_t count() const { return used; }

    /// Gets an entry.
    ///
    /// @param index  Counted from 0, below count().
    const Entry& entry(uint8_t index) const { return entries[index]; }

    /// Gets the best score, 0 for an empty list.
    uint32_t best() const { return used == 0 ? 0 : entries[0].score; }

private:
    Entry entries[PLACES];
    uint8_t used = 0;
};

/// The names the players have entered, each with how often it was entered, and the name each
/// player entered last.
class KnownNames {
public:
    static constexpr uint8_t NAMES = 16;    // the names kept, a decision
    static constexpr uint8_t CHOICES = 6;   // host-screens.md: the six names entered most often
    static constexpr uint8_t PLAYERS = HighScoreList::PLAYERS;

    /// Forgets every name.
    void clear();

    /// Reads the names from the text of names.yml, in place of what they were.
    ///
    /// A name isName() refuses and every name past NAMES are left out. Any result but READ leaves
    /// no name known.
    ///
    /// @note  libyaml takes its buffers from the heap for the parse.
    FileRead read(const char* yaml, size_t bytes);

    /// Writes the names as the text of names.yml.
    ///
    /// @return  False where the text takes more than @p room.
    bool write(char* out, size_t room, size_t& bytes) const;

    /// Gets the names a player chooses from: the name this player entered last, then the names
    /// entered most often, up to CHOICES.
    ///
    /// @param player  Counted from 0, below PLAYERS.
    /// @param out     Set to the names. They stay valid until the next entered(), read() or
    ///                clear().
    /// @param lit     Set to whether the first name is the one this player entered last.
    /// @return        How many names @p out holds.
    uint8_t choices(uint8_t player, const char* (&out)[CHOICES], bool& lit) const;

    /// Counts a name a player entered and makes it the player's last.
    ///
    /// Once NAMES are known, a new name takes the place of the one entered least often that is
    /// no player's last.
    ///
    /// @param player  Counted from 0, below PLAYERS.
    /// @param name    A name as isName() takes it. Any other text changes nothing.
    void entered(uint8_t player, const char* name);

    /// Gets how often a name was entered, 0 for a name not known.
    uint32_t count(const char* name) const;

private:
    struct Known {
        char name[NAME_BYTES] = {};
        uint32_t count = 0;
    };

    /// Gets a name's index, NAMES for a name not known.
    uint8_t find(const char* name) const;

    /// Gets whether a known name is a player's last.
    bool isLast(uint8_t index) const;

    Known names[NAMES];
    uint8_t used = 0;
    char last[PLAYERS][NAME_BYTES] = {};
};
