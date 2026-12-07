// Draws the status bulb top right over a running game while a device is failed, and the card
// indicator bottom left while the memory card is written.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// The status bulb top right and the card indicator bottom left, over the game. The layout comes
/// from status-view.yml.
class StatusView : public View {
public:
    /// What the player can press.
    enum Action : uint8_t { STATUS };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"status"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"status", "card", "dot_1", "dot_2", "dot_3"};

    /// Builds the overlay into @p parent, with nothing showing.
    ///
    /// @param pressed  Runs with STATUS on a tap on the status bulb's 44 px area.
    void build(lv_obj_t* parent, Pressed pressed, void* context);

    /// Shows the status bulb while a device is failed.
    void setFault(bool fault);

    /// Shows the card indicator, its dots running, while the card is written.
    void setWriting(bool writing);

    /// Gets the objects of the last build, one for each widget of status-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    static constexpr uint8_t DOTS = 3;   // the card indicator's running dots

    /// Turns the dots' opacities one place on, so they run.
    static void runDots(lv_timer_t* t);

    Slide slide;
    lv_obj_t* status = nullptr;
    lv_obj_t* card = nullptr;
    lv_obj_t* dots[DOTS] = {};
    uint8_t phase = 0;   // the dot that shows fully
};
