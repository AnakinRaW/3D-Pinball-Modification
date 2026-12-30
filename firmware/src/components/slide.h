// A slide is a list of widgets that becomes LVGL objects on the screen: labels, pictures, videos,
// sequences of pictures, rectangles, stacks that line their widgets up, and the controls of the
// host's screens. SlideLayout holds the widgets with their places and their parameters, and Slide
// builds them into any object it is handed, such as a mode's slide, the game's overlay or a host
// view. A widget with a name is found by it, so its user changes it before a build and follows
// its presses after one. A label shows each value its text names in braces, such as "{score}", and
// follows its changes.
//
// Design: docs/firmware/game-files.md, Screen.
#pragma once
#include "components/controls.h"
#include "components/yaml-tree.h"
#include <lvgl.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/// What a widget is.
enum class WidgetKind : uint8_t {
    LABEL,                 // a text in one of the host's fonts
    IMAGE,                 // a picture file
    VIDEO,                 // a video that plays in the widget's place
    ANIMATION,             // picture files shown one after another
    RECT,                  // a rectangle in a color of the palette, holding widgets
    STACK,                 // widgets lined up in a row or a column
    BUTTON,                // a plaque button of the host's screens
    CARD,                  // a card of the host's screens, holding widgets below its title strip
    BULB,                  // a warning light
    SUNBURST_BACKGROUND,   // the host's turning sunburst across the whole parent
    BACKDROP,              // a cover across the whole parent that dims it and takes every touch
    HEADER,                // the host's red band with its title over a strip of marquee bulbs
    HEADER_BUTTON,         // a button at an end of a header's band
    TILE,                  // a velvet plaque rimmed in the color of a tone, holding widgets
    PLAQUE,                // a list row's velvet plaque, lining up its widgets as a stack does
    SCROLL_LIST,           // a list that a finger scrolls, with a fade at an edge where more lies
    ROW,                   // a list row with a title, a line of detail and a chevron
    TOGGLE,                // a row with its title and a switch
    LEVEL,                 // a name with its value over a slider
    PROGRESS,              // a bar that fills from 0 to 100 %
    PAGER,                 // a row of small bulbs with one lit
    TOUCH_MARK,            // the mark of the touch calibration
    KEY,                   // a key of a keyboard, holding widgets
    SCORE_LINE,            // a line of a list of scores, holding widgets
    CURTAIN,               // a stage curtain over the parent's whole height
    VALANCE,               // the stage's valance across the parent's top
    LETTERING,             // gold text with a red outline and a shadow
    TAG,                   // a gold tag with its text
    COMPASS,               // a gold ring with a needle that a view turns
    PLAYERS,               // the players of a running game, built from a template file
};

/// How many kinds of widget there are, PLAYERS being the last.
constexpr uint8_t WIDGET_KINDS = uint8_t(WidgetKind::PLAYERS) + 1;

/// Whether a stack or a list scrolls and how it shows that more lies beyond its edge. KIND keeps
/// what the widget's kind does: a stack keeps every widget in sight, and a list shows arrows.
enum class WidgetScroll : uint8_t { KIND, NONE, ARROWS, BAR };

/// Where a widget stands along one axis of its parent: at the start, which is the left or the top
/// edge, in the middle, at the end, which is the right or the bottom edge, or across the whole
/// parent.
enum class WidgetAlign : uint8_t { START, CENTER, END, STRETCH };

/// Room on the four sides of a widget, a margin outside it or a padding inside it, in pixels.
struct Spacing {
    int32_t left = 0;
    int32_t top = 0;
    int32_t right = 0;
    int32_t bottom = 0;
};

/// What an animation of a widget changes.
enum class AnimatedProperty : uint8_t { NONE, X, Y, OPACITY, WIDTH, HEIGHT };

/// How an animation's speed runs from its start to its target.
enum class Ease : uint8_t {
    LINEAR,   // the same speed throughout
    IN,       // starts slow and speeds up
    OUT,      // starts fast and slows down
    IN_OUT,   // starts slow, speeds up and slows down again
};

/// Moves one property of a widget from a start to a target over a time.
struct WidgetAnimation {
    AnimatedProperty property = AnimatedProperty::NONE;
    Ease ease = Ease::LINEAR;
    bool back = false;      // goes back to the start after reaching the target
    bool repeat = false;    // runs over and over
    bool hasFrom = false;   // a transition without from starts where the widget stands
    int32_t from = 0;
    int32_t to = 0;
    uint16_t ms = 0;        // the time from start to target
    uint16_t delayMs = 0;   // the wait before it starts
};

/// An animation of a host's widget that its view starts by name, such as the curtain's "close".
struct SlideTransition {
    const char* name = "";
    uint16_t widget = 0;   // the widget's place in the layout's order
    WidgetAnimation move;
};

/// One widget with its place, its size and its parameters. A parameter a kind does not take stays
/// at its default.
struct SlideWidget {
    WidgetKind kind = WidgetKind::RECT;
    const char* name = "";      // "" for none
    const char* onPress = "";   // a host's file: the view's action a press reports, "" for none
    const char* repeat = "";    // a host's file: the view's list, one build for each item
    const char* content = "";   // a host's file: the file the view builds inside it, "" for none
    // The state whose look this entry holds for the widget before it, "" for a widget. A build
    // takes it in place of that widget while the widget is in the state, and builds it never else.
    const char* state = "";
    uint16_t end = 0;    // one past the widget's last widget inside it, in the layout's order
    uint8_t depth = 0;   // 0 for a widget of the layout's top
    int32_t x = 0;
    int32_t y = 0;
    int32_t width = LV_SIZE_CONTENT;   // pixels, lv_pct() or LV_SIZE_CONTENT
    int32_t height = LV_SIZE_CONTENT;
    WidgetAlign hAlign = WidgetAlign::START;   // along the parent's width
    WidgetAlign vAlign = WidgetAlign::START;   // along the parent's height
    Spacing margin;                 // the room from the edge it aligns to, or around it in a stack
    bool hidden = false;            // built, but not shown
    bool skip = false;              // not built, with its widgets, as a context's adjust() sets it
    uint8_t grow = 0;               // its share of a stack's free room, 0 for none
    bool overflowVisible = false;   // draws past its edges, such as a bulb's glow
    bool floating = false;          // stands outside a stack's order, aligned on the stack
    bool clickable = false;         // a rectangle that takes the touch
    int32_t glow = 0;               // a rectangle's or a curtain's glow in pixels, 0 for none
    uint32_t glowColor = controls::color::BULB;
    uint8_t glowOpacity = LV_OPA_COVER;
    static constexpr uint32_t NO_GRADIENT = 0xFFFFFFFF;
    uint32_t gradient = NO_GRADIENT;   // a rectangle's color at its foot, fading down from its fill
    int32_t outline = 0;               // a lettering's red outline in pixels

    // A label's text, a button's text, a card's title, or a picture's or a video's file.
    const char* text = "";
    const lv_font_t* font = &montserrat_bold_14;
    uint32_t color = controls::color::CREAM;   // a label's text, a rectangle's fill
    uint8_t opacity = LV_OPA_COVER;
    bool wrap = false;      // a label breaks its text at its width
    bool recolor = false;   // a label takes colors written "#78ffe6 12,340#"
    lv_text_align_t textAlign = LV_TEXT_ALIGN_AUTO;
    int32_t letterSpace = 0;   // a label's room between two letters
    bool dots = false;         // a label cuts its text at its width with dots
    bool scroll = false;       // a label moves a text wider than itself to and fro on one line
    WidgetScroll scrolls = WidgetScroll::KIND;   // a stack or a list scrolls
    int32_t radius = 0;
    uint32_t borderColor = controls::color::GOLD;
    int32_t borderWidth = 0;
    lv_border_side_t borderSide = LV_BORDER_SIDE_FULL;   // the sides a rectangle's rim runs along

    controls::Plaque plaque = controls::Plaque::GOLD;
    controls::Tone tone = controls::Tone::NOTE;
    controls::Light light = controls::Light::LIT;
    bool dim = true;           // the faint rays behind a page
    bool shade = true;         // a backdrop that dims, false for one that only takes the touch
    bool loop = true;          // a video or an animation starts again at its end
    bool centered = true;      // a header's title in the band's middle, false at its left
    bool right = false;        // a header button at the band's right end
    const char* symbol = "";   // a symbol before a header button's or a label's text, a row's icon
    bool icon = false;         // a row keeps room for its icon before its texts
    uint32_t iconColor = controls::color::CREAM;   // a row's icon
    const char* detail = "";                       // a row's second line
    bool on = false;                               // a switch stands on
    controls::Fill fill = controls::Fill::SOUND;   // a level's fill
    int32_t value = 0;      // a level's or a bar's value, a pager's lit bulb, a strip's show
    uint8_t pages = 1;      // a pager's bulbs
    uint16_t scale = 100;   // a label's size in percent, grown from its top left corner
    bool lit = false;       // a key of a choice made before, a score line of a new score
    bool dark = false;      // a score line on the stage's near-black, false on a page's velvet

    lv_flex_flow_t flow = LV_FLEX_FLOW_COLUMN;
    uint8_t columns = 0;   // a stack's grid columns, 0 for a flow
    int32_t gap = 0;
    int32_t rowGap = -1;   // between two rows of a wrapping stack or a grid, -1 for gap
    Spacing padding;       // the room between a container's edges and the widgets inside
    lv_flex_align_t mainAlign = LV_FLEX_ALIGN_START;    // along the stack
    lv_flex_align_t crossAlign = LV_FLEX_ALIGN_START;   // across it

    uint16_t firstFrame = 0;   // an animation: its first picture among the layout's frames
    uint8_t frames = 0;        // an animation: how many pictures it shows
    uint16_t frameMs = 0;      // an animation: how long each picture shows

    WidgetAnimation animate;

    /// Gets whether the widget has @p n as its name.
    bool is(const char* n) const { return strcmp(name, n) == 0; }
};

/// The widgets of one slide or one host view, in the memory its user gives.
class SlideLayout {
public:
    /// Creates an empty layout.
    ///
    /// @param widgets      Holds the widgets. It stays with the layout for its whole life.
    /// @param count        How many widgets @p widgets holds.
    /// @param text         Holds the names, the texts and the list of the animations' pictures.
    ///                     It stays with the layout for its whole life.
    /// @param textBytes    The size of @p text.
    /// @param moves        Holds the transitions, nullptr for none. It stays with the layout for
    ///                     its whole life.
    /// @param moveCount    How many transitions @p moves holds.
    SlideLayout(SlideWidget* widgets, uint16_t count, char* text, size_t textBytes,
                SlideTransition* moves = nullptr, uint8_t moveCount = 0);

    /// Creates a layout without memory, which holds no widget until assign().
    SlideLayout() = default;

    SlideLayout(const SlideLayout&) = delete;
    SlideLayout& operator=(const SlideLayout&) = delete;

    /// Gives the layout memory, empty, in place of what it held.
    ///
    /// @param room       Holds the widgets. It stays with the layout until the next assign().
    /// @param count      How many widgets @p room holds.
    /// @param text       Holds the names, the texts and the list of the animations' pictures. It
    ///                   stays with the layout until the next assign().
    /// @param textBytes  The size of @p text.
    /// @param moves      Holds the transitions, nullptr for none. It stays with the layout until
    ///                   the next assign().
    /// @param moveCount  How many transitions @p moves holds.
    void assign(SlideWidget* room, uint16_t count, char* text, size_t textBytes,
                SlideTransition* moves = nullptr, uint8_t moveCount = 0);

    /// Empties the layout.
    void clear();

    /// Moves the widgets to other memory and ends their room at the widgets the layout holds.
    ///
    /// The texts and the transitions stay, since a widget points only into them. A later add()
    /// finds no room until the next assign().
    ///
    /// @param to  Takes size() widgets. It lies below the widgets' memory, at it, or apart from
    ///            it.
    void moveWidgets(SlideWidget* to);

    /// Gets how many widgets the layout holds.
    uint16_t size() const { return used; }

    /// Gets a widget by its place in the layout's order, in which a widget's widgets follow it.
    SlideWidget& operator[](uint16_t i) { return widgets[i]; }
    const SlideWidget& operator[](uint16_t i) const { return widgets[i]; }

    /// Gets the first widget of a name.
    ///
    /// @return  nullptr where no widget has @p name.
    const SlideWidget* named(const char* name) const;

    /// Gets the place of the first widget of a name, or NONE.
    uint16_t find(const char* name) const;

    /// Adds a widget at the end of the layout.
    ///
    /// @return  The new widget at its defaults, nullptr once the layout is full.
    SlideWidget* add();

    /// Copies a text into the layout.
    ///
    /// @param s       The text.
    /// @param length  How many characters of @p s count.
    /// @return        The copy, nullptr once the room for text is full, which the frames share.
    const char* keep(const char* s, size_t length);

    /// Gets a frame of an animation, the file of one of its pictures.
    ///
    /// @param i  The frame's place among the layout's frames, from SlideWidget::firstFrame.
    const char* frame(uint16_t i) const { return i < frameCount ? frameEnd()[-1 - i] : ""; }

    /// Copies the file of a frame of an animation into the layout and adds the frame.
    ///
    /// The frames take their places from the end of the room for text, and the texts from its
    /// start.
    ///
    /// @param file    The file's name.
    /// @param length  How many characters of @p file count.
    /// @return        False where the room for text lacks room for the name and the frame's place.
    bool addFrame(const char* file, size_t length);

    /// Gets how many frames the layout holds.
    uint16_t frameTotal() const { return frameCount; }

    /// Adds a transition at the end of the layout.
    ///
    /// @return  The new transition at its defaults, nullptr once the room for transitions is full.
    SlideTransition* addTransition();

    /// Gets how many transitions the layout holds.
    uint8_t transitionTotal() const { return moveUsed; }

    /// Gets a transition by its place, in the order the file gives them.
    const SlideTransition& transition(uint8_t i) const { return moves[i]; }

    static constexpr uint16_t NONE = 0xFFFF;   // no widget

private:
    /// Gets the end of the room for text, rounded down to a frame's place, where frame 0 stands
    /// just below.
    const char** frameEnd() const;

    /// Gets how many bytes of the room for text lie below the frames.
    size_t textRoom() const;

    SlideWidget* widgets = nullptr;
    uint16_t capacity = 0;
    char* pool = nullptr;
    size_t poolBytes = 0;
    uint16_t used = 0;
    size_t textUsed = 0;
    uint16_t frameCount = 0;
    SlideTransition* moves = nullptr;
    uint8_t moveCapacity = 0;
    uint8_t moveUsed = 0;
};

/// What a slide asks its user for: the values its labels show in braces, its pictures and its
/// videos. A user without a kind of these keeps the defaults, which give none.
class SlideContext {
public:
    /// Gets the value a label shows for a name in braces.
    ///
    /// @param name  The name inside the braces, such as "score".
    /// @return      The value's subject, an integer or a text, nullptr where there is no such
    /// value.
    virtual lv_subject_t* value(const char* name);

    /// Creates an image of a picture file inside @p parent.
    ///
    /// @param file  The picture file as the widget names it.
    /// @return      The image, nullptr where the picture cannot show.
    virtual lv_obj_t* picture(lv_obj_t* parent, const char* file);

    /// Plays a video in @p viewport.
    ///
    /// @param name  The video's name as the widget names it.
    /// @param loop  Plays it over and over.
    virtual void video(lv_obj_t* viewport, const char* name, bool loop);

    /// Gets how many items a list the user hands over holds, since a widget with repeat builds
    /// once for each item.
    ///
    /// @param list  The widget's repeat, such as "tiles".
    /// @return      The items, 0 for a list the user does not know.
    virtual uint16_t items(const char* list);

    /// Changes a widget for one build, such as its text or whether it is built.
    ///
    /// The slide hands over a copy of the layout's widget and builds the copy, so the layout stays
    /// as it was read.
    ///
    /// @param w     The copy. Its skip leaves it out with its widgets.
    /// @param item  The item of the nearest list the widget is built for, 0 outside a list.
    virtual void adjust(SlideWidget& w, uint16_t item);

    /// Runs once the widgets of an item are built, while Slide::object() gives that item's objects.
    virtual void itemBuilt(const char* list, uint16_t item);

    /// Gets whether a widget is in a state for one build, so it builds with the state's look.
    ///
    /// The slide asks for each state the widget's file gives it, in the file's order, and takes
    /// the first the widget is in. adjust() then changes that look.
    ///
    /// @param w      The widget as its file gives it.
    /// @param state  The state's name, such as "turn".
    /// @param item   The item of the nearest list the widget is built for, 0 outside a list.
    virtual bool inState(const SlideWidget& w, const char* state, uint16_t item);

protected:
    ~SlideContext() = default;
};

/// Takes the objects of the widgets that name an action with on_press, while a slide builds them.
class SlidePresses {
public:
    /// Runs for each object built for a widget whose onPress names an action.
    ///
    /// @param w       The widget.
    /// @param object  The object built for it.
    /// @param item    The item of the nearest list the widget is built for, 0 outside a list.
    virtual void pressable(const SlideWidget& w, lv_obj_t* object, uint16_t item) = 0;

protected:
    ~SlidePresses() = default;
};

/// Builds the widgets of a layout into an LVGL object and finds the objects it built by name.
class Slide {
public:
    static constexpr uint8_t GRID_COLUMNS = 6;   // a decision: the most columns of a grid
    static constexpr uint8_t GRID_ROWS = 16;     // a decision: the most rows of a grid

    Slide() = default;
    Slide(const Slide&) = delete;
    Slide& operator=(const Slide&) = delete;
    ~Slide();

    /// Builds every widget of @p layout into @p parent, each as @p context's adjust() changes it.
    ///
    /// The objects stay with @p parent, which deletes them with itself. A label whose text holds
    /// names in braces, such as "{hits} of {target}", shows the value @p context gives for each and
    /// follows their changes. A name without a value stays as it is written. The values have to
    /// stand as long as the labels. A widget with repeat builds once for each of the items
    /// @p context counts, with its widgets.
    ///
    /// The objects' places take a pointer for each widget of @p layout from LVGL's heap, which
    /// they keep until the next build or forget(). Where the heap lacks that room, nothing is
    /// built.
    ///
    /// @param parent   The object the widgets go into, such as a slide, the overlay or a view.
    /// @param layout   The widgets. The slide reads it during the call alone and changes nothing.
    /// @param context  Gives the values, the pictures, the videos, the lists and the changes.
    /// @param presses  Takes the object of each widget with on_press, nullptr for none.
    /// @return         The widgets built.
    uint16_t build(lv_obj_t* parent, const SlideLayout& layout, SlideContext& context,
                   SlidePresses* presses = nullptr);

    /// Gets the object built for the widget at a place in the layout.
    ///
    /// A widget built once for each item of a list gives the object of the last item built.
    ///
    /// @return  nullptr for a widget skipped or not built.
    lv_obj_t* object(uint16_t i) const { return i < places ? objects[i] : nullptr; }

    /// Gets the object built for the first widget of a name in the layout of the last build.
    ///
    /// @return  nullptr where no widget has @p name or it was skipped.
    lv_obj_t* object(const char* name) const;

    /// Gets how many widgets of the last build LVGL's heap had no room for, every widget of the
    /// layout where it had none for the build's places or the build had no parent. A widget
    /// missing counts once, with the widgets inside it.
    uint16_t missed() const { return missing; }

    /// Forgets the objects of the last build, as after its parent was deleted, and gives their
    /// places back to LVGL's heap.
    void forget();

    /// Runs once the last animation a play() started ends.
    using Done = void (*)(void* user);

    /// Starts every transition of a name on the objects of the last build.
    ///
    /// A transition without a start moves from where its object stands. An animation of the same
    /// property that still runs on the object stops without reaching its end. A widget built once
    /// for each item of a list moves the object of the last item built.
    ///
    /// @param name  The transition's name, such as "close".
    /// @param now   True puts each object at its target at once.
    /// @param done  Runs once the last of the transitions ends, at once where none moves. nullptr
    ///              for nothing.
    /// @param user  Handed to @p done.
    /// @note The layout of the last build has to stand.
    void play(const char* name, bool now = false, Done done = nullptr, void* user = nullptr);

    /// Stops every transition of a name that still runs, and leaves each object where it stands.
    ///
    /// A play() that waits for one of them tells no one.
    ///
    /// @param name  The transition's name, such as "close".
    /// @note The layout of the last build has to stand.
    void stop(const char* name);

    /// Gets how long the transitions of a name take together, the longest with its delay.
    ///
    /// @return  Milliseconds, 0 where the layout of the last build holds no transition of @p name.
    uint32_t length(const char* name) const;

    /// Takes each object a build creates, with the widget's place in the layout.
    using Watch = void (*)(const Slide& slide, uint16_t i, lv_obj_t* object);

    /// Hands every object any slide builds to @p w, nullptr for none.
    ///
    /// A build opens by handing @p w SlideLayout::NONE and no object. A widget built once for each
    /// item of a list hands over the object of every item.
    static void watch(Watch w) { watcher = w; }

private:
    friend class SlideBuild;

    lv_obj_t* buildWidget(lv_obj_t* parent, uint16_t owner, uint16_t i, uint16_t end,
                          const SlideWidget& w, const SlideLayout& layout, SlideContext& context);
    lv_obj_t* create(lv_obj_t* parent, const SlideLayout& layout, const SlideWidget& w,
                     SlideContext& context);
    void place(lv_obj_t* o, const SlideWidget& w);
    void fitScrolls(lv_obj_t* root);
    static void animate(lv_obj_t* o, const WidgetAnimation& a);
    static bool start(lv_obj_t* o, const WidgetAnimation& a, int32_t from, lv_anim_t& anim);
    static void ended(lv_anim_t* a);

    static Watch watcher;

    const SlideLayout* built = nullptr;
    lv_obj_t** objects = nullptr;   // in LVGL's heap, a place for each widget of the last build
    uint16_t places = 0;
    uint16_t missing = 0;   // the widgets of the last build LVGL's heap had no room for
    Done done = nullptr;
    void* doneUser = nullptr;
    lv_obj_t* waiting = nullptr;   // the object of the animation done waits for
    lv_anim_exec_xcb_t waitingExec = nullptr;
};

/// Builds the widgets of a layout into a slide in steps, so a layout with many widgets spreads
/// over several passes of the main loop. One object serves any slide, one build at a time.
class SlideBuild {
public:
    /// The deepest place of a widget in a layout, as the slide reader follows it.
    static constexpr uint8_t DEPTH = 7;   // a decision: one more than the deepest host layout
    /// The budget of a step that builds every widget left.
    static constexpr uint32_t WHOLE = UINT32_MAX;

    SlideBuild() = default;
    SlideBuild(const SlideBuild&) = delete;
    SlideBuild& operator=(const SlideBuild&) = delete;

    /// Starts building the widgets of @p layout into @p parent for @p slide, as Slide::build()
    /// builds them, and builds no widget yet.
    ///
    /// The slide forgets the objects of its last build and takes a place for each widget of
    /// @p layout from LVGL's heap. Without @p parent or without that room the build has ended at
    /// once, with every widget missed. A build that has not ended is given up first.
    ///
    /// @param slide    Takes the objects. It stays in place until the build has ended.
    /// @param layout   The widgets. It stays in place and unchanged until the build has ended.
    /// @param context  Stays in place until the build has ended.
    /// @param presses  Stays in place until the build has ended, nullptr for none.
    void start(Slide& slide, lv_obj_t* parent, const SlideLayout& layout, SlideContext& context,
               SlidePresses* presses = nullptr);

    /// Builds widgets one after another within @p budgetUs, at least one.
    ///
    /// A further widget starts only where the slowest widget of the build so far would end inside
    /// the budget. A build whose slide forgot its objects meanwhile ends without a further widget.
    ///
    /// @param budgetUs  The time the call may take. WHOLE builds every widget left.
    /// @return          True once every widget is built and the build has ended, also for a build
    ///                  that was never started.
    bool step(uint32_t budgetUs);

    /// Gets the slide of a build that has not ended, nullptr for none.
    Slide* slide() const { return depth > 0 ? target : nullptr; }

    /// Ends a build that has not ended where it stands. The objects built so far stay with their
    /// slide and its parent.
    void cancel() { depth = 0; }

    /// Gets how many widgets the build has built so far.
    uint16_t count() const { return built; }

private:
    /// A frame of a list builds the widgets from next up to to into parent. A frame of a repeated
    /// widget builds the widget at next once for each of its items, and a frame of its widgets
    /// lies on it while one item builds.
    struct Frame {
        lv_obj_t* parent;
        uint16_t owner;   // the widget whose widgets the frame builds, NONE for the top
        uint16_t next;
        uint16_t to;
        bool repeated;
        uint16_t item;    // a repeated widget's next item
        uint16_t items;   // a repeated widget's items, as its context counts them
    };
    /// A list and a repeated widget at each depth, and the top.
    static constexpr uint8_t FRAMES = 2 * DEPTH + 1;

    /// Gets the item of the nearest repeated widget below frame @p d, which counted it on already.
    uint16_t itemOf(uint8_t d) const;

    Slide* target = nullptr;
    lv_obj_t** objects = nullptr;   // the slide's places this build fills
    const SlideLayout* layout = nullptr;
    SlideContext* context = nullptr;
    SlidePresses* presses = nullptr;
    Frame frames[FRAMES] = {};
    uint8_t depth = 0;
    uint16_t built = 0;
    uint32_t slowestUs = 0;   // the longest a widget of this build took
    // The copy of the widget being built, which the context changes for this build.
    SlideWidget w;
};
