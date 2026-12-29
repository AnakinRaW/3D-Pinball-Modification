// A game of the machine, which the host runs through its phases: Stopped, Intro, Play and
// Post-game. The game holds the rules of play and reaches the playfield through the components the
// host hands it in start(). GAMES lists the games the firmware carries.
//
// Design: docs/firmware/game-abstraction.md, A game.
#pragma once
#include "components/file-report.h"
#include "game/machine.h"
#include "game/machine-parts.h"
#include "game/pinball-event.h"
#include "game/score-kind.h"
#include <stddef.h>
#include <stdint.h>

struct GameDefinition;
class CardWait;
class FileSystem;

/// A setting of a game as the host's page shows it.
struct GameSetting {
    const char* name = nullptr;
    const char* label = nullptr;
    int32_t min = 0;   // a number's range, the options' numbers for options
    int32_t max = 0;
    int32_t start = 0;                      // the default, an option's number for options
    const char* const* options = nullptr;   // the options' names, nullptr for a number
};

/// An option of a game as the setup page shows it: a mode the player picks before the game.
struct GameOption {
    const char* name = nullptr;
    const char* label = nullptr;
    uint8_t choices = 0;   // from 2 to 4
    uint8_t start = 0;     // the choice the game starts with, counted from 0
};

/// A choice of an option as the setup page shows it.
struct GameChoice {
    const char* name = nullptr;
    const char* label = nullptr;   // in capitals
    const char* about = nullptr;   // one sentence, nullptr for none
};

/// A value a game keeps across its games, as the host's page of its statistics shows it.
struct GameStat {
    const char* title = "";   // such as "Games played"
    int64_t value = 0;
};

class Game {
public:
    /// The most players a game takes.
    static constexpr uint8_t MAX_PLAYERS = 4;   // game-abstraction.md: at most four players

    virtual ~Game() = default;

    /// Gets the game's directory on the card, "a" for /games/a.
    virtual const char* id() const = 0;

    /// Gets the name the player sees.
    virtual const char* title() const = 0;

    /// Gets the picture the game's card in the game choice shows.
    ///
    /// The default has none, and the card shows the title alone.
    ///
    /// @return  The picture's path inside the game's directory, nullptr for none.
    virtual const char* cover() const { return nullptr; }

    /// Gets how many players play.
    ///
    /// @return  From 1 to MAX_PLAYERS.
    /// @note    The host reads it after every pass of the main loop while the game runs.
    virtual uint8_t players() const = 0;

    /// Gets how many balls the drain's store has to hold before Play begins.
    ///
    /// The default is one ball, which a game without a multiball needs.
    ///
    /// @note  The host reads it in every pass of the main loop while the game's intro runs.
    virtual uint8_t ballsNeeded() const { return 1; }

    /// Gets the player whose turn it is.
    ///
    /// The default is the first player.
    ///
    /// @return  Counted from 0, below players().
    virtual uint8_t currentPlayer() const { return 0; }

    /// Gets whether a further player may join the game now.
    ///
    /// The default lets no player join. A game that takes several players lets one join while
    /// the first player plays the first ball and fewer than MAX_PLAYERS play.
    virtual bool joinable() const { return false; }

    /// Adds a player to the game, as the start button of a pinball machine does during the first
    /// ball.
    ///
    /// The default adds none.
    ///
    /// @return  True where the player joined, false where joinable() was false.
    virtual bool addPlayer() { return false; }

    /// Gets the names of the values the game's slides show in braces, such as "score" for
    /// "{score}".
    ///
    /// The default has none.
    ///
    /// @param count  Takes how many names there are.
    /// @return       The names, nullptr for none.
    virtual const char* const* slideValues(size_t& count) const {
        count = 0;
        return nullptr;
    }

    /// Gets a player's score.
    ///
    /// @param player  The player, counted from 0, below players().
    /// @note          The host reads it after every pass of the main loop while the game runs.
    virtual int64_t score(uint8_t player) const = 0;

    /// Gets how many champion categories the game keeps, such as the most sea lion shots of one
    /// game.
    ///
    /// The default has none.
    virtual uint8_t champions() const { return 0; }

    /// Gets a champion category's title, such as "Sea Lion Spinner".
    ///
    /// @param category  Counted from 0, below champions().
    virtual const char* championTitle(uint8_t category) const {
        (void)category;
        return "";
    }

    /// Gets a player's value in a champion category, such as the sea lion shots the player made.
    ///
    /// @param category  Counted from 0, below champions().
    /// @param player    Counted from 0, below players().
    /// @note            The host reads it once Play ends.
    virtual int64_t championValue(uint8_t category, uint8_t player) const {
        (void)category;
        (void)player;
        return 0;
    }

    /// Checks the game against the machine before the host lists it, such as the names its rules
    /// give the lamps.
    ///
    /// The default finds nothing. A game checks itself once, and a later call gives the first
    /// result.
    ///
    /// @return  False where the game holds a mistake. The host then never starts it.
    /// @note    The host calls it in begin(), after the components' begin().
    virtual bool check(Machine& machine) {
        (void)machine;
        return true;
    }

    /// Gets the first mistake check() found, with its place.
    ///
    /// @return  nullptr where the game holds none or was not checked.
    virtual const FileProblem* mistake() const { return nullptr; }

    /// Gets how many settings the game offers on its page of the host's settings.
    virtual uint8_t settingCount() const { return 0; }

    /// Gets a setting the host shows.
    ///
    /// @param i  Counted from 0, below settingCount().
    /// @return   False where @p i is past the settings.
    virtual bool setting(uint8_t i, GameSetting& out) const {
        (void)i;
        (void)out;
        return false;
    }

    /// Gets a setting's value, an option's number for a setting with options.
    virtual int32_t settingValue(uint8_t i) const {
        (void)i;
        return 0;
    }

    /// Changes a setting's value for the games to come, until readSettings() or a restart.
    ///
    /// @return  False where @p i is past the settings or @p value outside its range.
    virtual bool changeSetting(uint8_t i, int32_t value) {
        (void)i;
        (void)value;
        return false;
    }

    /// Reads the settings' values and the picked choices from the game's directory on the card.
    ///
    /// @param wait  Runs while the file waits for the card.
    /// @return      False where the card cannot read them, which leaves the defaults.
    /// @note        The main loop, while no game runs, since it waits for the card.
    virtual bool readSettings(const FileSystem& files, CardWait* wait) {
        (void)files;
        (void)wait;
        return true;
    }

    /// Writes the settings' values and the picked choices into the game's directory on the card.
    ///
    /// @return  False where the card cannot write them.
    /// @note    The main loop, while no game runs, since it waits for the card.
    virtual bool writeSettings(const FileSystem& files, CardWait* wait) {
        (void)files;
        (void)wait;
        return true;
    }

    /// Gets how many options the setup page offers.
    virtual uint8_t optionCount() const { return 0; }

    /// Gets an option the setup page shows.
    ///
    /// @param i  Counted from 0, below optionCount().
    /// @return   False where @p i is past the options.
    virtual bool option(uint8_t i, GameOption& out) const {
        (void)i;
        (void)out;
        return false;
    }

    /// Gets a choice of an option.
    ///
    /// @return  False where @p option or @p choice is past the game's.
    virtual bool choice(uint8_t option, uint8_t choice, GameChoice& out) const {
        (void)option;
        (void)choice;
        (void)out;
        return false;
    }

    /// Gets the picked choice of an option, counted from 0.
    virtual uint8_t pick(uint8_t option) const {
        (void)option;
        return 0;
    }

    /// Picks a choice of an option for the games to come, until readSettings() or a restart.
    /// writeSettings() keeps it with the settings.
    ///
    /// @return  False where @p option or @p choice is past the game's.
    virtual bool changePick(uint8_t option, uint8_t choice) {
        (void)option;
        (void)choice;
        return false;
    }

    /// Gets the list of high scores the picked setup keeps.
    virtual ScoreKind scoreKind() const { return ScoreKind::SCORE; }

    /// The room for the key of a list of high scores with its end.
    static constexpr size_t SCORES_KEY_BYTES = 96;   // a decision: three choices, three settings

    /// Gets the key of the list of high scores a setup keeps: the picked choices of the options
    /// that split the lists in their order, then the values of the settings that split them, such
    /// as "challenge.hard rounds=3".
    ///
    /// @param out       Takes the key, empty for a game whose setups share one list.
    /// @param defaults  True gets the key of the setup the game starts with, its first picks and
    ///                  the defaults of its settings, false the key of the picked setup.
    virtual void scoresKey(char (&out)[SCORES_KEY_BYTES], bool defaults) const {
        (void)defaults;
        out[0] = '\0';
    }

    /// Gets whether a setup of the game keeps a list of high scores under a key.
    virtual bool keepsScores(const char* key) const { return key[0] == '\0'; }

    /// The time of a player who has not reached the goal.
    static constexpr uint32_t NO_TIME = UINT32_MAX;

    /// Gets the time a player took to reach the goal of the game, in milliseconds.
    ///
    /// @return  NO_TIME where the player has not reached it or the game names no goal.
    virtual uint32_t time(uint8_t player) const {
        (void)player;
        return NO_TIME;
    }

    /// Gets whether a line of the rule card shows for the picked options.
    virtual bool showsCardLine(uint8_t line) const {
        (void)line;
        return true;
    }

    /// Gets how many values the page of the game's statistics shows, after readStats().
    virtual uint8_t statCount() const { return 0; }

    /// Gets a value the page of the game's statistics shows.
    ///
    /// @param i  Counted from 0, below statCount().
    /// @return   False where @p i is past the values.
    virtual bool stat(uint8_t i, GameStat& out) const {
        (void)i;
        (void)out;
        return false;
    }

    /// Reads the values the game keeps across its games from its directory on the card.
    ///
    /// @param wait  Runs while the file waits for the card.
    /// @return      False where the card cannot read them, which leaves the start values.
    /// @note        The main loop, while no game runs, since it waits for the card.
    virtual bool readStats(const FileSystem& files, CardWait* wait) {
        (void)files;
        (void)wait;
        return true;
    }

    /// Returns the values the game keeps across its games to their start values and removes
    /// their file from the game's directory on the card.
    ///
    /// @param wait  Runs while the file waits for the card.
    /// @return      False where the card keeps the file.
    /// @note        The main loop, while no game runs, since it waits for the card.
    virtual bool resetStats(const FileSystem& files, CardWait* wait) {
        (void)files;
        (void)wait;
        return true;
    }

    /// Gets the rules the game runs: its variables, its modes with their handlers and its objects,
    /// and the lines of its rule card.
    ///
    /// @return  nullptr for a game that keeps no definition, such as a game written as a class, and
    ///          for a game of the card while another game of the card is bound.
    virtual const GameDefinition* rules() const { return nullptr; }

    /// Gets the parts of the machine the game cannot do without, none unless the game names some.
    virtual MachineParts needs() const { return {}; }

    /// Gets how many balls each player plays, as the rule card names them.
    ///
    /// @return  0 where rules() gives nothing.
    virtual uint8_t ballsEach() const { return 0; }

    /// Makes rules() and ballsEach() give the game's rules, with the balls its settings on the card
    /// give.
    ///
    /// @param wait  Runs while the files wait for the card.
    /// @return      False where the game's files no longer read, which leaves rules() empty.
    /// @note        The main loop, while no game runs, since it waits for the card.
    virtual bool readRules(const FileSystem& files, CardWait* wait) {
        (void)files;
        (void)wait;
        return true;
    }

    /// Takes the seed the game's draws start from at its next start(), so a replay draws the same
    /// numbers.
    ///
    /// The default draws nothing. A game that draws and gets no seed draws a seed at its start.
    virtual void seed(uint32_t value) { (void)value; }

    /// Starts a new game, from Stopped to Intro.
    ///
    /// The game sets itself up afresh and runs its intro through update().
    ///
    /// @param machine  The components the game reaches the playfield through. It stays valid until
    ///                 stop().
    virtual void start(Machine& machine) = 0;

    /// Begins play, from Intro to Play.
    ///
    /// @note  The host calls it once done() returned true in Intro.
    virtual void play() = 0;

    /// Ends play, from Play to Post-game, where the game shows its score.
    ///
    /// A game that saves data writes it to the card here, since it writes nothing during Play.
    ///
    /// @note  The host calls it once done() returned true in Play.
    virtual void end() = 0;

    /// Stops the game from any phase. The game then gets no call until the next start().
    virtual void stop() = 0;

    /// Handles a pinball event of a component, or an event of a service the host passes on.
    ///
    /// @note  The host calls it in every phase but Stopped. It returns once its work is done.
    virtual void event(const PinballEvent& e) = 0;

    /// Runs the game's timed work.
    ///
    /// @param now  The time of this pass, as nowUs() gives it.
    /// @note       The host calls it once per pass of the main loop, in every phase but Stopped,
    ///             after the components' update(). It returns once its work is done.
    virtual void update(uint32_t now) = 0;

    /// Gets whether the current phase is done.
    ///
    /// Intro is done once the game has set itself up, Play once the last ball has drained, and
    /// Post-game once the game has shown its score.
    virtual bool done() const = 0;
};

/// The games the firmware carries, as game/games.cpp lists them. The first is the built-in game,
/// which runs without a card and leads the game choice.
extern Game* const GAMES[];

/// How many games GAMES holds, at least 1.
extern const size_t GAME_COUNT;
