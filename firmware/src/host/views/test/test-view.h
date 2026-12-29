// The base of the operator test's views. A test view builds its layout file and shows named values
// that its station sets while the page stands: a number or a text in a label's braces, and a number
// that lights a bulb, fills a bar, turns a compass or shows a widget. The view writes its values as
// one line for a computer on the USB port.
//
// Design: docs/firmware/operator-test.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"
#include <stddef.h>
#include <stdint.h>

/// A page of the operator test, filled by named values. A label shows a value by its name in
/// braces, as "{angle} deg". A widget named after a number follows it: a bulb shows the number as a
/// controls::Light, a progress bar fills to it, a compass turns to it in tenths of a degree, and
/// any other widget shows while the number is not 0. A widget built once for each item of a list
/// follows the value named after it with a dot and the item, as "bulb.3".
///
/// The test shows one page at a time, so every test view keeps its values in one room that the view
/// built last holds. A view that another view's build took over keeps its values no more: number()
/// and text() then give 0 and "", and set() is passed over.
class TestView : public View {
public:
    /// What a value holds.
    enum class Kind : uint8_t { NUMBER, TEXT };

    /// A value the view shows.
    struct Value {
        const char* name;   // such as "angle", or "bulb.3" for the bulb of item 3
        Kind kind;
    };

    static constexpr uint8_t VALUES_MAX = 100;   // a decision: the ball sensors' values
    static constexpr uint8_t TEXTS_MAX = 18;     // a decision: the ball sensors' texts
    static constexpr size_t TEXT_CHARS = 32;     // a decision: one text with its end
    /// The start of every line a test view writes.
    static constexpr char LINE_START[] = "TEST ";
    /// Separates the parts of a line: the layout and each name with its value.
    static constexpr char SEPARATOR = '\t';

    /// Builds the view's layout file into @p parent, every number at 0 and every text empty.
    void build(lv_obj_t* parent, Pressed pressed, void* context);

    /// Gets whether the view holds the room for the values, from its build until another view's.
    bool holdsValues() const;

    /// Sets a number, which every widget that follows it shows at once.
    ///
    /// A name the view does not hold, or a text's name, is refused and shows in a debug build.
    void set(const char* name, int32_t number);

    /// Sets a text, cut to TEXT_CHARS - 1 characters.
    ///
    /// A name the view does not hold, or a number's name, is refused and shows in a debug build.
    void setText(const char* name, const char* text);

    /// Gets whether the view holds a value called @p name.
    bool has(const char* name) const { return find(name) < count; }

    /// Gets a number, 0 for a name the view does not hold.
    int32_t number(const char* name) const;

    /// Gets a text, "" for a name the view does not hold.
    const char* text(const char* name) const;

    /// Gets the name of the view's layout file, such as "sea-lion-test-view".
    const char* layout() const { return file; }

    /// Gets the action called @p name, such as "fire": one that on_press names, or one that only
    /// a computer presses, numbered on after them.
    ///
    /// @return  The action's number, or actionsHeld() for a name the view does not hold.
    uint8_t actionOf(const char* name) const;

    /// Gets how many actions the view holds, those of the computer included.
    uint8_t actionsHeld() const { return uint8_t(actionCount + remoteCount); }

    /// Writes the view's values as one line: LINE_START, the layout's name and each value as
    /// name=value, each part after SEPARATOR. A text's SEPARATOR and line breaks become spaces.
    ///
    /// @return  The line's length without its end, 0 where @p room is too small for the whole line.
    size_t line(char* out, size_t room) const;

    /// Gets the objects of the last build, one for each widget of the layout file.
    ///
    /// @note  The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

protected:
    /// Creates a view of a layout file with its values and actions.
    ///
    /// @param layout   The layout file's name. It stays valid while the view lives.
    /// @param values   The values, at most VALUES_MAX, TEXTS_MAX of them texts. They stay valid.
    /// @param actions  The names on_press takes, in the order of the view's actions.
    TestView(const char* layout, const Value* values, uint8_t count, const char* const* actions,
             uint8_t actionCount);

    /// Creates a view of a layout file with the values and actions of two arrays.
    template <size_t V, size_t A>
    TestView(const char* layout, const Value (&values)[V], const char* const (&actions)[A])
        : TestView(layout, values, uint8_t(V), actions, uint8_t(A)) {
        static_assert(V <= VALUES_MAX, "the room holds VALUES_MAX values");
    }

    /// Names the actions that only a computer presses, which no widget of the layout carries.
    /// They are numbered on after the view's actions.
    template <size_t R> void remoteActions(const char* const (&names)[R]) {
        remote = names;
        remoteCount = uint8_t(R);
    }

    /// Gets the subject of a value for a label's braces.
    lv_subject_t* value(const char* name) override;

    /// Makes the widgets of an item that are named after a value follow it.
    void itemBuilt(const char* list, uint16_t item) override;

    /// Makes a label of a list's item show the item's values: "{pull} ms" in item 2 shows the
    /// value "pull.2", where the view holds that value and none called "pull".
    ///
    /// @note  A view that changes widgets as well calls it first.
    void adjust(SlideWidget& w, uint16_t item) override;

private:
    /// Gets a value's place among the values, or count for none.
    uint8_t find(const char* name) const;

    /// Makes @p o follow the number at @p place, as its widget's kind shows a number.
    void follow(lv_obj_t* o, WidgetKind kind, uint8_t place);

    /// Shows a number on an object, as the kind of its widget shows it.
    static void show(lv_obj_t* o, WidgetKind kind, int32_t number);

    /// Runs when a number changes, for each object that follows it.
    static void changed(lv_observer_t* observer, lv_subject_t* subject);

    /// Takes the room for the values and starts every number at 0 and every text empty.
    void start();

    const char* file;
    const Value* values;
    uint8_t count;
    const char* const* actions;
    uint8_t actionCount;
    const char* const* remote = nullptr;   // the actions only a computer presses
    uint8_t remoteCount = 0;
    Slide slide;
    const SlideLayout* built_ = nullptr;           // the layout of the last build
    char itemText[TEXT_CHARS + TEXT_CHARS] = {};   // a label's text that adjust() names an item in
};
