// Leads the player through the host's screens around the games: the game choice after the boot
// film, the curtain and the launch card at a game's start, the menu at the right edge during a
// game with its question before the game ends, the status bulb and the toasts of failed devices,
// and the notice when the machine starts without its memory card. After a game they show Game
// over, ask every player for a name and show the game's high scores, which they keep on the card.
// The views draw, and the host screens decide which view shows and hand the game host the
// player's choice.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/config.h"
#include "components/file-system.h"
#include "components/screen.h"
#include "components/sounds.h"
#include "core/device-monitor.h"
#include "drivers/driver-base.h"
#include "drivers/storage-service.h"
#include "host/game-host.h"
#include "host/high-scores.h"
#include "host/screen-access.h"
#include "host/touch-calibration.h"
#include "logging/warning-list.h"
#include "host/views/edge-menu-view.h"
#include "host/views/game-views.h"
#include "host/views/games-view.h"
#include "host/views/machine-views.h"
#include "host/views/name-views.h"
#include "host/views/notice-view.h"
#include "host/views/settings-views.h"
#include "host/views/stage-views.h"
#include <stdint.h>

class HostScreens {
public:
    /// The most cards the game choice holds, a decision.
    static constexpr uint8_t MAX_GAMES = 8;
    /// The longest game id on the card with its end, a decision inside the storage's paths.
    static constexpr size_t ID_BYTES = 32;
    /// The room for one page of the card's listing of /games, a decision.
    static constexpr size_t LISTING_BYTES = 1024;
    static constexpr uint32_t CURTAIN_HOLD_MS = 200;   // a decision: the closed curtain's stand
    static constexpr uint32_t LAUNCH_MS = 1500;        // firmware model: t_launch_card
    /// The room for the question's line before a game ends, a decision.
    static constexpr size_t LINE_BYTES = 64;
    static constexpr uint32_t GAME_OVER_MS = 3000;    // firmware model: t_game_over
    static constexpr uint32_t NAME_IDLE_MS = 30000;   // firmware model: t_name_idle
    static constexpr uint8_t PLAY_AGAIN_S = 15;       // firmware model: t_play_again
    /// The room for a game's highscores.yml, a decision with room for five long names.
    static constexpr size_t SCORES_BYTES = 512;
    /// The room for names.yml, a decision with room for every known name.
    static constexpr size_t NAMES_FILE_BYTES = 1024;

    /// Which screen leads the player.
    enum class Stage : uint8_t {
        WAITING,       // the boot film plays
        LISTING,       // the card's games are being read
        NO_CARD,       // the notice that the card is missing
        CHOICE,        // the game choice
        CLOSING,       // the curtain closes before a game's start
        LAUNCHING,     // the launch card stands over the starting game
        PLAYING,       // a game runs
        ENDING,        // the question before the game ends
        RETURNING,     // the curtain closes before the game choice
        SETTINGS,      // Settings, reached from the game choice
        LEVELS,        // Sound or Lights, reached from Settings or from the menu during a game
        OPTIONS,       // Options, reached from Settings
        SERVICE,       // Service, reached from Settings
        CALIBRATING,   // the touch calibration, reached from Service
        RESTARTED,     // the notice that the machine restarted itself after a fault
        REPORT,        // the start report of the devices that failed at the start
        STATUS,        // the warning lights, reached from Settings, the menu or the start report
        WARNINGS,      // the warnings since the start, reached from the warning lights
        GAME_OVER,     // the players' scores once a game has ended
        CHOOSING,      // the known names for a player
        NAMING,        // the keyboard for a player's new name
        SAVING,        // every player has a name, and the game finishes its post-game phase
        HIGH_SCORES,   // the game's high scores with the countdown to Play again
    };

    /// Why the machine restarted itself before this start.
    enum class Restart : uint8_t {
        NONE,      // a power-up, or a restart the machine was asked for
        COIL,      // the watchdog found a coil on too long
        HANG,      // the watchdog found the firmware hung
        STOPPED,   // the watchdog restarted the machine without a note of the cause
        CRASH,     // the firmware crashed
    };

    /// The tiles of the warning lights, a device or two each.
    static constexpr uint8_t DEVICE_TILES = 11;

    /// The levels the player sets, in the order of the Sound and the Lights page.
    enum Level : uint8_t { MUSIC, EFFECTS, PLAYFIELD, AMBIENT, LEVELS_COUNT };

    /// Creates the screens of a game host.
    ///
    /// @param host    The game host the screens launch and stop the games through.
    /// @param card    The card's storage driver, whose fault tells that no card is in.
    /// @param config  The machine config, which holds the levels and the options the player sets.
    /// @param sounds  The sounds whose volumes the Sound page sets.
    /// @param touch   The touch driver, which the touch calibration reads and sets.
    HostScreens(GameHost& host, Screen& screen, FileSystem& files, const FaultSource& card,
                Config& config, Sounds& sounds, Touch& touch)
        : host(host), screen(screen), files(files), card(card), config(config), sounds(sounds),
          touch(touch) {}

    HostScreens(const HostScreens&) = delete;
    HostScreens& operator=(const HostScreens&) = delete;

    /// Reads the names and the high scores of every game the firmware carries from the card, and
    /// waits for them.
    ///
    /// A file the screens could not read stays as it is on the card, and the screens never write
    /// it. Without a card they read nothing and write nothing.
    ///
    /// @param games  The games the firmware carries, as the game host gets them.
    /// @param count  How many games @p games holds. The screens keep the lists of MAX_GAMES.
    /// @note         The main task calls it once at the start, right after the config's begin(),
    ///               while the heap still has room for libyaml's buffers.
    void loadSaved(Game* const* games, size_t count);

    /// Takes why the machine restarted itself, which the screens tell before the game choice.
    ///
    /// @note  The main task calls it before begin().
    void restarted(Restart cause) { restartCause = cause; }

    /// Builds the menu at the right edge and the curtain on the host's layer, both out of sight,
    /// and takes the levels and the options from the config.
    ///
    /// The lights take their brightness at once, and the sounds keep the volumes their
    /// configure() took from the same config. A mute the config keeps silences them at once.
    ///
    /// @note  The main task calls it once, after the screen's begin() and the host's begin().
    void begin();

    /// Moves the screens on: the first screen once the host is ready, the curtain's steps, the
    /// menu at the right edge, the status bulb and the toasts.
    ///
    /// @note  The main loop calls it once per pass, after the host's update().
    void update();

    /// Gets which screen leads the player.
    Stage stage() const { return current; }

    /// Gets whether the menu at the right edge is open.
    bool menuOpen() const { return menu.isOpen(); }

    /// Gets how many cards the game choice holds, the built-in game's first.
    uint8_t gameCount() const { return cardCount; }

    /// Gets a card of the game choice.
    ///
    /// @param index  The card, counted from 0, below gameCount().
    const GamesView::Game& gameCard(uint8_t index) const { return cards[index]; }

    /// Starts the game of a card, as Play on the game choice does.
    ///
    /// @param index  The card, counted from 0. A card whose game cannot start is left alone.
    void play(uint8_t index);

    /// Turns the game choice by one card, as a swipe does. Away from the game choice it does
    /// nothing.
    ///
    /// @param forward  True turns to the next card, false to the card before.
    void turn(bool forward);

    /// Answers the notice that shows: OK on the missing card, End game or Keep playing on the
    /// question before the game ends.
    ///
    /// @param primary  True for the right-hand button, false for the left-hand one.
    void answer(bool primary);

    /// Asks whether the running game ends, as End game in the menu does.
    void askToEnd();

    /// Opens Settings, as the gear on the game choice does.
    void openSettings();

    /// Opens Sound or Lights, as their tiles in Settings and their rows in the menu do. From the
    /// menu, the page stands over the running game.
    ///
    /// @param sound  True for Sound, false for Lights.
    void openLevels(bool sound);

    /// Opens Options, as its tile in Settings does.
    void openOptions();

    /// Opens Service, as its row in Settings does.
    void openService();

    /// Opens the warning lights, as the Status tile in Settings and the menu's Status row do. From
    /// the menu, the page stands over the running game.
    void openStatus();

    /// Opens the dialog of a failed device, as a press on its tile does. A device that works
    /// opens nothing.
    ///
    /// @param tile  Below DEVICE_TILES.
    void openTile(uint8_t tile);

    /// Opens the warnings, as their count in the warning lights' header does.
    void openWarnings();

    /// Gets what a device's tile shows: red where the device failed, green where its driver
    /// confirms it works, and the green ring otherwise.
    ///
    /// @param tile  Below DEVICE_TILES.
    controls::Light tileLight(uint8_t tile) const;

    /// Starts the touch calibration, as its row in Service does.
    void calibrate();

    /// Saves the lights adapter's rating in the config, as the adapter's dialog in Service does.
    /// The lighting takes it at the next start.
    ///
    /// @param amperes  ServiceView::SMALL_ADAPTER_A or ServiceView::LARGE_ADAPTER_A.
    void setAdapter(uint8_t amperes);

    /// Leaves the page that shows, as its Back does: a level's page for Settings or the game,
    /// Options and Service for Settings, the touch calibration for Service, the warnings for the
    /// warning lights, the warning lights for where they were opened from, and Settings for the
    /// game choice.
    void back();

    /// Sets a level, as its slider does, and saves it in the config.
    ///
    /// @param level    The level.
    /// @param percent  From 0 to 100. A value outside counts as the nearer end.
    void setLevel(Level level, int32_t percent);

    /// Gets a level the player set, from 0 to 100.
    int32_t level(Level which) const { return levels[which]; }

    /// Turns an option on or off, as its switch on Options does, and saves it in the config.
    ///
    /// @param option  OptionsView::ANIMATED or OptionsView::BOOT_FILM.
    void setOption(uint8_t option, bool on);

    /// Leads from Game over to the first player's name, as a tap on Game over does.
    void goOn();

    /// Takes a known name for the player the name entry asks, as a press on the name does.
    ///
    /// @param index  The name's place on the page, counted from 0.
    void chooseName(uint8_t index);

    /// Opens the keyboard for a new name, as Other name does.
    void otherName();

    /// Takes a new name for the player the name entry asks, as OK on the keyboard does.
    ///
    /// @param name  The letters typed. A text isName() refuses counts as Skip.
    void enterName(const char* name);

    /// Leaves the player the name entry asks without a name, as Skip does. A score that made the
    /// list stands there under HighScoreList::SKIPPED.
    void skipName();

    /// Leaves the high scores, as Play again and Games do.
    ///
    /// @param again  True starts the same game again, false shows the game choice.
    void afterScores(bool again);

    /// Gets the high scores of the game that started last.
    const HighScoreList& highScores() const { return scores; }

    /// Gets the names the players have entered.
    const KnownNames& knownNames() const { return names; }

    /// Gets the player the name entry asks, counted from 0.
    uint8_t namedPlayer() const { return asking; }

    /// Mutes the sound or lets it sound again at its levels, as the menu's mute button does. The
    /// levels stay as they are.
    ///
    /// The config keeps the mute as host.muted, so a later start begins muted as well.
    void toggleMute();

    /// Gets whether the sound is muted.
    bool muted() const { return mute; }

private:
    /// Reads the next page of the card's listing of /games, or takes the page that has landed.
    void list();

    /// Fills the cards: the firmware's games first, then the games the card holds beside them.
    void fillCards();

    /// Shows the game choice on the host's layer.
    void showChoice();

    /// Closes the curtain over the screen and names @p where on its plaque.
    void closeCurtain(const char* where, Stage next);

    /// Takes the step behind the closed curtain and opens it.
    void behindCurtain();

    /// Follows a finger at the right edge with the menu.
    void followEdge();

    /// Shows a toast for every device that failed or works again since the last pass.
    void noteFaults();

    /// Gets whether any device has failed.
    bool anyFailed() const;

    /// Hands the sounds the volumes, silent while muted and the music lower under the game
    /// choice.
    void applyVolumes();

    /// Starts the game choice's music, or forgets it once the host's switch of games has ended it.
    void theme(bool on);

    /// Plays the effects' sample once the effects' level has rested for SAMPLE_REST_MS, so a
    /// drag along the slider ends in one whole sample.
    void preview();

    /// Writes the levels into the texts of Settings and the menu, and hands the menu its rows.
    void showLevels();

    /// Marks the config for a save, which update() starts once the last save has ended.
    void save();

    /// Builds Settings on the host's layer.
    void showSettings();

    static void settingsPressed(uint8_t action, int32_t value, void* context);
    static void levelsPressed(uint8_t action, int32_t value, void* context);
    static void optionsPressed(uint8_t action, int32_t value, void* context);
    static void servicePressed(uint8_t action, int32_t value, void* context);
    static void calibratePressed(uint8_t action, int32_t value, void* context);

    /// Hands the touch calibration the controller's reading, and moves the mark or ends the
    /// calibration as it goes on.
    void followCalibration();

    /// Takes the edges the calibration worked out into the touch driver and the config, then
    /// shows Service again.
    void endCalibration();

    /// Shows the notice of a restart after a fault.
    void showRestart();

    /// Shows the start report where a device failed at the start, and gets whether it did.
    bool showReport();

    /// Leads on from the listing to the game choice, or starts the single game at once.
    void proceed();

    /// Builds the warning lights over what @p beneath shows.
    void showStatus(Stage beneath);

    /// Gets how many tiles show a failed device.
    uint8_t failedTiles() const;

    /// Gets whether a tile's device has failed.
    bool tileFailed(uint8_t tile) const;

    static void lightsPressed(uint8_t action, int32_t value, void* context);
    static void warningsPressed(uint8_t action, int32_t value, void* context);
    static void faultPressed(uint8_t action, int32_t value, void* context);

    /// Takes the game that has ended into its high scores and shows Game over.
    void startPostGame();

    /// Asks the next player for a name, or saves the names once every player has one.
    void askName();

    /// Takes a player's name, or nullptr for Skip, and asks the next player.
    void named(const char* name);

    /// Saves the high scores and the names, and waits for the game to finish its post-game.
    void finishNames();

    /// Stops the game and shows its high scores.
    void showHighScores();

    /// Takes the high scores loadSaved() read for a game.
    void loadScores(const Game& game);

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

    static void gamesPressed(uint8_t action, int32_t value, void* context);

    /// Runs the host's lights along the turn of the game choice that brought @p shown into the
    /// middle: up for the next card, down for the card before.
    void turned(uint8_t shown);
    static void noticePressed(uint8_t action, int32_t value, void* context);
    static void menuChosen(EdgeMenuView::Item item, void* context);

    GameHost& host;
    Screen& screen;
    FileSystem& files;
    const FaultSource& card;
    Config& config;
    Sounds& sounds;
    Touch& touch;
    TouchCalibration calibration;
    Restart restartCause = Restart::NONE;
    bool reported = false;                   // the start report has had its turn
    Stage statusBeneath = Stage::SETTINGS;   // where the warning lights lead back to
    char statusText[LINE_BYTES] = {};
    char warningsText[LINE_BYTES] = {};
    WarningEntry shownWarnings[WarningList::ENTRIES];
    char shownSources[WarningList::ENTRIES][ID_BYTES] = {};
    bool markHeld = false;   // the calibration's mark shows that the finger held it
    char firmwareText[LINE_BYTES] = {};
    int32_t levels[LEVELS_COUNT] = {};   // from 0 to 100
    bool mute = false;
    bool savePending = false;          // a level or an option changed since the last save started
    bool levelsSound = true;           // the level's page shows Sound, otherwise Lights
    bool themePlaying = false;         // the game choice's music plays
    bool sampleDue = false;            // the effects' level changed since its sample last played
    uint32_t sampleMs = 0;             // millis() when the effects' level changed last
    Stage beneath = Stage::SETTINGS;   // where the level's page leads back to
    char soundText[LINE_BYTES] = {};
    char lightsText[LINE_BYTES] = {};
    Stage current = Stage::WAITING;
    uint32_t stageMs = 0;       // millis() when the stage began
    Game* starting = nullptr;   // the game the curtain closes for
    GamesView::Game cards[MAX_GAMES];
    Game* cardGame[MAX_GAMES] = {};   // the firmware's game of each card, nullptr for one it lacks
    uint8_t cardCount = 0;
    uint8_t shownCard = 0;                // the card in the middle of the game choice
    char ids[MAX_GAMES][ID_BYTES] = {};   // the card's game ids, in capitals
    char listing[LISTING_BYTES] = {};
    FileWriter directory;
    FileRequest request;
    uint32_t listed = 0;   // the entries of /games read so far
    bool failedBefore[size_t(Device::COUNT)] = {};
    ScreenAccess::Edge lastEdge = ScreenAccess::Edge::NONE;
    char endTitle[LINE_BYTES] = {};   // "END <name>?"
    char endLine[LINE_BYTES] = {};
    GamesView games;
    LaunchCardView launchCard;
    CurtainView curtain;
    NoticeView notice;
    SettingsView settingsPage;
    LevelsView levelsPage;
    OptionsView optionsPage;
    ServiceView servicePage;
    CalibrateTouchView calibratePage;
    WarningLightsView lightsPage;
    WarningsView warningsPage;
    NoticeView faultDialog;
    StatusView status;
    ToastView toast;
    EdgeMenuView menu;
    HighScoreList scores;             // the high scores of the game that started last
    HighScoreList lists[MAX_GAMES];   // the high scores of each game loadSaved() took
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
    char scoresText[SCORES_BYTES] = {};
    char namesText[NAMES_FILE_BYTES] = {};
    Game* ended = nullptr;   // the game whose post-game the screens lead through
    uint8_t players = 0;     // its players
    uint8_t asking = 0;      // the player the name entry asks, counted from 0
    int32_t endScores[HighScoreList::PLAYERS] = {};
    uint8_t places[HighScoreList::PLAYERS] = {};   // each player's place, 0 for none
    const char* choices[KnownNames::CHOICES] = {};
    uint8_t choiceCount = 0;
    uint8_t secondsShown = 0;   // the countdown's seconds Play again shows
    char gameName[LINE_BYTES] = {};
    char othersText[LINE_BYTES] = {};
    GameOverView gameOver;
    ChooseNameView choosePage;
    NameView namePage;
    HighScoresView scoresPage;
};
