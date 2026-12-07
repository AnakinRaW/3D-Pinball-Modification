// Draws the closed curtain between the host and a game.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// The curtain between the host and a game, with a gold plaque naming where the machine goes. The
/// layout comes from curtain-view.yml, which moves the halves with its transitions close and open.
class CurtainView : public View {
public:
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"plaque", "where"};

    /// Builds the curtain into @p parent, open and hidden with its valance. It has nothing to
    /// press.
    void build(lv_obj_t* parent);

    /// Shows the curtain with its valance and closes it in closeMs(). The plaque shows at once.
    ///
    /// @param name  What the plaque names, such as the game's name, in capitals.
    /// @param at    True closes it at once, as a picture of the closed curtain.
    void close(const char* name, bool at = false);

    /// Opens the curtain in openMs() and then hides it with its valance. The plaque goes at once.
    void open();

    /// Gets whether the curtain is closed or closing.
    bool isClosed() const { return closed; }

    /// Gets how long the curtain takes to close, as the layout's transition close gives it.
    uint32_t closeMs() const { return slide.length("close"); }

    /// Gets how long the curtain takes to open, as the layout's transition open gives it.
    uint32_t openMs() const { return slide.length("open"); }

    /// Gets the objects of the last build, one for each widget of curtain-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Hides the whole curtain once it has opened.
    static void opened(void* user);

    Slide slide;
    lv_obj_t* plaque = nullptr;
    lv_obj_t* where = nullptr;
    bool closed = false;
};
