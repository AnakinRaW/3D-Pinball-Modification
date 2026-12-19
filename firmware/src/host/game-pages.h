// The pages of a game outside its play: its setup before it starts, where the player picks its
// options, and its lists of high scores, one at a time. Both open on the page stack of the host's
// screens.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "game/game.h"
#include "host/game-host.h"
#include "host/high-scores.h"
#include "host/page-stack.h"
#include "host/post-game-pages.h"
#include "host/setup-texts.h"
#include "host/views/score-lists-view.h"
#include "host/views/setup-view.h"
#include <stdint.h>

class SettingsPages;

class GamePages {
public:
    /// A list the page of the lists steps through.
    using Listed = HighScoreList::Listed;

    /// Runs when the player asks a game to start from its setup.
    using Play = void (*)(Game& game, void* context);
    /// Runs when a game's options change, so the game choice shows the setup anew.
    using Changed = void (*)(Game& game, void* context);

    /// Creates the pages over a page stack.
    ///
    /// @param scores   The post-game pages, which keep the games' lists of high scores.
    /// @param play     Runs for Play on the setup.
    /// @param changed  Runs after every pick and every reset of the options.
    GamePages(PageStack& stack, GameHost& host, PostGamePages& scores, Play play, Changed changed,
              void* context);
    GamePages(const GamePages&) = delete;
    GamePages& operator=(const GamePages&) = delete;

    /// Takes the settings' pages, which the button of the statistics leads to.
    ///
    /// @note  The host screens call it before the first page opens.
    void useSettings(SettingsPages& pages) { settings = &pages; }

    /// Opens a game's setup on the stack, after reading its picked options from the card.
    ///
    /// @note  It waits for the card, which the main loop may while no game runs. A game without
    ///        options opens nothing.
    void openSetup(Game& game);

    /// Picks a choice of an option of the game the setup shows and writes the picks to the card.
    ///
    /// @param option  Counted from 0. A pick past the game's options or choices is refused.
    void pick(uint8_t option, uint8_t choice);

    /// Returns every option of the game the setup shows to its first choice and writes the picks
    /// to the card.
    void resetPicks();

    /// Opens a game's lists of high scores on the stack, the list of its picked setup first, then
    /// every further list its highscores.yml holds.
    ///
    /// @note  It waits for the card, which the main loop may while no game runs.
    void openLists(Game& game);

    /// Shows the next list of the game's lists, or the one before, around from the last to the
    /// first.
    void stepList(bool forward);

    /// Gets the game whose setup or lists show, nullptr before the first.
    Game* shownGame() const { return game; }

    /// Gets which of the game's lists shows, counted from 0, and how many the page steps through.
    uint8_t listShown() const { return listAt; }
    uint8_t listCount() const { return listTotal; }

    /// Gets the list that shows.
    const HighScoreList& shownList() const;

    /// The most lists the page steps through: every list a file holds, and the picked setup's.
    static constexpr uint8_t LISTS = HighScoreList::LISTS + 1;

private:
    /// The setup of a game.
    class SetupPage final : public Page {
    public:
        explicit SetupPage(GamePages& owner) : Page(HostStage::SETUP), owner(owner) {}
        void open(lv_obj_t* layer) override;
        void close() override { view.close(); }
        uint8_t focus = UINT8_MAX;   // the option whose picked chip takes the focus at open()
        lv_obj_t* layer = nullptr;   // the layer open() built into

    private:
        static void pressed(uint8_t action, int32_t value, void* context);
        GamePages& owner;
        SetupView view;
        SetupView::Option options[SetupView::OPTIONS];
        char title[setupTexts::TEXT_BYTES] = {};
        char best[View::SCORE_CHARS] = {};
    };

    /// A game's lists of high scores, one at a time.
    class ListsPage final : public Page {
    public:
        explicit ListsPage(GamePages& owner) : Page(HostStage::SCORE_LISTS), owner(owner) {}
        void open(lv_obj_t* layer) override;
        void close() override { view.close(); }
        lv_obj_t* layer = nullptr;   // the layer open() built into

    private:
        static void pressed(uint8_t action, int32_t value, void* context);
        GamePages& owner;
        ScoreListsView view;
        ScoreListsView::Entry entries[ScoreListsView::PLACES];
        char title[setupTexts::TEXT_BYTES] = {};
        char name[setupTexts::TEXT_BYTES] = {};
    };

    /// Writes the picks to the card and tells the game choice.
    void saved();

    /// Reads the list at listAt into list.
    void readShown();

    PageStack& stack;
    GameHost& host;
    PostGamePages& scores;
    Play play;
    Changed changed;
    void* context;
    SettingsPages* settings = nullptr;
    Game* game = nullptr;   // the game whose setup or lists show
    SetupPage setupPage{*this};
    ListsPage listsPage{*this};
    uint8_t listTotal = 0;
    uint8_t listAt = 0;
};
