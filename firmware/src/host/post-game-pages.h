// Leads the players through the pages after a game: Game over with their scores, a name for every
// player, either a known one or one typed on the keyboard, and the game's high scores with the
// countdown to Play again. The pages keep the high scores and the names on the card.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/file-system.h"
#include "drivers/driver-base.h"
#include "host/game-host.h"
#include "host/high-scores.h"
#include "host/setup-texts.h"
#include "host/host-stage.h"
#include "host/views/post-game/choose-name-view.h"
#include "host/views/post-game/high-scores-view.h"
#include "host/views/post-game/name-view.h"
#include "host/views/post-game/game-over-view.h"
#include <lvgl.h>
#include <stddef.h>
#include <stdint.h>

class PostGamePages {
public:
    /// The most games whose high scores the pages keep, a decision.
    static constexpr uint8_t MAX_GAMES = 8;
    /// The longest game id on the card with its end, a decision inside the storage's paths.
    static constexpr size_t ID_BYTES = 32;
    static constexpr size_t LINE_BYTES = 64;          // a decision: a line of text a page shows
    static constexpr uint32_t GAME_OVER_MS = 3000;    // firmware model: t_game_over
    static constexpr uint32_t NAME_IDLE_MS = 30000;   // firmware model: t_name_idle
    static constexpr uint8_t PLAY_AGAIN_S = 15;       // firmware model: t_play_again
    /// The room for a game's highscores.yml, a decision with room for every list a game keeps,
    /// each with five long names and the champions with long titles.
    static constexpr size_t SCORES_BYTES = 12288;
    /// The room for names.yml, a decision with room for every known name.
    static constexpr size_t NAMES_FILE_BYTES = 1024;

    /// Runs when the players leave the high scores.
    ///
    /// @param again  True for Play again, false for the game choice.
    using Leave = void (*)(bool again, void* context);

    /// Creates the pages of a game host.
    ///
    /// @param card   The card's storage driver, whose fault tells that no card is in.
    /// @param leave  Runs when the players leave the high scores.
    PostGamePages(GameHost& host, FileSystem& files, const FaultSource& card, Leave leave,
                  void* context);

    PostGamePages(const PostGamePages&) = delete;
    PostGamePages& operator=(const PostGamePages&) = delete;

    /// Takes the layer the pages build into and the object that stays over every page.
    ///
    /// @param above  Raised over each page that opens, such as the curtain.
    void begin(lv_obj_t* layer, lv_obj_t* above);

    /// Reads the names and the high scores of every game the firmware carries from the card, and
    /// waits for them.
    ///
    /// A file the pages could not read stays as it is on the card, and the pages never write it.
    /// Without a card they read nothing and write nothing.
    ///
    /// @param games  The games the firmware carries, as the game host gets them.
    /// @param count  How many games @p games holds. The pages keep the lists of MAX_GAMES.
    /// @note         Call it once at the start, while the heap still has room for libyaml's
    ///               buffers. It waits for the card.
    void loadSaved(Game* const* games, size_t count);

    /// Takes the list of high scores the picked setup of a game keeps, as the list of the game
    /// that starts.
    ///
    /// The list loadSaved() read serves where it is the setup's. Any other list is read from the
    /// card and waited for, and a game that keeps it in memory keeps it there in place of the
    /// list it had.
    ///
    /// @note  The main loop, since it may wait for the card.
    void loadScores(const Game& game);

    /// Gets the best score loadSaved() read for a game, 0 for a game it did not read.
    int64_t bestOf(const Game& game) const;

    /// Gets the high scores with the champions of a game's picked setup, as the page of its
    /// statistics shows them.
    ///
    /// A list the pages keep in memory serves where it is the setup's. Any other list is read
    /// from the card and waited for.
    ///
    /// @param out  Takes the list, empty where the card holds none or cannot read it.
    /// @return     False where the card cannot read the list.
    /// @note       The main loop, while no game runs, since it may wait for the card.
    bool scoresOf(const Game& game, HighScoreList& out);
    /// Gets a list of a game's high scores by its key, as scoresOf() gets the list of the picked
    /// setup.
    ///
    /// @param key   The list's key, as Game::scoresKey() writes it.
    /// @param time  The list keeps times.
    /// @param out   Takes the list, empty where the card holds none or cannot read it.
    /// @return      False where the card cannot read the list.
    /// @note        The main loop, while no game runs, since it may wait for the card.
    bool scoresOf(const Game& game, const char* key, bool time, HighScoreList& out);
    /// Gets the lists a game's highscores.yml holds under a key the game still keeps, in the
    /// file's order, and waits for the card.
    ///
    /// @param out  Takes the lists, at most @p room.
    /// @return     How many lists @p out took, 0 without a card, for a missing or broken file.
    /// @note       The main loop, while no game runs, since it waits for the card.
    uint8_t listsOf(const Game& game, HighScoreList::Listed* out, uint8_t room);

    /// Empties every list of a game's high scores with its champions and removes its
    /// highscores.yml from the card. The names the players entered stay.
    ///
    /// @return  False where the card keeps the file. The list is empty until power-off either way.
    /// @note    The main loop, while no game runs, since it waits for the card.
    bool resetScores(const Game& game);

    /// Takes the game that has ended into the list its setup keeps and shows Game over.
    ///
    /// A list of times takes each player's time to the goal and no champions. A setup that keeps
    /// no list asks for no names: its Game over offers Games and Play again with the countdown to
    /// Play again.
    void start();

    /// Gets whether the pages lead the players. They stop at Play again and at Games.
    bool active() const { return leading; }

    /// Gets the page that shows while the pages lead the players.
    HostStage stage() const { return step; }

    /// Moves the pages on: Game over's wait, the wait for a name, the wait for the game's
    /// post-game phase and the countdown to Play again, on the high scores or on Game over of a
    /// setup without a list.
    void update();

    /// Closes every page.
    void close();

    /// Leads from Game over to the first player's name, as a tap on Game over does. Game over of a
    /// setup without a list stays.
    void goOn();

    /// Takes a known name for the player the name entry asks.
    ///
    /// @param index  The name's place on the page, counted from 0.
    void chooseName(uint8_t index);

    /// Opens the keyboard for a new name, as Other name does.
    void otherName();

    /// Takes a new name for the player the name entry asks.
    ///
    /// @param name  The letters typed. A text isName() refuses counts as Skip.
    void enterName(const char* name);

    /// Leaves the player the name entry asks without a name. A score that made the list stands
    /// there under HighScoreList::SKIPPED.
    void skipName();

    /// Shows the champions in place of the list on the high scores, or the list again, as the
    /// tabs do, and starts the countdown to Play again anew.
    ///
    /// @note  Outside the high scores it does nothing. A list without champions keeps the list.
    void showChampions(bool champions);

    /// Gets whether the high scores show the champions in place of the list.
    bool championsShown() const { return scoresPage.championsShown(); }

    /// Leaves the high scores, or Game over of a setup without a list, as Play again and Games do.
    ///
    /// @param again  True starts the same game again, false shows the game choice.
    void afterScores(bool again);

    /// Gets the high scores of the game that started last.
    const HighScoreList& highScores() const { return scores; }

    /// Gets the names the players have entered.
    const KnownNames& knownNames() const { return names; }

    /// Gets the player the name entry asks, counted from 0.
    uint8_t namedPlayer() const { return asking; }

    /// Gets the game whose post-game the pages lead through, nullptr before the first.
    Game* endedGame() const { return ended; }

private:
    /// Builds a page's view and raises the object above the pages.
    void shown(HostStage stage);

    /// Asks the next player for a name, or saves the names once every player has one.
    void askName();

    /// Gets whose name the name entry asks for.
    NameFor asked() const;

    /// Gets whether a player before the one asked took a name in this game.
    bool takenBefore(const char* name) const;

    /// Takes a player's name, or nullptr for Skip, and asks the next player.
    void named(const char* name);

    /// Saves the high scores and the names, and waits for the game to finish its post-game.
    void finishNames();

    /// Stops the game and shows its high scores.
    void showHighScores();
    /// Counts down to Play again from the time @p elapsed since the page showed, and plays again
    /// at its end.
    void countDown(uint32_t elapsed);

    /// Reads a game's list of the picked setup from the card into @p out, which clear() has set
    /// to the setup, and waits for it.
    ///
    /// @return  False where the card fails the read, the file takes more than SCORES_BYTES or it
    ///          is broken, so the file stays as it is.
    bool readList(const Game& game, const char* path, HighScoreList& out);

    /// Reads a file of the card whole and waits for it.
    ///
    /// @param bytes  Set to the file's length, 0 for a missing file.
    /// @return       False where the card fails the read or the file takes more than @p room.
    bool readWhole(const char* path, char* text, size_t room, size_t& bytes);

    /// Gets whether a file's text read, and writes a warning where it did not.
    static bool taken(const char* path, FileRead result);

    /// Replaces a file of the card with @p bytes of @p text, unless @p r is still busy.
    void writeFile(const char* path, const char* text, size_t bytes, FileRequest& r);

    static void overPressed(uint8_t action, int32_t value, void* context);
    static void choosePressed(uint8_t action, int32_t value, void* context);
    static void namePressed(uint8_t action, int32_t value, void* context);
    static void scoresPressed(uint8_t action, int32_t value, void* context);

    GameHost& host;
    FileSystem& files;
    const FaultSource& card;
    Leave leave;
    void* context;
    lv_obj_t* layer = nullptr;
    lv_obj_t* above = nullptr;
    bool leading = false;
    HostStage step = HostStage::GAME_OVER;
    uint32_t stepMs = 0;    // millis() when the page showed, or the last key was typed
    HighScoreList scores;   // the high scores of the game that started last
    ScoreKind scoresKind = ScoreKind::SCORE;   // the list its setup keeps
    bool scoresKnown = false;         // its list read from the card, so it may be written there
    HighScoreList lists[MAX_GAMES];   // the list of each game loadSaved() took, for its setup
    bool listKnown[MAX_GAMES] = {};   // the list read from the card, so it may be written there
    Game* const* savedGames = nullptr;
    uint8_t savedCount = 0;
    uint8_t listIndex = MAX_GAMES;   // the list scores came from, MAX_GAMES for none
    KnownNames names;
    bool namesKnown = false;        // names.yml read from the card, so it may be written there
    char scoresId[ID_BYTES] = {};   // the game whose high scores scores holds
    char scoresPath[FILE_PATH_BYTES] = {};
    FileRequest scoresRequest;
    FileRequest namesRequest;
    char namesText[NAMES_FILE_BYTES] = {};
    Game* ended = nullptr;   // the game whose post-game the pages lead through
    uint8_t players = 0;     // its players
    uint8_t asking = 0;      // the player the name entry asks, counted from 0
    int64_t endScores[HighScoreList::PLAYERS] = {};
    uint32_t endTimes[HighScoreList::PLAYERS] = {};   // each player's time, Game::NO_TIME for none
    uint8_t places[HighScoreList::PLAYERS] = {};      // each player's place, 0 for none
    char given[HighScoreList::PLAYERS][NAME_BYTES] = {};   // each name taken, "" for a skip
    const char* choices[KnownNames::CHOICES] = {};
    uint8_t choiceCount = 0;
    uint8_t secondsShown = 0;   // the countdown's seconds Play again shows
    char gameName[LINE_BYTES] = {};
    char othersText[LINE_BYTES] = {};
    char listText[setupTexts::TEXT_BYTES] = {};   // the name of the list the game played for
    GameOverView gameOver;
    ChooseNameView choosePage;
    NameView namePage;
    HighScoresView scoresPage;
};
