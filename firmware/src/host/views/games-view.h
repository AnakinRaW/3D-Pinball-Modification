// Draws the game choice, the host's screen while no game runs: a ring of cards, one per game with
// its cover, its name and its high score, and Play. The neighbors peek in at both sides. The ring
// follows a finger that drags it and snaps to the next card once let go, a tap on a neighbor turns
// it as well, and the last game leads back to the first. A press of one flipper button turns it
// as well, and a press of both presses Play. A card that stands a moment in the middle
// asks for its game's preview, which the host plays in the card's cover. The card of a game
// that needs a part the machine lacks carries a warning triangle, which reports a tap, and the game
// still starts.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "view.h"

/// The game choice under the PINBALL header, with the gear for Menu, the speaker that mutes
/// the sound beside it, and the status bulb while a device is failed. The layout comes from
/// games-view.yml, each card of the ring from the file the ring names with content.
class GamesView : public View {
public:
    static constexpr uint32_t SLIDE_MS = 150;   // a decision: a page's slide
    static constexpr int32_t SNAP_PX = 56;      // a drag this far turns the ring, else it goes back
    static constexpr uint32_t PREVIEW_MS = 500;     // a decision: a card's stand before its preview
    static constexpr int32_t PREVIEW_WIDTH = 220;   // a preview's frame, the cover inside the rim
    static constexpr int32_t PREVIEW_HEIGHT = 64;

    /// What the player can press.
    enum Action : uint8_t { PLAY, SETTINGS, STATUS, SHOWN, PREVIEW, MUTE, RULES, SETUP, NEEDS };
    /// The names on_press takes for the actions, nullptr for an action no press reports.
    static constexpr const char* ACTIONS[] = {"play", "settings", "status", nullptr, nullptr,
                                              "mute", "rules",    "setup",  nullptr};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"ring",  "status", "settings", "mute",
                                              "pages", "play",   "rules",    "setup"};
    /// The widget the cards stand in, which names the layout file of a card with content.
    static constexpr const char* RING = "ring";
    /// The widgets the view needs in the layout file of a card.
    static constexpr const char* CARD_WIDGETS[] = {
        "card", "cover", "picture",     "rays",       "modes",    "custom", "band", "name",
        "best", "score", "broken_name", "error_bulb", "error_at", "error",  "lacks"};

    /// A game's card.
    struct Game {
        const char* name = "";         // in capitals
        int64_t highScore = 0;         // the best of the list the game's setup plays for
        bool ranked = false;           // the list holds an entry, so the card shows the best
        bool times = false;            // the list keeps times, the shortest first
        const char* modes = "";        // the modes picked away from the game's start, "" for none
        bool custom = false;           // a setting stands away from its default
        bool setup = false;            // the game offers options, so the setup button shows
        const void* cover = nullptr;   // the cover picture for lv_image_set_src(), nullptr for none
        bool lacks = false;            // the machine lacks a part the game needs
        bool broken = false;           // the loader rejected the game's game.yml
        const char* errorAt = "";      // where, such as "game.yml line 42"
        const char* error = "";        // the first error
    };

    /// Builds the choice into @p parent with the card of @p shown in the middle.
    ///
    /// The view keeps @p games, which stay valid while the view is open.
    ///
    /// @param count    The games, at least 1. The built-in game is the first.
    /// @param fault    A device is failed, so the status bulb shows.
    /// @param muted    The sound is muted, so the speaker shows crossed out.
    /// The flipper buttons turn the ring, and both pressed briefly press Play. Both held
    /// FlipperFocus::HOLD_MS move the focus off the ring onto the info button, where one button
    /// moves it along the setup button, Play and the info button. Both held again send it back to
    /// the ring.
    ///
    /// @param pressed  Runs with PLAY and the game's index, RULES with the index for the info
    ///                 button right of Play, SETUP with the index for the setup button left of
    ///                 it, SETTINGS for the gear, MUTE for the
    ///                 speaker, STATUS for the status bulb, SHOWN with the index once another card
    ///                 stands in the middle, and PREVIEW with the index once a card that can start
    ///                 has stood PREVIEW_MS in the middle, once for each time it comes there, and
    ///                 NEEDS with the index for the warning triangle.
    void build(lv_obj_t* parent, const Game* games, uint8_t count, uint8_t shown, bool fault,
               bool muted, Pressed pressed, void* context);

    /// Shows the speaker crossed out while the sound is muted.
    void setMuted(bool muted);

    /// Turns the ring by one card in SLIDE_MS, to the next game or the one before.
    ///
    /// Does nothing while the ring turns or with a single game.
    void step(bool forward);

    /// Moves the ring by @p dx pixels from where it stands, as a finger dragging it does. The ring
    /// stays within one card either way.
    ///
    /// Does nothing while the ring turns or with a single game.
    void drag(int32_t dx);

    /// Lets the dragged ring go: it turns by one card once dragged SNAP_PX or more, and slides back
    /// otherwise.
    void letGo();

    /// Gets how far the ring stands from its rest, negative toward the next game.
    int32_t offset() const;

    /// Gets the index of the card in the middle.
    uint8_t shown() const { return index; }

    /// Gets whether the flipper buttons turn the ring, false while they move the focus along the
    /// buttons below it.
    bool onRing() const { return ringFocus; }

    /// Gets the cover of the card in the middle, PREVIEW_WIDTH × PREVIEW_HEIGHT, the viewport for
    /// its game's preview.
    ///
    /// A video in it moves with the card and ends once the ring has turned to another card.
    ///
    /// @return  Null while the ring is dragged or turns, and while the view is closed.
    lv_obj_t* preview() const;

    /// Gets the objects of the last build, one for each widget of games-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

    /// Gets the objects of the cards the ring shows, one for each widget of the card's file, those
    /// of a card from the last card built.
    ///
    /// @note The objects stay valid until the ring turns or the view closes.
    const Slide& builtCards() const { return cards; }

    /// Reports a press, Play with the index of the game in the middle.
    void pressed(uint8_t action, int32_t value) override;

private:
    /// Fills the card's file for each card of the ring and binds each card built.
    class Cards final : public SlideContext {
    public:
        explicit Cards(GamesView& view) : view(&view) {}
        uint16_t items(const char* list) override;
        void adjust(SlideWidget& w, uint16_t item) override;
        void itemBuilt(const char* list, uint16_t item) override;
        lv_obj_t* picture(lv_obj_t* parent, const char* file) override;

    private:
        /// Takes the side and the game of the card at @p item of the ring.
        void turnTo(uint16_t item);

        GamesView* view;
        int32_t side = 0;   // the card being built, counted from the middle, negative to the left
        const Game* game = nullptr;   // the game of the card being built
        char digits[SCORE_CHARS] = {};
    };

    void adjust(SlideWidget& w, uint16_t item) override;

    /// Places the card of the game in the middle and two on each side of it.
    void place();

    /// Takes the ring's step and its place at rest from the cards built into it.
    void measure();

    /// Gets whether the view is open with its layout built.
    bool ready() const { return isOpen() && ring != nullptr; }

    /// Slides the ring from where it stands to @p to in SLIDE_MS, turning it by @p turn cards.
    void slideTo(int32_t to, int8_t turn);

    /// Waits PREVIEW_MS with the card in the middle before it asks for its preview.
    void awaitPreview();

    /// Ends the wait for the preview, as a finger that takes the ring does.
    void stopAwaiting();

    static void touched(lv_event_t* e);
    static void tapped(lv_event_t* e);
    static void needsTapped(lv_event_t* e);
    static void stepped(lv_event_t* e);
    static void held(lv_event_t* e);
    static void turned(lv_anim_t* a);
    static void waited(lv_anim_t* a);

    Slide slide;
    Slide cards;
    Cards fill{*this};
    const Game* games = nullptr;
    uint8_t count = 0;
    bool failed = false;   // a device is failed, so the status bulb shows
    uint8_t index = 0;
    int8_t turning = 0;                // the step the ring is turning, 0 while it stands
    bool sliding = false;              // the ring slides to a card or back
    controls::Drag finger;             // the finger on a card, which drags the ring or taps
    bool previewed = false;            // the card in the middle has asked for its preview
    lv_obj_t* middleCover = nullptr;   // the cover of the card in the middle
    lv_obj_t* ring = nullptr;
    int32_t cardStep = 0;   // a card's width and the ring's gap, as built
    int32_t restX = 0;      // the ring's x with the middle card centered on the view
    lv_obj_t* pages = nullptr;
    lv_obj_t* muteSymbol = nullptr;
    lv_obj_t* play = nullptr;
    lv_obj_t* setupButton = nullptr;
    lv_obj_t* rules = nullptr;
    bool ringFocus = true;   // the flipper buttons turn the ring
};
