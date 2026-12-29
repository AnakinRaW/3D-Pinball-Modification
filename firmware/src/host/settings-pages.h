// Leads the player through the pages of the machine's settings: Menu, Sound and Lights, Settings,
// Game settings with each game's settings and statistics, Service with the touch calibration and
// the recording of the ball sensors, the warning lights with the dialog of a failed device, and
// the warnings. Each page opens on the page stack over the page that led to it. The pages keep the
// levels and the extras the player sets in the config, hand the sounds and the lights their
// levels, and write them into the menu at the right edge.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/config.h"
#include "components/sounds.h"
#include "drivers/backlight.h"
#include "drivers/touch.h"
#include "host/game-host.h"
#include "host/high-scores.h"
#include "host/page-stack.h"
#include "host/sensor-recording.h"
#include "host/test-entry.h"
#include "host/touch-calibration.h"
#include "host/views/in-game/edge-menu-view.h"
#include "host/views/service/warning-lights-view.h"
#include "host/views/service/warnings-view.h"
#include "host/views/notice-view.h"
#include "host/views/rule-card-view.h"
#include "host/views/service/calibrate-touch-view.h"
#include "host/views/service/record-sensor-view.h"
#include "host/views/service/sensors-view.h"
#include "host/views/settings/levels-view.h"
#include "host/views/settings/extras-view.h"
#include "host/views/settings/game-list-view.h"
#include "host/views/settings/game-settings-view.h"
#include "host/views/service/service-view.h"
#include "host/views/settings/settings-view.h"
#include "logging/warning-list.h"
#include <stddef.h>
#include <stdint.h>

class PostGamePages;
class GamePages;

class SettingsPages {
public:
    /// The levels the player sets, in the order of the Sound and the Lights page.
    enum Level : uint8_t { MUSIC, EFFECTS, PLAYFIELD, AMBIENT, SCREEN, LEVELS_COUNT };

    static constexpr size_t LINE_BYTES = 64;         // a decision: a line of text a page shows
    static constexpr size_t CARD_TEXT_BYTES = 192;   // a decision: a card line's sentence, filled
    static constexpr size_t SOURCE_BYTES = 32;   // a decision: a warning's writer, such as "Config"
    static constexpr size_t VALUE_BYTES = 16;    // a decision: a setting's value, such as "hard"

    /// Creates the pages over a page stack.
    ///
    /// @param host    The game host, whose lights take the levels and whose devices the warning
    ///                lights show.
    /// @param config  The machine config, which holds the levels and the extras.
    /// @param sounds  The sounds whose volumes the Sound page sets.
    /// @param touch      The touch driver, which the touch calibration reads and sets.
    /// @param backlight  The backlight, whose brightness the Lights page sets.
    /// @param menu       The menu at the right edge, which shows the levels and the devices.
    SettingsPages(PageStack& stack, GameHost& host, Config& config, Sounds& sounds, Touch& touch,
                  Backlight& backlight, EdgeMenuView& menu);

    SettingsPages(const SettingsPages&) = delete;
    SettingsPages& operator=(const SettingsPages&) = delete;

    /// Takes the levels and the extras from the config, hands the lights their brightness and
    /// writes the levels into the menu. A mute the config keeps silences the sounds at once.
    ///
    /// @note  The host screens call it from their begin(), after the menu's build.
    void begin();

    /// Starts a save the last one held up, and plays the effects' sample once the effects' level
    /// has rested.
    ///
    /// @note  The host screens call it once per pass.
    void update();

    /// Opens the menu on the stack.
    ///
    /// @param games  The games Game settings lists, as the game choice holds them. A nullptr
    ///               stands for a game that cannot start and is left out. The pages keep the
    ///               pointer while the menu stands.
    /// @param count  How many games @p games holds.
    void openSettings(Game* const* games = nullptr, uint8_t count = 0);

    /// Opens the games of Game settings on the stack.
    void openGameList();

    /// Opens a game's page of Game settings on the stack, after reading its settings and its
    /// statistics from the card. A game without settings opens on STATS.
    ///
    /// @param i  The game's row in the list, counted from 0. Any other is refused.
    /// @note     It waits for the card, which the main loop may while no game runs.
    void openGame(uint8_t i);

    /// Moves a setting of the game the page shows to its next value, after the largest to the
    /// smallest, and writes the settings to the card.
    ///
    /// @param i  Counted from 0, below the game's settings. Any other is refused.
    void stepSetting(uint8_t i);

    /// Returns every setting of the game the page shows to its default and writes the settings to
    /// the card.
    void defaultSettings();
    /// Opens a game's page of Game settings on STATS, as the button of the statistics on its high
    /// scores does, after reading its settings and its statistics from the card.
    ///
    /// @note  It waits for the card, which the main loop may while no game runs.
    void openStats(Game& game);
    /// Runs when a game's settings change, so the game choice shows the game anew.
    using Changed = void (*)(Game& game, void* context);
    /// Takes the function that runs after every change of a game's settings.
    ///
    /// @note  The host screens call it before begin().
    void onChange(Changed changed, void* context) {
        changedFn = changed;
        changedContext = context;
    }
    /// Takes the pages of a game outside its play, which the rule card's trophy leads to.
    ///
    /// @note  The host screens call it before begin().
    void useGamePages(GamePages& pages) { gamePages = &pages; }
    /// Asks in a dialog over the game's page whether its statistics are reset, as Reset stats
    /// does.
    void askReset();

    /// Answers the dialog of the reset.
    ///
    /// @param reset  True empties the game's high scores with its champions, returns the values
    ///               it keeps across its games to their start and removes both files from the
    ///               card. False leaves them. Either closes the dialog.
    void answerReset(bool reset);

    /// Opens a game's rule card on the stack. Over a running game it shows that game's card,
    /// otherwise the card of @p game after reading its rules from the card.
    ///
    /// @param game  The game, nullptr for the running game. Without either it opens nothing.
    /// @note        Outside a game it waits for the card, which the main loop may.
    void openRules(Game* game);
    /// Gets the game the page of Game settings shows, nullptr where none shows.
    Game* shownGame() const { return settingsGame; }

    /// Gets whether the dialog of the reset stands over the game's page.
    bool askingReset() const { return gamePage.asking(); }

    /// Takes the post-game pages, which keep the games' high scores that STATS shows and resets.
    ///
    /// @note  The host screens call it before begin().
    void useScores(PostGamePages& pages) { scores = &pages; }

    /// Opens Sound or Lights on the stack.
    ///
    /// @param sound  True for Sound, false for Lights.
    void openLevels(bool sound);

    /// Opens Settings on the stack.
    void openExtras();

    /// Opens Service on the stack.
    void openService();

    /// Opens the warning lights on the stack.
    void openStatus();

    /// Opens the device's station of the operator test while no game runs, otherwise the dialog of
    /// a failed device over the warning lights. A device that works opens no dialog.
    ///
    /// @param tile  Below deviceTiles::COUNT.
    void openTile(uint8_t tile);

    /// Takes the operator test, which Service and the warning lights lead to. Without it, Service
    /// leads nowhere from its row and a tile opens only the dialog of a failed device.
    void useTest(TestEntry& entry);

    /// Opens the operator test's menu on the stack.
    void openTest();

    /// Takes the recording of the ball sensors, which Service leads to. Without it, Service leads
    /// nowhere from its row of the ball sensors.
    void useRecording(SensorRecording& recording);

    /// Opens the list of the ball sensors on the stack.
    void openSensors();

    /// Opens the warnings on the stack. Without a warning it opens nothing.
    void openWarnings();

    /// Opens the touch calibration on the stack.
    void calibrate();

    /// Saves the lights adapter's rating in the config. The lighting takes it at the next start.
    ///
    /// @param amperes  ServiceView::SMALL_ADAPTER_A or ServiceView::LARGE_ADAPTER_A. Any other
    ///                 value is refused.
    void setAdapter(uint8_t amperes);

    /// Sets a level and saves it in the config.
    ///
    /// @param percent  From 0 to 100. A value outside counts as the nearer end.
    void setLevel(Level which, int32_t percent);

    /// Gets a level the player set, from 0 to 100.
    int32_t level(Level which) const { return levels[which]; }

    /// Turns an extra on or off and saves it in the config.
    ///
    /// @param extra  ExtrasView::ANIMATED, ExtrasView::BOOT_FILM or ExtrasView::REPLAYS. Any
    ///               other is refused.
    void setExtra(uint8_t extra, bool on);

    /// Gets whether the boot film plays at the start, as the config's host.boot_film holds it.
    bool bootFilm() const;

    /// Gets whether the games are recorded as replays, as the config's host.replays holds it.
    bool replays() const;

    /// Mutes the sounds or lets them sound again at their levels, and saves the mute in the
    /// config as host.muted.
    void toggleMute();

    /// Gets whether the sounds are muted.
    bool muted() const { return mute; }

    /// Hands the sounds their volumes, with the music lower while the game choice's music plays.
    ///
    /// @param theme  True while the game choice's music plays.
    void musicUnderChoice(bool theme);

    /// Writes the levels and the state of the devices into the texts of Menu and the menu.
    void showLevels();

private:
    /// Menu, which leads to the other pages.
    class SettingsPage final : public Page {
    public:
        explicit SettingsPage(SettingsPages& owner) : Page(HostStage::SETTINGS), owner(owner) {}
        void open(lv_obj_t* layer) override;
        void close() override { view.close(); }

    private:
        static void pressed(uint8_t action, int32_t value, void* context);
        SettingsPages& owner;
        SettingsView view;
    };

    /// Sound with a slider for each of its two levels, or Lights with three.
    class LevelsPage final : public Page {
    public:
        explicit LevelsPage(SettingsPages& owner) : Page(HostStage::LEVELS), owner(owner) {}
        void open(lv_obj_t* layer) override;
        void close() override { view.close(); }
        bool sound = true;   // the page shows Sound, otherwise Lights

    private:
        static void pressed(uint8_t action, int32_t value, void* context);
        SettingsPages& owner;
        LevelsView view;
    };

    /// The games of Game settings, with a row for each game.
    class GameListPage final : public Page {
    public:
        explicit GameListPage(SettingsPages& owner) : Page(HostStage::GAME_LIST), owner(owner) {}
        void open(lv_obj_t* layer) override;
        void close() override { view.close(); }

    private:
        static void pressed(uint8_t action, int32_t value, void* context);
        SettingsPages& owner;
        GameListView view;
        GameListView::Game rows[GameListView::ROWS];
        char details[GameListView::ROWS][VALUE_BYTES * 2] = {};
    };

    /// A game's page with its settings and its statistics, and the dialog of the reset over it.
    class GameSettingsPage final : public Page {
    public:
        explicit GameSettingsPage(SettingsPages& owner)
            : Page(HostStage::GAME_SETTINGS), owner(owner) {}
        void open(lv_obj_t* layer) override;
        void close() override;

        /// Shows a setting's value anew.
        void show(uint8_t i);

        /// Opens the dialog of the reset over the page.
        void ask();

        /// Closes the dialog and, after a reset, builds the page anew on STATS.
        void answered(bool reset);

        /// Gets whether the dialog of the reset stands over the page.
        bool asking() const { return dialog.isOpen(); }

        bool onStats = false;   // the next open() shows STATS

    private:
        /// Takes the game's high scores, champions and values into the rows of STATS.
        void takeStats();
        static void pressed(uint8_t action, int32_t value, void* context);
        static void dialogPressed(uint8_t action, int32_t value, void* context);
        SettingsPages& owner;
        GameSettingsView view;
        NoticeView dialog;
        lv_obj_t* layer = nullptr;   // the layer open() built into
        GameSettingsView::Setting rows[GameSettingsView::ROWS];
        char values[GameSettingsView::ROWS][VALUE_BYTES] = {};
        char title[LINE_BYTES] = {};
        char question[LINE_BYTES * 3] = {};   // the sentence and the game's name
        HighScoreList list;
        GameSettingsView::Entry entries[GameSettingsView::PLACES];
        GameSettingsView::Record records[GameSettingsView::RECORDS];
        GameSettingsView::Stat kept[GameSettingsView::STATS];
        GameSettingsView::Stats stats;
    };

    /// Settings, with a switch for each extra.
    class ExtrasPage final : public Page {
    public:
        explicit ExtrasPage(SettingsPages& owner) : Page(HostStage::EXTRAS), owner(owner) {}
        void open(lv_obj_t* layer) override;
        void close() override { view.close(); }

    private:
        static void pressed(uint8_t action, int32_t value, void* context);
        SettingsPages& owner;
        ExtrasView view;
    };

    /// Service, with the firmware, the config and the lights adapter.
    class ServicePage final : public Page {
    public:
        explicit ServicePage(SettingsPages& owner) : Page(HostStage::SERVICE), owner(owner) {}
        void open(lv_obj_t* layer) override;
        void close() override { view.close(); }

    private:
        static void pressed(uint8_t action, int32_t value, void* context);
        SettingsPages& owner;
        ServiceView view;
        char firmwareText[LINE_BYTES] = {};
        char configText[LINE_BYTES] = {};
    };

    /// The touch calibration, which follows the finger on its marks.
    class CalibratePage final : public Page {
    public:
        explicit CalibratePage(SettingsPages& owner) : Page(HostStage::CALIBRATING), owner(owner) {}
        void open(lv_obj_t* layer) override;
        void close() override { view.close(); }
        void update() override;

    private:
        /// Takes the edges the calibration worked out into the touch driver and the config, then
        /// leaves the page.
        void end();
        static void pressed(uint8_t action, int32_t value, void* context);
        SettingsPages& owner;
        CalibrateTouchView view;
        TouchCalibration calibration;
        bool markHeld = false;   // the mark shows that the finger held it
    };

    /// The ball sensors, each with whether it is recorded. A tap on one records it.
    class SensorsPage final : public Page {
    public:
        explicit SensorsPage(SettingsPages& owner) : Page(HostStage::SENSORS), owner(owner) {}
        void open(lv_obj_t* layer) override;
        void close() override { view.close(); }

    private:
        static void pressed(uint8_t action, int32_t value, void* context);
        SettingsPages& owner;
        SensorsView view;
        SensorRecording::Sensor found[SensorRecording::SENSORS];
        SensorsView::Sensor shown[SensorRecording::SENSORS];
        uint8_t count = 0;
    };

    /// The recording of one ball sensor: every sensor clear, then a ball on this one, then the
    /// pair saved into the config.
    class RecordPage final : public Page {
    public:
        explicit RecordPage(SettingsPages& owner) : Page(HostStage::RECORDING), owner(owner) {}
        void open(lv_obj_t* layer) override;
        void close() override { view.close(); }

        /// Follows the measurement that runs, and moves on once it has arrived.
        void update() override;

        uint8_t channel = 0;                           // the sensor the page records
        char name[SensorRecording::NAME_CHARS] = {};   // its name

    private:
        static void pressed(uint8_t action, int32_t value, void* context);

        /// Ends the recording without saving, with why.
        void fail(const char* why);

        SettingsPages& owner;
        RecordSensorView view;
        RecordSensorView::Stage stage = RecordSensorView::Stage::CLEAR;
        bool waiting = false;   // a measurement the page started runs
    };

    /// The warning lights, with the dialog of a failed device over them.
    class StatusPage final : public Page {
    public:
        explicit StatusPage(SettingsPages& owner) : Page(HostStage::STATUS), owner(owner) {}
        void open(lv_obj_t* layer) override;
        void close() override;

        /// Shows the balls that lie in the drain's store at this moment.
        void update() override;

        /// Opens the dialog of a tile's failed devices over the page.
        void openTile(uint8_t tile);

    private:
        static void pressed(uint8_t action, int32_t value, void* context);
        static void dialogPressed(uint8_t action, int32_t value, void* context);
        SettingsPages& owner;
        WarningLightsView view;
        NoticeView dialog;
        lv_obj_t* layer = nullptr;   // the layer open() built into
    };

    /// A game's rule card.
    class RulesPage final : public Page {
    public:
        explicit RulesPage(SettingsPages& owner) : Page(HostStage::RULES), owner(owner) {}
        void open(lv_obj_t* layer) override;
        void close() override { view.close(); }
        const Game* game = nullptr;   // the game whose card the next open() shows
    private:
        static void pressed(uint8_t action, int32_t value, void* context);
        SettingsPages& owner;
        RuleCardView view;
        RuleCardView::Line lines[RuleCardView::LINES];
        // each line's text with its figures filled
        char texts[RuleCardView::LINES][CARD_TEXT_BYTES] = {};
        char heading[LINE_BYTES] = {};
    };
    /// The warnings since the start, the newest first.
    class WarningsPage final : public Page {
    public:
        explicit WarningsPage(SettingsPages& owner) : Page(HostStage::WARNINGS), owner(owner) {}
        void open(lv_obj_t* layer) override;
        void close() override { view.close(); }

    private:
        static void pressed(uint8_t action, int32_t value, void* context);
        SettingsPages& owner;
        WarningsView view;
        WarningEntry shown[WarningList::ENTRIES];
        char sources[WarningList::ENTRIES][SOURCE_BYTES] = {};
    };

    /// Marks the config for a save, which update() starts once the last save has ended.
    void save();

    /// Plays the effects' sample once the effects' level has rested.
    void preview();

    /// Hands the sounds their volumes, silent while muted.
    void applyVolumes();

    /// Opens the touch calibration for the screen's tile of the operator test.
    static void calibrateFor(void* context);

    PageStack& stack;
    GameHost& host;
    TestEntry* test = nullptr;
    SensorRecording* recording = nullptr;
    Config& config;
    Sounds& sounds;
    Touch& touch;
    Backlight& backlight;
    EdgeMenuView& menu;
    int32_t levels[LEVELS_COUNT] = {};   // from 0 to 100
    bool mute = false;
    bool theme = false;         // the game choice's music plays
    bool savePending = false;   // a level or an effect changed since the last save started
    bool sampleDue = false;     // the effects' level changed since its sample last played
    uint32_t sampleMs = 0;      // millis() when the effects' level changed last
    char soundText[LINE_BYTES] = {};
    char lightsText[LINE_BYTES] = {};
    char statusText[LINE_BYTES] = {};
    SettingsPage settingsPage;
    LevelsPage levelsPage;
    ExtrasPage extrasPage;
    GameListPage listPage;
    GameSettingsPage gamePage;
    ServicePage servicePage;
    Game* settingsGame = nullptr;             // the game whose page of Game settings shows
    Game* rowGame[GameListView::ROWS] = {};   // the game of each row of the list
    uint8_t rowCount = 0;
    char gamesText[LINE_BYTES] = {};   // the count of the games on the menu's row
    PostGamePages* scores = nullptr;
    GamePages* gamePages = nullptr;
    Changed changedFn = nullptr;
    void* changedContext = nullptr;
    CalibratePage calibratePage;
    SensorsPage sensorsPage;
    RecordPage recordPage;
    StatusPage statusPage;
    WarningsPage warningsPage;
    RulesPage rulesPage;
};
