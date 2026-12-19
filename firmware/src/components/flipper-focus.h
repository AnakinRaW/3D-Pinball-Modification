// Lets the two flipper buttons work the screen's controls beside touch, so the host's pages, its
// keyboard and a game's choice need no finger. A press of the left button moves the focus to the
// control before, a press of the right button to the next one, in reading order and around from the
// last to the first. A press of both at once presses the focused control as a tap does. Both held
// longer hand the focused control a hold, which a control may take in place of the press, such as
// the game choice's Play to move the focus off its ring. The focused control shows a ring in the
// bulb's color from the first flipper press on, and the next touch hides the ring again.
//
// The focus moves through LVGL's group of focusable objects, and a press of both reaches the
// focused control through LVGL's keypad input, so a control's handlers run as for a touch.
//
// Design: docs/firmware/components/screen.md.
#pragma once
#include <lvgl.h>
#include <stdint.h>

class FlipperFocus {
public:
    static constexpr uint8_t BUTTONS = 2;
    static constexpr uint8_t LEFT = 0;    // the left flipper button, which steps back
    static constexpr uint8_t RIGHT = 1;   // the right flipper button, which steps on
    /// A decision: the second press of a press of both comes at most this long after the first.
    /// A single press therefore moves the focus this long after it came down, or at its release.
    static constexpr uint32_t BOTH_MS = 120;
    static constexpr uint32_t REPEAT_DELAY_MS = 500;   // a decision: a held button moves again
    static constexpr uint32_t REPEAT_MS = 200;         // a decision: and then this often
    /// A decision: a press of both held this long hands the focused control a hold.
    static constexpr uint32_t HOLD_MS = 800;
    /// The most controls one step weighs, a decision: the bindings of the host's views, the minus
    /// and plus of every slider on a page and a game's buttons.
    static constexpr uint8_t CONTROLS = 96;
    /// Controls whose centers lie this close in height stand in one row of the reading order.
    static constexpr int32_t ROW_PX = 22;   // a decision: half a touch target

    /// What a control gets with stepEvent() as a flipper press steps away from it or onto it.
    struct Step {
        bool forward;    // the right button: toward the next control
        bool entering;   // the focus arrives at the control, from the control before it
        bool taken;      // the control used the step to leave the focus where it is
    };

    /// What a control gets with holdEvent() once both buttons have been held HOLD_MS.
    struct Hold {
        bool taken;   // the control used the hold, so the press of both presses nothing
    };

    FlipperFocus() = default;
    FlipperFocus(const FlipperFocus&) = delete;
    FlipperFocus& operator=(const FlipperFocus&) = delete;

    /// Lets the flipper buttons focus and press @p control.
    ///
    /// The control stays offered until it is deleted. It takes the focus only while a touch at its
    /// center would reach it, so a control that a dialog covers, one on a hidden layer and one out
    /// of the screen take none. A control on the host's layer takes it only while it lies on an
    /// object that takes every touch beside its controls, such as a page, a dialog or the menu. A
    /// control of a game takes it only while the game waits for a choice.
    ///
    /// @param preferred  The control takes the focus when the first flipper press finds none, and
    ///                   a press of both then presses it, such as Play in the game choice.
    /// @note             The main task calls it, once LVGL runs.
    static void offer(lv_obj_t* control, bool preferred = false);

    /// Keeps the flipper buttons off @p control, which offer() offered before.
    ///
    /// @note  The main task calls it, such as for a view that lets the flipper buttons reach only
    ///        some of its controls.
    static void withdraw(lv_obj_t* control);

    /// Gets the code of LVGL's event that hands a control a Step as the event's parameter.
    ///
    /// The focused control gets it before a flipper press moves the focus away from it, with
    /// entering false. A control that sets taken keeps the focus. The control the focus then moves
    /// to gets it with entering true.
    static lv_event_code_t stepEvent();

    /// Gets the code of LVGL's event that hands the focused control a Hold as the event's
    /// parameter, once both buttons have been held HOLD_MS.
    ///
    /// A control that sets taken leaves the press of both without a press: the control loses its
    /// pressed look, and the release of the buttons presses nothing.
    static lv_event_code_t holdEvent();

    /// Gives @p control the focus, with the ring where the ring shows, such as for a view that
    /// moves the focus on a hold.
    ///
    /// @note  The main task calls it, such as from the handler of a hold. A control that offer()
    ///        did not offer is left alone.
    static void focus(lv_obj_t* control);

    /// Creates LVGL's keypad input that presses the focused control.
    ///
    /// A second call does nothing.
    ///
    /// @param host  The host's layer, whose objects come before every object of the game.
    /// @return      False when LVGL has no memory for the input, which leaves the flipper buttons
    ///              to the game.
    /// @note        The main task calls it after LVGL's start.
    bool begin(lv_obj_t* host);

    /// Takes a flipper button's press or release.
    ///
    /// A press goes to the controls while one of them can take the focus, and its release follows
    /// it there. A press of one button moves the focus once its partner has stayed released for
    /// BOTH_MS, or at its release when that comes sooner. A press of both within BOTH_MS presses
    /// the focused control, and the release of either button lets it go.
    ///
    /// @param button  LEFT or RIGHT.
    /// @param down    True for a press, false for a release.
    /// @param timeUs  When the driver saw it, as nowUs() gives it.
    /// @return        True where the press or the release goes to the game instead.
    bool press(uint8_t button, bool down, uint32_t timeUs);

    /// Moves the focus for a press held past BOTH_MS, and again every REPEAT_MS once it is held
    /// REPEAT_DELAY_MS. Hands the focused control a hold once both buttons are held HOLD_MS.
    ///
    /// @param nowUs  The time of this pass, as nowUs() gives it.
    void update(uint32_t nowUs);

    /// Hides the ring until the next flipper press, as a touch does.
    void touched();

    /// Moves the ring to the preferred or the first control that can take the focus where the
    /// focused control cannot take it any more, such as after a new page opened, and keeps the ring
    /// off every control while the ring is hidden.
    ///
    /// @note  The screen calls it in every pass, before LVGL draws.
    void settle();

    /// Lets the game's controls take the focus while the game waits for a choice.
    void choosing(bool waiting);

private:
    static constexpr uint8_t NONE = 0xFF;   // no button

    /// Who takes the flipper buttons.
    enum class Scope : uint8_t { NOBODY, HOST, GAME };

    /// Gives LVGL's keypad input the state of the key that presses the focused control.
    static void readKey(lv_indev_t* indev, lv_indev_data_t* data);

    /// Gets the scope that takes a press now.
    Scope scope() const;

    /// Gets whether @p control can take the focus in @p s.
    bool takes(lv_obj_t* control, Scope s) const;

    /// Fills @p out with the controls that can take the focus in @p s, in reading order.
    ///
    /// @return  How many it found, at most CONTROLS.
    uint8_t collect(Scope s, lv_obj_t* (&out)[CONTROLS]) const;

    /// Gets the preferred control among @p controls, nullptr where none is preferred.
    static lv_obj_t* preferredOf(lv_obj_t* const* controls, uint8_t count);

    /// Moves the focus one control on or back.
    void move(bool forward);

    /// Gives @p control the focus and the ring.
    static void focusOn(lv_obj_t* control);

    /// Presses or lets go the focused control through the keypad input.
    void key(bool down);

    lv_obj_t* host = nullptr;
    lv_indev_t* keypad = nullptr;
    bool keyDown = false;        // the keypad input holds the key down
    bool shown = false;          // the ring shows, from a flipper press to the next touch
    bool waiting = false;        // the game waits for a choice
    bool held[BUTTONS] = {};     // the button is down
    bool toGame[BUTTONS] = {};   // the button's press went to the game
    bool both = false;           // a press of both is held
    uint32_t bothUs = 0;         // when it came down
    bool holdSent = false;       // the focused control got the hold of this press of both
    uint8_t pending = NONE;      // the button whose press waits for its partner
    uint32_t pendingUs = 0;      // when it came down
    uint8_t repeating = NONE;    // the held button that moves the focus again
    uint32_t nextRepeatUs = 0;   // when it moves next
};
