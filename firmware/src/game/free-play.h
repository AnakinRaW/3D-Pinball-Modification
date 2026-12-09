// The built-in game of this firmware: free play for one player without rules. Its intro ends at
// once. During play every tap on the screen and every move of the toggle switch scores POINTS, and
// a finger that rests on the screen ends play as the last ball's drain would. It shows its score in
// the middle of the screen, lights the left perimeter in a rainbow and runs without a card. Its
// slide comes from the file free-play/slides/play.yml, which the firmware carries.
//
// Design: docs/firmware/game-abstraction.md, Host.
#pragma once
#include "components/slide-files.h"
#include "components/slide.h"
#include "game/game.h"
#include <lvgl.h>

class FreePlay : public Game {
public:
    /// What a tap or a move of the toggle switch scores, a decision.
    static constexpr int32_t POINTS = 1000;

    /// The values the game's slide shows in braces: the score.
    static constexpr const char* SLIDE_VALUES[] = {"score"};

    const char* id() const override { return "free-play"; }
    const char* title() const override { return "FREE PLAY"; }
    uint8_t players() const override { return 1; }
    const char* const* slideValues(size_t& count) const override;
    int64_t score(uint8_t player) const override;
    void start(Machine& machine) override;
    void play() override;
    void end() override;
    void stop() override;
    void event(const PinballEvent& e) override;
    void update(uint32_t now) override;

    /// Gets whether the current phase is done: Intro and Post-game are done at once, and Play
    /// once a finger has rested on the screen.
    bool done() const override { return !playing || over; }

    /// Builds the game's slide into an object: the score in the middle and the hint below it.
    ///
    /// The score's label follows the score from then on, until its object is deleted.
    ///
    /// @param parent  The object the slide goes into, such as the game's slide of the screen.
    /// @param slides  The slide files, which hold the game's slide.
    void buildSlide(lv_obj_t* parent, SlideFiles& slides);

    /// Gets the objects of the last slide built, by the names its file gives them.
    const Slide& built() const { return slide; }

private:
    /// Gives the slide the score its label shows in braces.
    class Values : public SlideContext {
    public:
        explicit Values(FreePlay& game) : game(game) {}
        lv_subject_t* value(const char* name) override;

    private:
        FreePlay& game;
    };

    /// Hands the score to the slide's label.
    void showScore();

    bool playing = false;
    bool over = false;   // a finger has rested on the screen during play
    int32_t points = 0;
    lv_subject_t* scoreValue = nullptr;   // the score the slide's label follows
    Values values{*this};
    Slide slide;
};
