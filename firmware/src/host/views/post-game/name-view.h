// Draws the keyboard a player types a new name on after a game.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// Whose name a page asks for: the player, the place the score made and the score.
struct NameFor {
    /// The caption of the box naming the player, with room for the longest score.
    static constexpr size_t CAPTION_CHARS = 56;

    uint8_t player = 1;   // 1 to 4
    uint8_t place = 0;    // 1 to 5, 0 where the score missed the list
    int64_t score = 0;

    /// Writes the caption of the box that names the player, the place and the score, such as
    /// "PLAYER 1 · 3RD · 980,120" with the score in cyan.
    void caption(char (&out)[CAPTION_CHARS]) const;
};

/// The keyboard for a new name of up to LETTERS_MAX letters from A to Z. The layout comes from
/// name-view.yml.
class NameView : public View {
public:
    static constexpr uint8_t LETTERS_MAX = 10;   // host-screens.md: a name's letters

    /// What the player can press. KEY comes with the letter, or 0 for delete, and OK with the
    /// name's length. ERASE stays in the view: the delete key reports it, and the view reports KEY
    /// with 0.
    enum Action : uint8_t { SKIP, KEY, OK, ERASE };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"skip", "key", "ok", "erase"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"caption", "field",  "length", "skip",
                                              "letter",  "delete", "ok"};

    /// Builds the keyboard with an empty name.
    void build(lv_obj_t* parent, const NameFor& who, Pressed pressed, void* context);

    /// Gets the name typed so far.
    const char* name() const { return letters; }

    /// Gets the objects of the last build, one for each widget of name-view.yml, those of
    /// a key from Z.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

    /// Types a letter or deletes one, and reports every press.
    void pressed(uint8_t action, int32_t value) override;

private:
    /// Counts the letters of the list letters.
    uint16_t items(const char* list) override;

    /// Fills the caption and the layout's key for each letter.
    void adjust(SlideWidget& w, uint16_t item) override;

    void showName();

    Slide slide;
    const char* caption = "";   // read while build() builds
    char letter[2] = {};        // the letter of the key being built
    char letters[LETTERS_MAX + 1] = {};
    lv_obj_t* field = nullptr;
    lv_obj_t* length = nullptr;
};
