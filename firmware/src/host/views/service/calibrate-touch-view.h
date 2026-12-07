// Draws the touch calibration, which shows a gold mark at one corner after the other.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// The touch calibration: a gold mark at one corner after the other, and Cancel. The layout comes
/// from calibrate-touch-view.yml.
class CalibrateTouchView : public View {
public:
    static constexpr uint8_t MARKS = 4;   // host-screens.md: one mark per corner
    /// How far a mark's center lies in from the two edges of its corner, in pixels
    static constexpr uint16_t MARK_INSET_PX = controls::MARK_INSET_PX;

    /// What the player can press.
    enum Action : uint8_t { CANCEL };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"cancel"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"mark", "pages", "cancel"};

    void build(lv_obj_t* parent, Pressed pressed, void* context);

    /// Moves the mark to the corner of @p mark: top left, top right, bottom right, bottom left.
    void setMark(uint8_t mark);

    /// Turns the mark green while the finger holds it long enough, gold otherwise.
    void setHeld(bool held);

    /// Gets the objects of the last build, one for each widget of calibrate-touch-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    Slide slide;
    lv_obj_t* cross = nullptr;
    lv_obj_t* pages = nullptr;
};
