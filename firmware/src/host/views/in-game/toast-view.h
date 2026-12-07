// Draws the toast that drops in over a running game when a device fails or works again.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// A toast that drops in from the top, stays, and shrinks into the status bulb. The layout and its
/// moves come from toast-view.yml.
class ToastView : public View {
public:
    /// What the player can press.
    enum Action : uint8_t { OPEN };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"open"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"toast", "bulb", "title", "detail"};

    /// Builds the overlay into @p parent, with no toast showing.
    ///
    /// @param pressed  Runs with OPEN on a tap on the toast of a failed device.
    void build(lv_obj_t* parent, Pressed pressed, void* context);

    /// Drops a toast in, which stands and shrinks away as the transitions drop and leave_failed or
    /// leave_works of toast-view.yml move it. A toast still showing gives way to it.
    ///
    /// The view copies the texts.
    ///
    /// @param failed  True for a failed device, red. False for one that works again, green.
    /// @param title   Such as "BALL SENSOR FAILED".
    /// @param detail  Such as "Top lane 2".
    /// @param at      True places it at once and keeps it, as a picture of the toast.
    void show(bool failed, const char* title, const char* detail, bool at = false);

    /// Gets whether a toast shows.
    bool isShowing() const;

    /// Gets the objects of the last toast shown, one for each widget of toast-view.yml.
    ///
    /// @note The objects stay valid while the parent of the toast stands.
    const Slide& built() const { return slide; }

private:
    /// The toast show() builds.
    struct Shown {
        bool failed = false;
        const char* title = "";
        const char* detail = "";
    };

    void adjust(SlideWidget& w, uint16_t item) override;

    /// Hides the toast once it has shrunk away.
    static void left(void* user);

    Slide slide;
    Shown shown;   // read while show() builds
    lv_obj_t* toast = nullptr;
};
