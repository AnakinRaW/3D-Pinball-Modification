// Draws the page that asks the player to put the missing balls into the drain.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/slide.h"
#include "host/views/view.h"

/// The page over a game that cannot begin Play yet: one place for each ball the drain has to hold,
/// with a steel ball in every place that is taken. The layout comes from balls-view.yml, whose
/// labels show the balls in the drain as {stored} and the balls it has to hold as {wanted}.
class BallsView : public View {
public:
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"place_one", "place_two", "ball_one", "ball_two"};

    BallsView() = default;
    BallsView(const BallsView&) = delete;
    BallsView& operator=(const BallsView&) = delete;
    ~BallsView();

    /// Builds the page into @p parent. It has nothing to press and takes every touch, so none
    /// reaches the game beneath.
    void build(lv_obj_t* parent);

    /// Shows how many of the balls are in the drain.
    ///
    /// @param stored  The balls in the drain.
    /// @param wanted  The balls the drain has to hold, 1 or 2.
    /// @note          Call it after build(). A call with the figures it shows changes nothing.
    void show(uint8_t stored, uint8_t wanted);

    /// Gets the objects of the last build, one for each widget of balls-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

protected:
    /// Gets the subject of "stored" or "wanted" for a label's braces.
    lv_subject_t* value(const char* name) override;

private:
    Slide slide;
    lv_subject_t* storedCount = nullptr;   // in LVGL's heap from the first build on
    lv_subject_t* wantedCount = nullptr;
};
