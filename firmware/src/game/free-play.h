// The built-in game of this firmware: free play for up to four players without rules. Its intro
// ends at once. During play every tap on the screen and every move of the toggle switch scores
// POINTS for the player whose turn it is. A finger that rests on the screen ends that player's
// turn as a drained ball would, and the last player's turn ends play. Further players join while
// the first player's turn lasts, by a press on + PLAYER in the strip of players along the top
// edge. The game shows the score of the player whose turn it is in the middle of the screen,
// lights the left perimeter in a rainbow and runs without a card. Its slide comes from the file
// free-play/slides/play.yml, which the firmware carries.
//
// Design: docs/firmware/game-abstraction.md, Host.
#pragma once
#include "components/slide-files.h"
#include "components/slide.h"
#include "game/game.h"
#include "game/players-strip.h"
#include <lvgl.h>

class FreePlay : public Game {
public:
    /// What a tap or a move of the toggle switch scores, a decision.
    static constexpr int32_t POINTS = 1000;

    /// The values the game's slide shows in braces: the score of the player whose turn it is, and
    /// those of the strip of players.
    static constexpr const char* SLIDE_VALUES[] = {"score",   "score_1", "score_2",   "score_3",
                                                   "score_4", "turn",    "turn_score"};

    const char* id() const override { return "free-play"; }
    const char* title() const override { return "FREE PLAY"; }
    uint8_t players() const override { return playerCount; }
    uint8_t currentPlayer() const override { return current; }

    /// Gets whether a further player may join: during the first player's turn, while fewer than
    /// MAX_PLAYERS play.
    bool joinable() const override;

    bool addPlayer() override;
    const char* const* slideValues(size_t& count) const override;
    int64_t score(uint8_t player) const override;
    void start(Machine& machine) override;
    void play() override;
    void end() override;
    void stop() override;
    void event(const PinballEvent& e) override;
    void update(uint32_t now) override;

    /// Gets whether the current phase is done: Intro and Post-game are done at once, and Play
    /// once a finger has rested on the screen during the last player's turn.
    bool done() const override { return !playing || over; }

    /// Builds the game's slide into an object: the strip of players along the top edge, the score
    /// in the middle and the hint below it.
    ///
    /// The labels follow the scores from then on, until their objects are deleted. The slide
    /// builds anew into the same object when a player joins or the turn passes.
    ///
    /// @param parent  The object the slide goes into, such as the game's slide of the screen.
    /// @param slides  The slide files, which hold the game's slide.
    void buildSlide(lv_obj_t* parent, SlideFiles& slides);

    /// Gets the objects of the last slide built, by the names its file gives them.
    const Slide& built() const { return slide; }

private:
    /// Gives the slide the scores its labels show in braces and fills the strip of players.
    class Values : public SlideContext {
    public:
        explicit Values(FreePlay& game) : game(game) {}
        lv_subject_t* value(const char* name) override;
        void adjust(SlideWidget& w, uint16_t item) override;
        bool inState(const SlideWidget& w, const char* state, uint16_t item) override;

    private:
        FreePlay& game;
    };

    /// Hands the scores to the slide's labels, and builds the slide anew where the strip's slots
    /// changed.
    void showScore();

    /// Hands the score of the player whose turn it is to the slide's label in the middle.
    void setScore();

    /// Builds the slide into @p parent and follows a press of + PLAYER.
    void buildInto(lv_obj_t* parent, SlideFiles& slides);

    bool playing = false;
    bool over = false;         // a finger has rested on the screen during the last player's turn
    uint8_t playerCount = 1;   // the players
    uint8_t current = 0;       // the player whose turn it is
    int32_t points[MAX_PLAYERS] = {};
    lv_subject_t* scoreValue = nullptr;   // the score the slide's label follows
    Values values{*this};
    PlayersStrip strip;
    Slide slide;
    lv_obj_t* slideParent = nullptr;   // the object of the last build, nullptr after stop()
    SlideFiles* files = nullptr;       // the slide files of the last build
};
