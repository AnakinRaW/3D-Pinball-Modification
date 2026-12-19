// The base of the host's views. A view builds its page or its overlay into a parent the host
// gives it, shows the data the host hands it, and tells the host through one function which of
// its controls the player pressed. The view keeps no state of the machine: the host fills it, and
// the Arcade fills it with made-up data.
//
// A press reaches its view through a binding, which LVGL hands to the press's callback, so the
// user data of every control stays with the control. A layout file binds a widget by naming one
// of its view's actions with on_press.
//
// A view fills its layout as the layout's context: the slide hands it a copy of each widget to
// change for the build, so the layout serves every build as it was read.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/score-text.h"
#include "components/slide.h"
#include <lvgl.h>
#include <stddef.h>
#include <stdint.h>

/// Takes the presses that a binding routes to it.
class PressTarget {
public:
    /// Runs when the player presses a bound control or moves a bound switch or slider.
    ///
    /// @param action  The binding's action.
    /// @param value   The binding's value, a switch's state or a slider's value.
    virtual void pressed(uint8_t action, int32_t value) = 0;

protected:
    ~PressTarget() = default;
};

/// Routes the presses on controls to their targets, through one table of bindings for every view.
class Presses {
public:
    static constexpr uint8_t BINDINGS = 64;   // a decision: the keyboard's 29 keys, the menu's 6

    /// What a binding follows.
    enum class Kind : uint8_t {
        CLICK,    // a press, which reports the binding's value
        SWITCH,   // a switch row turned over, which reports 1 for on and 0 for off
        LEVEL,    // a slider moved, which reports its value
    };

    /// Makes a press or a change of @p control reach @p target with @p action.
    ///
    /// The binding lasts until the control is deleted. The flipper buttons reach a bound control
    /// as well, except a slider's track.
    ///
    /// @param control  A switch row for SWITCH, a slider's track for LEVEL, any object for CLICK.
    /// @param value    What CLICK reports with the action.
    /// @return         False once BINDINGS bindings stand, which leaves the control unbound.
    static bool bind(lv_obj_t* control, PressTarget& target, uint8_t action, int32_t value = 0,
                     Kind kind = Kind::CLICK);

    /// Builds a layout and binds each widget that names an action with on_press.
    ///
    /// A switch row reports its state, a level its slider's value, and any other widget the item
    /// of the list it is built for, 0 outside a list. Such a widget takes the touch.
    ///
    /// A build that LVGL's heap lacks room for logs a warning with the heap's figures and counts
    /// in starved().
    ///
    /// @param actions  The names on_press takes, in the order of the actions they stand for.
    /// @return         The widgets built.
    static uint16_t build(Slide& slide, lv_obj_t* parent, const SlideLayout& layout,
                          SlideContext& context, PressTarget& target, const char* const* actions,
                          uint8_t actionCount);

    /// Gets how many builds since the start missed a widget for lack of room in LVGL's heap.
    static uint16_t starved();

    /// Logs a warning with the heap's figures and counts in starved() where the last build of
    /// @p slide missed a widget, for a build that went past build().
    static void noteMissed(const Slide& slide, const SlideLayout& layout);

    /// Gets how many bindings stand.
    static uint8_t used();
};

/// A page or an overlay of the host's screens, and the context its layout builds with.
class View : public PressTarget, public SlideContext {
public:
    /// Runs when the player presses a control of a view or moves one of its sliders.
    ///
    /// @param action   What the control asks for, one of the view's Action values.
    /// @param value    What goes with it, such as a slider's value, a key's letter or a card's
    ///                 index, 0 where nothing goes with it.
    /// @param context  What the view's build() took.
    using Pressed = void (*)(uint8_t action, int32_t value, void* context);

    View() = default;
    View(const View&) = delete;
    View& operator=(const View&) = delete;

    /// Deletes the view's objects. The view builds again with its build().
    void close();

    /// Gets whether the view's objects stand.
    bool isOpen() const { return root_ != nullptr; }

    /// Gets the view's outermost object, nullptr while the view is closed.
    lv_obj_t* root() const { return root_; }

    static constexpr size_t SCORE_CHARS = SCORE_TEXT_CHARS;

    /// Writes a score with a comma between each group of three digits, as "1,352,330".
    ///
    /// A score below 0 is written as 0.
    static void score(int64_t value, char (&out)[SCORE_CHARS]);

    /// Writes the value of a list's entry: a score as score() writes it, or a time in minutes,
    /// seconds and tenths, as "0:48.2".
    ///
    /// @param time  True writes @p value as a time in milliseconds, a time below 0 as 0:00.0.
    static void entry(int64_t value, bool time, char (&out)[SCORE_CHARS]);

    /// Gets a place's short name, "1ST" to "5TH", or "" for a place outside the list.
    static const char* placeName(uint8_t place);

    /// Reports a press of one of the view's controls to the host.
    ///
    /// A view that answers a press itself, such as a key that types, overrides it.
    void pressed(uint8_t action, int32_t value) override;

protected:
    /// Closes the view, so a parent deleted later reaches no view that has gone.
    ~View();

    /// Starts building the view: closes what stood and creates its root over the whole parent.
    ///
    /// @param page  True for a page, whose root takes every touch beside its controls. False for
    ///              an overlay, which lets them through to what lies beneath.
    /// @return      The root, which the view builds into.
    lv_obj_t* create(lv_obj_t* parent, bool page, Pressed pressed, void* context);

    /// Gets the layout of the host's file that a widget of a view's layout names with content.
    ///
    /// @param layout  The view's layout, such as "games-view".
    /// @return        nullptr where the layout, the widget or the file named is missing.
    static const SlideLayout* contentOf(const char* layout, const char* widget);

    /// Builds a layout into @p parent with the view as its context and binds each widget that
    /// names one of @p actions with on_press, as Presses::build() does.
    template <size_t N>
    uint16_t buildLayout(Slide& slide, lv_obj_t* parent, const SlideLayout& layout,
                         const char* const (&actions)[N]) {
        keep(slide);
        return Presses::build(slide, parent, layout, *this, *this, actions, uint8_t(N));
    }

    /// Makes the view forget the objects of @p slide once its root goes, which gives their places
    /// back to LVGL's heap. buildLayout() does it for the slides it builds.
    void keep(Slide& slide);

    /// Makes a press on @p control report @p action with @p value.
    void bind(lv_obj_t* control, uint8_t action, int32_t value = 0);

    /// Makes every change of @p track report @p action with its value.
    ///
    /// @param track  A slider's track, as controls::levelTrack() gets it.
    void bindValue(lv_obj_t* track, uint8_t action);

    /// Reports @p action with @p value to the host.
    void report(uint8_t action, int32_t value) const;

private:
    static constexpr uint8_t SLIDES = 2;   // a decision: the game choice's page and its cards

    static void deleted(lv_event_t* e);

    /// Forgets the objects of every slide the view keeps.
    void forgetSlides();

    Slide* slides_[SLIDES] = {};
    lv_obj_t* root_ = nullptr;
    Pressed pressed_ = nullptr;
    void* context_ = nullptr;
};
