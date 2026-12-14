// Draws the list of known names a player picks from after a game.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"
#include "host/views/post-game/name-view.h"

/// The known names for a player, the last one entered first and lit, with Other name and Skip. The
/// layout comes from choose-name-view.yml.
class ChooseNameView : public View {
public:
    static constexpr uint8_t NAMES_MAX = 6;   // host-screens.md: the six names entered most often

    /// What the player can press. NAME comes with the name's index.
    enum Action : uint8_t { SKIP, NAME, OTHER };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"skip", "name", "other"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"caption", "turns",  "champion", "record", "skip",
                                              "name",    "player", "last",     "other"};

    /// @param names  The names, the one this player entered last first. A name another player of
    ///               this game took is left out of them.
    /// @param count  The names, up to NAMES_MAX.
    /// @param lit    True lights the first name as the one this player entered last.
    void build(lv_obj_t* parent, const NameFor& who, const char* const* names, uint8_t count,
               bool lit, Pressed pressed, void* context);

    /// Gets the objects of the last build, one for each widget of choose-name-view.yml,
    /// those of a key from the last name.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Counts the names of the list names.
    uint16_t items(const char* list) override;

    /// Fills the box and the layout's key for each name.
    void adjust(SlideWidget& w, uint16_t item) override;

    Slide slide;
    const char* const* names = nullptr;   // read while build() builds
    uint8_t count = 0;
    bool lit = false;
    const NameFor* whom = nullptr;   // read while build() builds
    const char* caption = "";        // read while build() builds
};
