// Draws what follows a game: the list of known names for a player, the keyboard for a new name,
// and the game's high scores with the countdown to the next game.
//
// Design: docs/firmware/host-screens.md, After a game.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "view.h"

/// Whose name a page asks for: the player, the place the score made and the score.
struct NameFor {
    uint8_t player = 1;   // 1 to 4
    uint8_t place = 0;    // 1 to 5, 0 where the score missed the list
    uint32_t score = 0;
};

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
    static constexpr const char* WIDGETS[] = {"caption", "skip", "name", "player", "last", "other"};

    /// @param names  The names, the one this player entered last first.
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
    /// Fills the layout's key for each name.
    class Keys final : public SlideContext {
    public:
        bool entry(const char* list, uint16_t i) override;

        const char* const* names = nullptr;
        uint8_t count = 0;
        bool lit = false;
        SlideWidget* key = nullptr;
        SlideWidget* player = nullptr;
        SlideWidget* last = nullptr;
    };

    Slide slide;
    Keys fill;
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
    static constexpr const char* WIDGETS[] = {"caption", "field",  "cursor", "length",
                                              "skip",    "letter", "delete", "ok"};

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
    /// Fills the layout's key for each letter.
    class Keys final : public SlideContext {
    public:
        bool entry(const char* list, uint16_t i) override;

        SlideWidget* key = nullptr;
        char text[2] = {};   // the letter of the key being built
    };

    void showName();

    Slide slide;
    Keys fill;
    char letters[LETTERS_MAX + 1] = {};
    lv_obj_t* field = nullptr;
    lv_obj_t* cursor = nullptr;
    lv_obj_t* length = nullptr;
};

/// The game's list of high scores, each new entry lit, with Games and Play again. The layout comes
/// from high-scores-view.yml.
class HighScoresView : public View {
public:
    static constexpr uint8_t PLACES = 5;   // host-screens.md: a game's list

    /// What the player can press.
    enum Action : uint8_t { GAMES, PLAY_AGAIN };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"games", "play_again"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"header", "line",   "place", "fresh", "holder",
                                              "score",  "others", "games", "again"};

    /// A place of the list.
    struct Entry {
        const char* name = "";   // "???" for a skipped name
        uint32_t score = 0;
        bool fresh = false;   // entered by this game, so it is lit
    };

    /// @param game     The game's name, in capitals.
    /// @param entries  The list's places, best first.
    /// @param count    The places in use, up to PLACES.
    /// @param others   A line of the players' scores for a game whose scores all missed the list,
    ///                 nullptr otherwise.
    /// @param seconds  The countdown's seconds to Play again.
    void build(lv_obj_t* parent, const char* game, const Entry* entries, uint8_t count,
               const char* others, uint8_t seconds, Pressed pressed, void* context);

    /// Shows the countdown's seconds on Play again.
    void setCountdown(uint8_t seconds);

    /// Gets the objects of the last build, one for each widget of high-scores-view.yml,
    /// those of a line from the last place.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Fills the layout's line for each place and places it below the line before.
    class Lines final : public SlideContext {
    public:
        bool entry(const char* list, uint16_t i) override;

        const Entry* entries = nullptr;
        uint8_t count = 0;
        int32_t top = 0;    // the first line's place from the top
        int32_t step = 0;   // from one line to the next
        SlideWidget* line = nullptr;
        SlideWidget* place = nullptr;
        SlideWidget* fresh = nullptr;
        SlideWidget* holder = nullptr;
        SlideWidget* points = nullptr;
        char digits[SCORE_CHARS] = {};
    };

    Slide slide;
    Lines fill;
    lv_obj_t* again = nullptr;
};
