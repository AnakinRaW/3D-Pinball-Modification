// Leads the player through the pages of the machine's settings: Settings, Sound and Lights,
// Extras, Service with the touch calibration, the warning lights with the dialog of a failed
// device, and the warnings. Each page opens on the page stack over the page that led to it. The
// pages keep the levels and the extras the player sets in the config, hand the sounds and the
// lights their levels, and write them into the menu at the right edge.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/config.h"
#include "components/sounds.h"
#include "drivers/touch.h"
#include "host/game-host.h"
#include "host/page-stack.h"
#include "host/test-entry.h"
#include "host/touch-calibration.h"
#include "host/views/in-game/edge-menu-view.h"
#include "host/views/service/warning-lights-view.h"
#include "host/views/service/warnings-view.h"
#include "host/views/notice-view.h"
#include "host/views/service/calibrate-touch-view.h"
#include "host/views/settings/levels-view.h"
#include "host/views/settings/extras-view.h"
#include "host/views/settings/game-settings-view.h"
#include "host/views/service/service-view.h"
#include "host/views/settings/settings-view.h"
#include "logging/warning-list.h"
#include <stddef.h>
#include <stdint.h>

class SettingsPages {
public:
    /// The levels the player sets, in the order of the Sound and the Lights page.
    enum Level : uint8_t { MUSIC, EFFECTS, PLAYFIELD, AMBIENT, LEVELS_COUNT };

    static constexpr size_t LINE_BYTES = 64;     // a decision: a line of text a page shows
    static constexpr size_t SOURCE_BYTES = 32;   // a decision: a warning's writer, such as "Config"
    static constexpr size_t VALUE_BYTES = 16;    // a decision: a setting's value, such as "hard"

    /// Creates the pages over a page stack.
    ///
    /// @param host    The game host, whose lights take the levels and whose devices the warning
    ///                lights show.
    /// @param config  The machine config, which holds the levels and the extras.
    /// @param sounds  The sounds whose volumes the Sound page sets.
    /// @param touch   The touch driver, which the touch calibration reads and sets.
    /// @param menu    The menu at the right edge, which shows the levels and the devices.
    SettingsPages(PageStack& stack, GameHost& host, Config& config, Sounds& sounds, Touch& touch,
                  EdgeMenuView& menu)
        : stack(stack), host(host), config(config), sounds(sounds), touch(touch), menu(menu),
          settingsPage(*this), levelsPage(*this), extrasPage(*this), gamePage(*this),
          servicePage(*this), calibratePage(*this), statusPage(*this), warningsPage(*this) {}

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

    /// Opens Settings on the stack.
    ///
    /// @param shown  The game the choice showed, whose settings Settings leads to, nullptr for
    ///               none.
    void openSettings(Game* shown = nullptr);

    /// Opens the settings of the game the choice showed on the stack, after reading their values
    /// from the card. A game without settings opens nothing.
    ///
    /// @note  It waits for the card, which the main loop may while no game runs.
    void openGameSettings();

    /// Moves a setting of the game the choice showed to its next value, after the largest to the
    /// smallest, and writes the settings to the card.
    ///
    /// @param i  Counted from 0, below the game's settings. Any other is refused.
    void stepSetting(uint8_t i);

    /// Opens Sound or Lights on the stack.
    ///
    /// @param sound  True for Sound, false for Lights.
    void openLevels(bool sound);

    /// Opens Extras on the stack.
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

    /// Writes the levels and the state of the devices into the texts of Settings and the menu.
    void showLevels();

private:
    /// Settings, which leads to the other pages.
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

    /// Sound or Lights, with a slider for each of its two levels.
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

    /// A game's settings, with a row for each setting.
    class GameSettingsPage final : public Page {
    public:
        explicit GameSettingsPage(SettingsPages& owner)
            : Page(HostStage::GAME_SETTINGS), owner(owner) {}
        void open(lv_obj_t* layer) override;
        void close() override { view.close(); }

        /// Shows a setting's value anew.
        void show(uint8_t i);

    private:
        static void pressed(uint8_t action, int32_t value, void* context);
        SettingsPages& owner;
        GameSettingsView view;
        GameSettingsView::Setting rows[GameSettingsView::ROWS];
        char values[GameSettingsView::ROWS][VALUE_BYTES] = {};
        char title[LINE_BYTES] = {};
    };

    /// Extras, with a switch for each extra.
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

    /// The warning lights, with the dialog of a failed device over them.
    class StatusPage final : public Page {
    public:
        explicit StatusPage(SettingsPages& owner) : Page(HostStage::STATUS), owner(owner) {}
        void open(lv_obj_t* layer) override;
        void close() override;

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
    Config& config;
    Sounds& sounds;
    Touch& touch;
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
    GameSettingsPage gamePage;
    ServicePage servicePage;
    Game* settingsGame = nullptr;   // the game the choice showed as Settings opened
    CalibratePage calibratePage;
    StatusPage statusPage;
    WarningsPage warningsPage;
};
