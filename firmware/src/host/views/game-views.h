// Draws what the host shows over a running game: the status bulb while a device is failed, the
// card indicator while the memory card is written, and the toast when a device fails or works
// again.
//
// Design: docs/firmware/host-screens.md, In a game.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "view.h"

/// The status bulb top right and the card indicator bottom left, over the game. The layout comes
/// from status-view.yml.
class StatusView : public View {
public:
    /// What the player can press.
    enum Action : uint8_t { STATUS };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"status"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"status", "card"};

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
    Slide slide;
    lv_obj_t* status = nullptr;
    lv_obj_t* card = nullptr;
};

/// A toast that drops in from the top, stays, and shrinks into the status bulb. The layout comes
/// from toast-view.yml.
class ToastView : public View {
public:
    static constexpr uint32_t DROP_MS = 200;     // a decision: the drop from the top
    static constexpr uint32_t FAULT_MS = 4000;   // a decision: the stand of a failed device
    static constexpr uint32_t WORKS_MS = 3000;   // a decision: the stand of a device that works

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

    /// Drops a toast in. It stays FAULT_MS for a failed device and WORKS_MS for one that works
    /// again, and then shrinks away in DROP_MS. A toast still showing gives way to it.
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

    /// Sets the toast's size and place for a step of its shrink, from the whole toast down to 0.
    static void shrinkTo(lv_anim_t* a, int32_t step);

    Slide slide;
    Shown shown;   // read while show() builds
    lv_obj_t* toast = nullptr;
    lv_point_t full = {};   // the toast's size as built
    int32_t right = 0;      // the toast's right edge, which stays while it shrinks
    int32_t bulbPx = 0;     // the size of the toast's bulb, the end of the shrink
};
