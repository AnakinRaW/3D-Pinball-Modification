// Leads the player through the host's screens around the games: the game choice after the boot
// film, the curtain and the launch card at a game's start, the menu at the right edge during a
// game with its question before the game ends, the status bulb and the toasts of failed devices,
// and the notice when the machine starts without its memory card. The pages of the settings open
// on a page stack, and the pages after a game lead the players to their names and the high scores.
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
#include "host/device-tiles.h"
#include "host/game-pages.h"
#include "host/game-host.h"
#include "host/high-scores.h"
#include "host/host-stage.h"
#include "host/page-stack.h"
#include "host/post-game-pages.h"
#include "host/screen-access.h"
#include "host/settings-pages.h"
#include "host/setup-texts.h"
#include "host/views/in-game/edge-menu-view.h"
#include "host/views/in-game/balls-view.h"
#include "host/views/in-game/shake-view.h"
#include "host/views/in-game/status-view.h"
#include "host/views/in-game/toast-view.h"
#include "host/views/games-view.h"
#include "host/views/notice-view.h"
#include "host/views/stage/curtain-view.h"
#include "host/views/stage/launch-card-view.h"
#include <stdint.h>

class HostScreens {
public:
    /// The most cards the game choice holds, a decision.
    static constexpr uint8_t MAX_GAMES = PostGamePages::MAX_GAMES;
    /// The longest game id on the card with its end, a decision inside the storage's paths.
    static constexpr size_t ID_BYTES = PostGamePages::ID_BYTES;
    /// The room for one page of the card's listing of /games, a decision.
    static constexpr size_t LISTING_BYTES = 1024;
    static constexpr uint32_t CURTAIN_HOLD_MS = 200;   // a decision: the closed curtain's stand
    static constexpr uint32_t LAUNCH_MS = 1500;        // firmware model: t_launch_card
    /// The room for the question's line before a game ends, a decision.
    static constexpr size_t LINE_BYTES = 64;
    /// The room for a list of the machine's parts, which every part's name fits.
    static constexpr size_t PARTS_BYTES = 64;
    static constexpr uint32_t GAME_OVER_MS = PostGamePages::GAME_OVER_MS;
    static constexpr uint32_t NAME_IDLE_MS = PostGamePages::NAME_IDLE_MS;
    static constexpr uint8_t PLAY_AGAIN_S = PostGamePages::PLAY_AGAIN_S;

    /// Which screen leads the player.
    using Stage = HostStage;

    /// Why the machine restarted itself before this start.
    enum class Restart : uint8_t {
        NONE,      // a power-up, or a restart the machine was asked for
        COIL,      // the watchdog found a coil on too long
        HANG,      // the watchdog found the firmware hung
        STOPPED,   // the watchdog restarted the machine without a note of the cause
        CRASH,     // the firmware crashed
    };

    /// The tiles of the warning lights, a device or two each.
    static constexpr uint8_t DEVICE_TILES = deviceTiles::COUNT;

    /// The levels the player sets, in the order of the Sound and the Lights page.
    using Level = SettingsPages::Level;
    static constexpr Level MUSIC = SettingsPages::MUSIC;
    static constexpr Level EFFECTS = SettingsPages::EFFECTS;
    static constexpr Level PLAYFIELD = SettingsPages::PLAYFIELD;
    static constexpr Level AMBIENT = SettingsPages::AMBIENT;
    static constexpr Level SCREEN = SettingsPages::SCREEN;

    /// Creates the screens of a game host.
    ///
    /// @param host    The game host the screens launch and stop the games through.
    /// @param card    The card's storage driver, whose fault tells that no card is in.
    /// @param config  The machine config, which holds the levels and the effects the player sets.
    /// @param sounds  The sounds whose volumes the Sound page sets.
    /// @param touch      The touch driver, which the touch calibration reads and sets.
    /// @param backlight  The backlight, whose brightness the Lights page sets.
    HostScreens(GameHost& host, Screen& screen, FileSystem& files, const FaultSource& card,
                Config& config, Sounds& sounds, Touch& touch, Backlight& backlight);
    ~HostScreens();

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
    void loadSaved(Game* const* games, size_t count) { postGame.loadSaved(games, count); }

    /// Takes why the machine restarted itself, which the screens tell before the game choice.
    ///
    /// @note  The main task calls it before begin().
    void restarted(Restart cause) { restartCause = cause; }

    /// Takes the parts the machine has, every part unless it is called.
    ///
    /// The game choice marks each game that needs another part.
    ///
    /// @note  The main task calls it before begin().
    void machineHas(MachineParts parts) { fitted = parts; }

    /// Builds the menu at the right edge and the curtain on the host's layer, both out of sight,
    /// and takes the levels and the effects from the config.
    ///
    /// The lights take their brightness at once, and the sounds keep the volumes their
    /// configure() took from the same config. A mute the config keeps silences them at once.
    ///
    /// @note  The main task calls it once, after the screen's begin() and the host's begin().
    void begin();

    /// Moves the screens on: the first screen once the host is ready, the curtain's steps, the
    /// menu at the right edge, the status bulb, the toasts and the page that shows.
    ///
    /// @note  The main loop calls it once per pass, after the host's update().
    void update();

    /// Gets which screen leads the player.
    Stage stage() const;

    /// Gets whether the menu at the right edge is open.
    bool menuOpen() const { return menu.isOpen(); }

    /// Gets whether the page that asks for a shake of the machine covers the running game.
    bool asksForShake() const { return shake.isOpen(); }

    /// Gets whether the page that asks for the missing balls covers a game before its Play.
    bool asksForBalls() const { return missing.isOpen(); }

    /// Gets how many cards the game choice holds, the built-in game's first.
    uint8_t gameCount() const { return cardCount; }

    /// Gets the card in the middle of the game choice, counted from 0.
    ///
    /// After a game the choice comes back with that game's card in the middle.
    uint8_t middleCard() const { return shownCard; }

    /// Gets a card of the game choice.
    ///
    /// @param index  The card, counted from 0, below gameCount().
    const GamesView::Game& gameCard(uint8_t index) const { return cards[index]; }

    /// Starts the game of a card, as Play on the game choice does.
    ///
    /// @param index  The card, counted from 0. A card whose game cannot start is left alone.
    void play(uint8_t index);

    /// Shows the parts the game of a card needs, each group with whether the machine has it, as the
    /// warning triangle on the card does. OK leads back to the game choice.
    ///
    /// @param index  The card, counted from 0. Away from the game choice and for a card without a
    ///               game it does nothing.
    void showNeeds(uint8_t index);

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

    /// Opens the menu, as the gear on the game choice does.
    void openSettings();

    /// Opens Sound or Lights, as their tiles in Menu and their rows in the menu do. From the
    /// menu, the page stands over the running game.
    ///
    /// @param sound  True for Sound, false for Lights.
    void openLevels(bool sound);

    /// Opens Settings, as its tile in Menu does.
    void openExtras();

    /// Opens Service, as its row in Menu does.
    void openService();

    /// Opens the games of Game settings, as its row in the menu does.
    void openGameList();

    /// Opens a game's page of Game settings, as its row in the list does.
    ///
    /// @param i  The game's row, counted from 0. The list leaves out a game that cannot start.
    void openGame(uint8_t i);

    /// Moves a setting of the game the page shows to its next value and writes it to the card,
    /// as a tap on its row does.
    void stepSetting(uint8_t i);

    /// Asks whether the statistics of the game the page shows are reset, as Reset stats does.
    void askReset();

    /// Answers the dialog of the reset, as RESET and CANCEL do.
    ///
    /// @param reset  True resets the game's statistics, false leaves them.
    void answerReset(bool reset);

    /// Opens a game's rule card, as the info button beside Play and the one in the menu do. From
    /// the menu, the card stands over the running game.
    ///
    /// @param card  The game's card in the game choice, counted from 0. The menu passes none and
    ///              opens the running game's card.
    void openRules(uint8_t card = UINT8_MAX);

    /// Opens a game's setup, as the button beside its card in the game choice does. A game
    /// without options opens nothing.
    ///
    /// @param card  The game's card in the game choice, counted from 0.
    void openSetup(uint8_t card);

    /// Opens the warning lights, as the Status tile in Menu and the menu's Status row do. From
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
    void setAdapter(uint8_t amperes) { settings.setAdapter(amperes); }

    /// Leaves the page that shows for the page that opened it, as its Back does. The last page
    /// leads back to the game choice, to the running game or on from the start report.
    void back();

    /// Takes the operator test, which Service and the warning lights lead to.
    ///
    /// @note  The main task calls it before begin().
    void useTest(TestEntry& entry) {
        test = &entry;
        settings.useTest(entry);
        entry.usePages(pages);
    }

    /// Takes the recording of the ball sensors, which Service leads to.
    ///
    /// @note  The main task calls it before begin().
    void useRecording(SensorRecording& recording) { settings.useRecording(recording); }

    /// Opens the operator test's menu, as its row in Service does.
    void openTest();

    /// Sets a level, as its slider does, and saves it in the config.
    ///
    /// @param level    The level.
    /// @param percent  From 0 to 100. A value outside counts as the nearer end.
    void setLevel(Level level, int32_t percent) { settings.setLevel(level, percent); }

    /// Gets a level the player set, from 0 to 100.
    int32_t level(Level which) const { return settings.level(which); }

    /// Turns an extra on or off, as its switch on Settings does, and saves it in the config.
    ///
    /// @param extra  ExtrasView::ANIMATED, ExtrasView::BOOT_FILM or ExtrasView::REPLAYS.
    void setExtra(uint8_t extra, bool on) { settings.setExtra(extra, on); }

    /// Gets whether the boot film plays at the start, as the config's host.boot_film holds it.
    bool bootFilm() const { return settings.bootFilm(); }

    /// Gets whether the games are recorded as replays, as the config's host.replays holds it.
    bool replays() const { return settings.replays(); }

    /// Leads from Game over to the first player's name, as a tap on Game over does.
    void goOn() { postGame.goOn(); }

    /// Takes a known name for the player the name entry asks, as a press on the name does.
    ///
    /// @param index  The name's place on the page, counted from 0.
    void chooseName(uint8_t index) { postGame.chooseName(index); }

    /// Opens the keyboard for a new name, as Other name does.
    void otherName() { postGame.otherName(); }

    /// Takes a new name for the player the name entry asks, as OK on the keyboard does.
    ///
    /// @param name  The letters typed. A text isName() refuses counts as Skip.
    void enterName(const char* name) { postGame.enterName(name); }

    /// Leaves the player the name entry asks without a name, as Skip does. A score that made the
    /// list stands there under HighScoreList::SKIPPED.
    void skipName() { postGame.skipName(); }

    /// Leaves the high scores, as Play again and Games do.
    ///
    /// @param again  True starts the same game again, false shows the game choice.
    void afterScores(bool again) { postGame.afterScores(again); }

    /// Shows the champions in place of the list on the high scores, or the list again, as the
    /// tabs do.
    void showChampions(bool champions) { postGame.showChampions(champions); }

    /// Gets whether the high scores show the champions in place of the list.
    bool championsShown() const { return postGame.championsShown(); }

    /// Gets the high scores of the game that started last.
    const HighScoreList& highScores() const { return postGame.highScores(); }

    /// Gets the pages of the machine's settings, such as for the game their page of Game settings
    /// shows.
    const SettingsPages& settingsPages() const { return settings; }

    /// Gets the pages of a game outside its play, its setup and its lists of high scores.
    GamePages& gamePages() { return gamePagesHeld; }

    /// Gets the names the players have entered.
    const KnownNames& knownNames() const { return postGame.knownNames(); }

    /// Gets the player the name entry asks, counted from 0.
    uint8_t namedPlayer() const { return postGame.namedPlayer(); }

    /// Mutes the sound or lets it sound again at its levels, as the menu's mute button does. The
    /// levels stay as they are.
    ///
    /// The config keeps the mute as host.muted, so a later start begins muted as well.
    void toggleMute();

    /// Gets whether the sound is muted.
    bool muted() const { return settings.muted(); }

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

    /// Shows the page that asks for a shake while a ball waits for one, below every other overlay.
    void askForShake();

    /// Shows the page that asks for the missing balls while a game waits for them, below every
    /// other overlay.
    void askForBalls();

    /// Lays a page over the running game and below every other overlay, from which the menu opens
    /// and closes as over the game.
    void coverGame(lv_obj_t* page);

    /// Shows a toast for every device that failed or works again since the last pass.
    void noteFaults();

    /// Gets whether any device has failed.
    bool anyFailed() const { return deviceTiles::anyFailed(host.failedDevices()); }

    /// Starts the game choice's music, or forgets it once the host's switch of games has ended it.
    void theme(bool on);

    /// Shows the notice of a restart after a fault.
    void showRestart();

    /// Closes the curtain over whatever shows and leads back to the game choice, which tells the
    /// player that a screen lacked memory.
    void outOfMemory();

    /// Shows the notice that a screen lacked memory and closed, over the game choice.
    void showOutOfMemory();

    /// Shows the start report where a device failed at the start or the config wrote a warning,
    /// and gets whether it did.
    bool showReport();

    /// Leads on from the listing to the game choice, or starts the single game at once.
    void proceed();

    /// Shows again what lay beneath the pages once the last of them has closed.
    static void resumeBeneath(void* context);
    /// Fills a card's line of the modes, its bulb, its setup button and its best from the game's
    /// picks and its list, after reading its picks from the card.
    void summarize(uint8_t card);
    /// Fills the card of @p game anew, after its picks, its settings or its list changed.
    void refreshCard(const Game& game);
    /// Starts a game from its setup, as Play there does.
    static void setupPlay(Game& game, void* context);
    /// Fills the card of a game whose picks or settings changed.
    static void setupChanged(Game& game, void* context);

    /// Leads on from the high scores, to the same game again or to the game choice.
    static void leftScores(bool again, void* context);

    static void gamesPressed(uint8_t action, int32_t value, void* context);

    /// Takes the player's word on the page that asks for the missing balls.
    static void ballsPressed(uint8_t action, int32_t value, void* context);

    /// Runs the host's lights along the turn of the game choice that brought @p shown into the
    /// middle: up for the next card, down for the card before.
    void turned(uint8_t shown);
    /// Gets the card of @p game, the first card where no card starts it.
    uint8_t cardOf(const Game* game) const;
    static void noticePressed(uint8_t action, int32_t value, void* context);
    static void menuChosen(EdgeMenuView::Item item, void* context);
#if defined(DEBUG)
    /// Names the screen in a debug line once it changed, so a computer that feeds the machine's
    /// events follows it.
    void logStage();
    uint8_t loggedStage = 0xFF;   // the stage of the last line, 0xFF before the first
    bool loggedMenu = false;      // the menu was open at the last line
    uint8_t loggedCard = 0xFF;    // the game choice's card at the last line
#endif

    GameHost& host;
    Screen& screen;
    FileSystem& files;
    const FaultSource& card;
    const Config& config;
    Sounds& sounds;
    EdgeMenuView menu;
    PageStack pages;
    SettingsPages settings;
    PostGamePages postGame;
    GamePages gamePagesHeld;
    TestEntry* test = nullptr;   // the operator test, nullptr without one
    Restart restartCause = Restart::NONE;
    bool reported = false;       // the start report has had its turn
    uint16_t starvedSeen = 0;    // the starved builds the host has answered
    bool memoryNotice = false;   // the game choice behind the curtain tells of a starved screen
    char warningsText[LINE_BYTES] = {};
    char configText[LINE_BYTES] = {};
    bool themePlaying = false;   // the game choice's music plays
    // The screen beneath the pages, which a page leaves the player to: the game choice, the game,
    // the start report or a step of the flow.
    Stage current = Stage::WAITING;
    uint32_t stageMs = 0;       // millis() when the stage began
    Game* starting = nullptr;   // the game the curtain closes for
    GamesView::Game cards[MAX_GAMES];
    MachineParts fitted = MachineParts::all();   // the parts the machine has
    Game* cardGame[MAX_GAMES] = {};   // the firmware's game of each card, nullptr for one it lacks
    uint8_t cardCount = 0;
    uint8_t shownCard = 0;                // the card in the middle of the game choice
    char ids[MAX_GAMES][ID_BYTES] = {};   // the card's game ids, in capitals
    char modes[MAX_GAMES][setupTexts::TEXT_BYTES] = {};   // each card's modes picked away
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
    ShakeView shake;
    BallsView missing;
    StatusView status;
    ToastView toast;
};
