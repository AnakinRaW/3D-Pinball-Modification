// Draws the page that asks the player to put the missing balls into the drain.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/slide.h"
#include "host/views/view.h"

/// The page over a game that cannot begin Play yet: one place for each ball the drain has to hold,
/// with a steel ball in every place that is taken. The layout comes from balls-view.yml, whose
/// labels show the balls in the drain as {stored} and the balls it has to hold as {wanted}.
///
/// The player confirms that every ball is in the drain with a double tap anywhere on the page or
/// by pressing both flipper buttons together twice. A single tap and a single press of both do
/// nothing, so a touch by chance confirms nothing.
class BallsView : public View {
public:
    /// What the page asks of the host.
    enum Action : uint8_t { CONFIRM };

    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"place_one", "place_two", "ball_one", "ball_two",
                                              "confirm"};

    /// A decision: the second tap or press of both ends at most this long after the first.
    static constexpr uint32_t TWICE_MS = 700;

    BallsView() = default;
    BallsView(const BallsView&) = delete;
    BallsView& operator=(const BallsView&) = delete;
    ~BallsView();

    /// Builds the page into @p parent. It takes every touch, so none reaches the game beneath.
    ///
    /// @param pressed  Gets CONFIRM once the player confirms the balls.
    /// @param context  What @p pressed gets with the action.
    void build(lv_obj_t* parent, Pressed pressed, void* context);

    /// Shows how many of the balls are in the drain.
    ///
    /// @param stored  The balls in the drain.
    /// @param wanted  The balls the drain has to hold, 1 or 2.
    /// @note          Call it after build(). A call with the figures it shows changes nothing.
    void show(uint8_t stored, uint8_t wanted);

    /// Keeps the page from taking a confirmation, or lets it take one again.
    ///
    /// A paused page leaves the flipper buttons to what lies over it, such as the menu.
    ///
    /// @note  Call it after build(), which starts unpaused.
    void pause(bool paused);

    /// Gets the objects of the last build, one for each widget of balls-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

protected:
    /// Gets the subject of "stored" or "wanted" for a label's braces.
    lv_subject_t* value(const char* name) override;

private:
    /// Makes a CONFIRM of two taps or two presses of both flipper buttons.
    static void clicked(lv_event_t* e);

    Slide slide;
    uint32_t clickMs = 0;   // LVGL's time at the end of the last tap or press
    bool paused = false;
    bool clickedOnce = false;              // that one may be the first of two
    lv_subject_t* storedCount = nullptr;   // in LVGL's heap from the first build on
    lv_subject_t* wantedCount = nullptr;
};
