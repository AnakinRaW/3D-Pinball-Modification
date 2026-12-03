// Leads the player through the host's screens around the games: the game choice after the boot
// film, the curtain and the launch card at a game's start, the menu at the right edge during a
// game with its question before the game ends, the status bulb and the toasts of failed devices,
// and the notice when the machine starts without its memory card. The views draw, and the host
// screens decide which view shows and hand the game host the player's choice.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/file-system.h"
#include "components/screen.h"
#include "core/device-monitor.h"
#include "drivers/driver-base.h"
#include "drivers/storage-service.h"
#include "host/game-host.h"
#include "host/screen-access.h"
#include "host/views/edge-menu-view.h"
#include "host/views/game-views.h"
#include "host/views/games-view.h"
#include "host/views/notice-view.h"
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
    static constexpr uint32_t CURTAIN_HOLD_MS = 200;   // firmware model: t_curtain_hold
    static constexpr uint32_t LAUNCH_MS = 1500;        // firmware model: t_launch_card
    /// The room for the question's line before a game ends, a decision.
    static constexpr size_t LINE_BYTES = 64;

    /// Which screen leads the player.
    enum class Stage : uint8_t {
        WAITING,     // the boot film plays
        LISTING,     // the card's games are being read
        NO_CARD,     // the notice that the card is missing
        CHOICE,      // the game choice
        CLOSING,     // the curtain closes before a game's start
        LAUNCHING,   // the launch card stands over the starting game
        PLAYING,     // a game runs
        ENDING,      // the question before the game ends
        RETURNING,   // the curtain closes before the game choice
    };

    /// Creates the screens of a game host.
    ///
    /// @param host   The game host the screens launch and stop the games through.
    /// @param card   The card's storage driver, whose fault tells that no card is in.
    HostScreens(GameHost& host, Screen& screen, FileSystem& files, const FaultSource& card)
        : host(host), screen(screen), files(files), card(card) {}

    HostScreens(const HostScreens&) = delete;
    HostScreens& operator=(const HostScreens&) = delete;

    /// Builds the menu at the right edge and the curtain on the host's layer, both out of sight.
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

    /// Answers the notice that shows: OK on the missing card, End game or Keep playing on the
    /// question before the game ends.
    ///
    /// @param primary  True for the right-hand button, false for the left-hand one.
    void answer(bool primary);

    /// Asks whether the running game ends, as End game in the menu does.
    void askToEnd();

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

    static void gamesPressed(uint8_t action, int32_t value, void* context);
    static void noticePressed(uint8_t action, int32_t value, void* context);
    static void menuChosen(EdgeMenuView::Item item, void* context);

    GameHost& host;
    Screen& screen;
    FileSystem& files;
    const FaultSource& card;
    Stage current = Stage::WAITING;
    uint32_t stageMs = 0;       // millis() when the stage began
    Game* starting = nullptr;   // the game the curtain closes for
    GamesView::Game cards[MAX_GAMES];
    Game* cardGame[MAX_GAMES] = {};   // the firmware's game of each card, nullptr for one it lacks
    uint8_t cardCount = 0;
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
    StatusView status;
    ToastView toast;
    EdgeMenuView menu;
};
