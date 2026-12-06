// Draws the host's menu that a swipe from the right edge pulls in over a running game, and the hint
// at the edge that shows where the menu comes from. The view only draws: the host tells it where
// the finger is and what the rows say, and hears through a function which item the player chose.
//
// Design: docs/firmware/host-screens.md, In a game.
#pragma once
#include "components/slide.h"
#include "host/views/view.h"
#include <lvgl.h>
#include <stdint.h>

/// The menu over a running game: a drawer of Sound, Lights, Status and End game under a header with
/// the mute button and the close, with the gold tab and the drawer's edge as the hint at the right
/// edge. The layout comes from edge-menu-view.yml.
class EdgeMenuView : public PressTarget {
public:
    static constexpr int32_t SCREEN_WIDTH_PX = 320;   // the display's pixels across
    static constexpr int32_t SCREEN_HEIGHT_PX = 240;
    static constexpr int32_t PEEK_PX = 2;            // the drawer's gold rim the hint shows
    static constexpr uint32_t SNAP_MS = 150;         // a decision: the snap open or back
    static constexpr uint32_t HINT_IN_MS = 150;      // a decision: the hint's fade in
    static constexpr uint32_t HINT_STAY_MS = 1000;   // a decision: the hint's stand
    static constexpr uint32_t HINT_FADE_MS = 300;    // a decision: the hint's fade out
    static constexpr int32_t DRAG_SLOP_PX = 10;      // a finger moved this far drags the drawer

    /// What the player can choose in the menu. MUTE leaves the menu open, the host decides the
    /// rest.
    enum class Item : uint8_t { SOUND, LIGHTS, STATUS, END_GAME, CLOSE, MUTE };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"sound",    "lights", "status",
                                              "end_game", "close",  "mute"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"drawer", "header", "close",       "mute", "sound",
                                              "lights", "status", "status_bulb", "end",  "tab"};

    /// What the rows show under their names, which the host sets from the machine's state.
    struct Status {
        const char* sound = "";     // such as the volumes
        const char* lights = "";    // such as the brightnesses
        const char* devices = "";   // such as the count of failed devices
        bool fault = false;         // a device has failed, so the Status row's bulb lights red
        bool muted = false;         // the sound is muted, so the mute button shows it
    };

    /// Runs when the player chooses an item.
    ///
    /// @param item     The item.
    /// @param context  What build() took.
    using Chosen = void (*)(Item item, void* context);

    EdgeMenuView() = default;
    virtual ~EdgeMenuView() = default;
    EdgeMenuView(const EdgeMenuView&) = delete;
    EdgeMenuView& operator=(const EdgeMenuView&) = delete;

    /// Creates the hint and the closed drawer inside @p parent, both out of sight.
    ///
    /// A second call does nothing.
    ///
    /// @param parent   A full-screen object, such as the host's layer.
    /// @param chosen   Runs when the player chooses an item. nullptr chooses nothing.
    /// @param context  Handed to @p chosen.
    /// @note           The main loop calls it, after the screen's begin().
    void build(lv_obj_t* parent, Chosen chosen, void* context);

    /// Sets what the rows show under their names.
    ///
    /// The view copies the texts.
    void show(const Status& status);

    /// Fades the gold tab and the drawer's edge in, for a finger that came down at the right edge.
    ///
    /// Does nothing while the menu is open.
    void hint();

    /// Lets the hint stand for HINT_STAY_MS and then fade in HINT_FADE_MS, for a finger at the
    /// right edge that lifted or rested.
    void releaseHint();

    /// Moves the drawer's left edge to the finger, for a swipe on its way. The hint goes at once.
    ///
    /// @param x  The finger's x. The drawer stays between closed and open.
    void follow(uint16_t x);

    /// Snaps the drawer open or back in SNAP_MS once the swipe's finger lets go.
    ///
    /// @param x  Where the finger left the screen. Past half the drawer's width opens it.
    /// @return   Whether the menu is open.
    bool letGo(uint16_t x);

    /// Snaps an open drawer back in SNAP_MS, for a tap on the game or 20 s without a touch.
    ///
    /// A finger that drags the open drawer to the right moves it with itself. Let go past half the
    /// drawer's width, the drawer snaps back as close() does, and before that it snaps open again.
    /// A drag chooses no item.
    void close();

    /// Brings the drawer and the hint in front of everything else on the parent, so overlays the
    /// host placed after build(), such as the status bulb, stay beneath the menu.
    void raise();

    /// Gets whether the menu is open or snapping open.
    bool isOpen() const { return open; }

    /// Gets the drawer's left edge, SCREEN_WIDTH_PX while it is out of sight.
    int32_t menuLeft() const;

    /// Gets how opaque the hint is, LV_OPA_TRANSP while it is out of sight.
    lv_opa_t hintOpacity() const;

    /// Gets the objects of the build, one for each widget of edge-menu-view.yml.
    ///
    /// @note The objects stay valid while the parent of the build stands.
    const Slide& built() const { return slide; }

    /// Names the item of a press to the host, unless the finger drags the drawer.
    void pressed(uint8_t action, int32_t value) override;

private:
    /// Moves the drawer's left edge to @p x, at once or in SNAP_MS.
    void moveTo(int32_t x, bool snap);

    /// Fades the tab and the drawer to @p to in @p ms, after @p delayMs.
    ///
    /// @param step  The function that sets each step's opacity, one for fading in and one for
    ///              fading out, so each replaces only a fade of its kind.
    void fade(lv_anim_exec_xcb_t step, lv_opa_t to, uint32_t delayMs, uint32_t ms);

    /// Stops every fade of the tab and the drawer where it stands.
    void stopFades();

    static void faded(lv_anim_t* a);
    static void dragged(lv_event_t* e);

    Slide slide;
    /// Gets the drawer's left edge out of sight, at the screen's right edge.
    int32_t closedX() const { return SCREEN_WIDTH_PX; }

    /// Gets the drawer's left edge while it is open, its whole width in sight.
    int32_t openX() const { return SCREEN_WIDTH_PX - drawerWidth; }

    lv_obj_t* drawer = nullptr;
    int32_t drawerWidth = 0;   // as edge-menu-view.yml gives it
    lv_obj_t* tab = nullptr;
    lv_obj_t* soundRow = nullptr;
    lv_obj_t* lightsRow = nullptr;
    lv_obj_t* statusRow = nullptr;
    lv_obj_t* statusBulb = nullptr;
    lv_obj_t* muteSymbol = nullptr;   // the mute button's speaker
    Chosen chosen = nullptr;
    void* context = nullptr;
    bool open = false;
    int32_t pressX = 0;      // where the finger came down on the open drawer
    bool dragging = false;   // the finger on the drawer drags it, so its lift chooses nothing
};
