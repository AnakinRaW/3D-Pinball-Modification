// Opens the functions of the screen that only the game host calls to the host. The screen keeps
// them private, so a game cannot call them through its Machine.
//
// Design: docs/firmware/game-abstraction.md, Host.
#pragma once
#include "components/screen.h"
#include <stdint.h>

class ScreenAccess {
public:
    /// What a touch beside every control became: NONE, TAP or HOLD.
    using Gesture = Screen::Gesture;

    /// Where a touch at the right edge stands: NONE, TOUCHED, SWIPING or LET_GO.
    using Edge = Screen::Edge;

    /// Gets whether the screen's picture memory is empty, with every read of a picture or a frame
    /// landed.
    ///
    /// @note  The host starts the next game only once it is true.
    static bool settled(const Screen& screen) { return screen.settled(); }

    /// Deletes the game's slides and the objects on its overlay and its background, releases its
    /// pictures and shows the overlay.
    ///
    /// @note  The host calls it when it switches games, after VideoPlayerAccess::reset().
    static void reset(Screen& screen) { screen.reset(); }

    /// Sets the display up again and sends the whole screen once the display is back.
    ///
    /// @note  Returns at once. The main loop calls it once the display module has its power back.
    static void restart(Screen& screen) { screen.restart(); }

    /// Gets the host's layer, the parent of the host's objects, in front of everything the game
    /// shows.
    static lv_obj_t* hostLayer(Screen& screen) { return screen.hostLayer(); }

    /// Shows or hides the host's layer.
    ///
    /// The hidden layer keeps its objects, which take no touch meanwhile.
    static void showHost(Screen& screen, bool shown) { screen.showHost(shown); }

    /// Gets the slide that shows, nullptr when there is none.
    static lv_obj_t* top(const Screen& screen) { return screen.top(); }

    /// Gets the screen's picture memory, which holds the pictures and the frames read from the
    /// card.
    static PictureMemory& pictures(Screen& screen) { return screen.pictures; }

    /// Gets the last tap or hold once.
    ///
    /// @param at  Where the finger came down, set for a tap or a hold.
    /// @return    The gesture, NONE when there was none since the last call.
    static Gesture takeGesture(Screen& screen, TouchPoint& at) { return screen.takeGesture(at); }

    /// Lets the swipe that opens the host's menu start at the right edge over @p obj, an object of
    /// the host's layer that otherwise keeps every touch, such as a page over a running game.
    static void leaveEdge(lv_obj_t* obj) { Screen::leaveEdge(obj); }

    /// Gets where a touch at the right edge stands, for the host's edge hint and its menu.
    ///
    /// TOUCHED lasts while the finger rests on the edge and has not shown what it is. SWIPING lasts
    /// while the swipe moves. LET_GO comes once after the swipe's finger left the screen, and NONE
    /// follows it.
    ///
    /// @param x  The finger's x, set for TOUCHED and SWIPING. For LET_GO it is where the finger
    ///           left the screen.
    static Edge edge(Screen& screen, uint16_t& x) { return screen.edge(x); }
};
