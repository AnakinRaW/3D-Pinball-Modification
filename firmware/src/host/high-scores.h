// Keeps a game's lists of high scores and the names the players have entered, and reads and writes
// each as the text of its YAML file: the lists in /games/<id>/highscores.yml, one for each setup of
// the game that keeps one, and the names in /names.yml at the card's root.
//
// Design: docs/firmware/game-abstraction.md, What the host expects of a game.
#pragma once
#include "components/yaml-tree.h"
#include "game/game.h"
#include "game/score-kind.h"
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

/// The keys of a game's lists of high scores, as its setups give them.
class ScoreKeys {
public:
    /// Gets whether a setup of the game keeps a list under a key.
    virtual bool keeps(const char* key) const = 0;

    /// Gets the key of the setup the game starts with, whose list a file of one list holds.
    virtual const char* first() const = 0;

protected:
    ~ScoreKeys() = default;
};

/// A list of high scores of one setup of a game, the best first: the highest score or the shortest
/// time.
class HighScoreList {
public:
    static constexpr uint8_t PLACES = 5;    // host-screens.md: a game's list
    static constexpr uint8_t PLAYERS = 4;   // game-abstraction.md: at most four players
    /// The most lists a game's file holds, a decision with room for every list a game keeps.
    static constexpr uint8_t LISTS = 16;
    /// The room for a list's key with its end.
    static constexpr size_t KEY_BYTES = Game::SCORES_KEY_BYTES;
    /// The name of an entry whose player skipped the name.
    static constexpr const char* SKIPPED = "???";

    /// The most champion categories a list keeps, a decision.
    static constexpr uint8_t CATEGORIES = 4;
    /// The most characters of a category's title, a decision.
    static constexpr uint8_t TITLE_CHARACTERS = 20;
    static constexpr size_t TITLE_BYTES = TITLE_CHARACTERS + 1;

    /// A place of the list.
    struct Entry {
        char name[NAME_BYTES] = {};
        int64_t score = 0;
        bool fresh = false;   // entered by the last enter()
    };

    /// The record of a champion category, such as the most sea lion shots of one game.
    struct Champion {
        char title[TITLE_BYTES] = {};
        char name[NAME_BYTES] = {};
        int64_t value = 0;
        bool fresh = false;   // taken in the game the last enter() entered
        uint8_t player = 0;   // the player who took a fresh record, counted from 0
    };

    /// Empties the list and forgets every champion, keeping its key and its order.
    void clear();

    /// Empties the list for a setup, forgets every champion and takes the setup's key and order.
    ///
    /// @param kind  SCORE keeps the highest score first, TIME the shortest time. NONE counts as
    ///              SCORE.
    /// @param key   The setup's key, empty where the game's setups share one list. A key longer
    ///              than KEY_BYTES allows is cut.
    void clear(ScoreKind kind, const char* key);

    /// Gets whether the list keeps times, the shortest first.
    bool byTime() const { return time; }

    /// Gets the key of the setup whose list it is, empty where the game's setups share one list.
    const char* key() const { return setup; }

    /// Reads the list of its setup from the text of highscores.yml, in place of what it held.
    ///
    /// The file holds each list under its key in the section lists. A file without it holds one
    /// list, which counts as the list of the setup @p keys names first. A list missing from the
    /// file or kept in another order reads as empty. An entry without a name, without a value of
    /// digits or past PLACES is left out, and the entries are sorted with the best first. The
    /// champions are optional, and a list of times keeps none. A champion without a title, a name
    /// or a value above 0, one whose title repeats and one past CATEGORIES are left out. Any result
    /// but READ leaves the list empty.
    ///
    /// @note  libyaml takes its buffers from the heap for the parse.
    FileRead read(const char* yaml, size_t bytes, const ScoreKeys& keys);

    /// A list a file of highscores.yml holds.
    struct Listed {
        char key[KEY_BYTES] = {};   // the setup's key
        bool time = false;          // the list keeps times
    };

    /// Gets the lists the text of highscores.yml holds under a key the game still keeps, in the
    /// file's order.
    ///
    /// A file of one list holds the list of the setup @p keys names first.
    ///
    /// @param out    Takes the lists, at most @p room.
    /// @return       How many lists @p out took, 0 for a broken file and where the heap has no room
    ///               for its parse.
    /// @note         libyaml takes its buffers from the heap for the parse.
    static uint8_t listsIn(const char* yaml, size_t bytes, const ScoreKeys& keys, Listed* out,
                           uint8_t room);

    /// Writes the list into the text of highscores.yml under its key, with the file's other lists.
    ///
    /// A list whose key is empty makes the file a file of one list. Any other list goes into the
    /// section lists, which keeps every list of the file under a key the game still keeps. A file
    /// of one list gives its list to the setup @p keys names first.
    ///
    /// @param file   The text the card holds, @p fileBytes 0 where the card holds no file. It may
    ///               be @p out, since the parse reads it whole before the write.
    /// @return       False where the file is broken, where the heap has no room for its parse or
    ///               where the text takes more than @p room.
    /// @note         libyaml takes its buffers from the heap for the parse.
    bool write(const char* file, size_t fileBytes, const ScoreKeys& keys, char* out, size_t room,
               size_t& bytes) const;

    /// Enters the scores or the times of a game's players and gets the place each made.
    ///
    /// A score above 0 or a time of at least 0 makes a place where the list has room or the value
    /// beats its last entry. An equal value stands below the one entered before it. The entries of
    /// this call are fresh and carry SKIPPED until name() names them. The earlier entries and the
    /// champions lose their mark.
    ///
    /// @param scores  The players' scores or times in their order. A list of times takes a value
    ///                below 0 as a player without a time.
    /// @param count   The players, up to PLAYERS.
    /// @param places  Set to each player's place, 1 to PLACES, or 0 where the value made none.
    void enter(const int64_t* scores, uint8_t count, uint8_t* places);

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

    /// Gets the best score or time, 0 for an empty list.
    int64_t best() const { return used == 0 ? 0 : entries[0].score; }

    /// Enters the players' values of a game in a champion category and gets whether one took the
    /// record.
    ///
    /// The highest value above 0 takes the record where the category has none or the value beats
    /// it. An equal value leaves the record to its holder, and of two players with the same value
    /// the earlier one counts. A record taken is fresh and carries SKIPPED until nameChampions()
    /// names it. A call after enter() enters the same game.
    ///
    /// @param title   The category's title, 1 to TITLE_CHARACTERS characters. A longer title and
    ///                a new title once CATEGORIES are kept change nothing.
    /// @param values  The players' values in their order.
    /// @param count   The players, up to PLAYERS.
    /// @return        True where a player took the record, false always for a list of times.
    bool enterChampion(const char* title, const int64_t* values, uint8_t count);

    /// Names every fresh record a player took.
    ///
    /// @param player  Counted from 0.
    /// @param name    A name as isName() takes it. Any other text leaves the records as they are.
    void nameChampions(uint8_t player, const char* name);

    /// Gets how many champion categories hold a record.
    uint8_t champions() const { return categories; }

    /// Gets a champion category's record.
    ///
    /// @param index  Counted from 0, below champions(). The categories keep the order in which
    ///               they first got a record.
    const Champion& champion(uint8_t index) const { return records[index]; }

private:
    /// Reads the list from a section of the tree that a parse filled, where it keeps its order.
    ///
    /// @param entriesKey  The name of the list of entries: scores in a file of one list, entries
    ///                    in a list under a key.
    void readSection(YamlTree::Id section, const char* entriesKey);

    /// Reads the champions from a section of the tree that a parse filled.
    void readChampions(YamlTree::Id section);

    /// Adds the list to a section of the tree that write() fills.
    bool writeSection(YamlTree::Id section, const char* entriesKey) const;

    /// Adds the champions to a section of the tree that write() fills.
    bool writeChampions(YamlTree::Id section) const;

    /// Gets the place a value takes: below every entry at least as good.
    uint8_t placeOf(int64_t value) const;

    /// Gets a category's index, CATEGORIES for a title without a record.
    uint8_t find(const char* title) const;

    Entry entries[PLACES];
    uint8_t used = 0;
    Champion records[CATEGORIES];
    uint8_t categories = 0;
    bool time = false;            // the list keeps times, the shortest first
    char setup[KEY_BYTES] = {};   // the key of the setup whose list it is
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
