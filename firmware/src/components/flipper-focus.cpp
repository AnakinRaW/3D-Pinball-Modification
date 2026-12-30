#include "flipper-focus.h"
#include "components/controls.h"
#include "core/clock.h"
#include "logging/debug-log.h"
#include "logging/logger.h"

constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t BOTH_US = FlipperFocus::BOTH_MS * US_PER_MS;
constexpr uint32_t REPEAT_DELAY_US = FlipperFocus::REPEAT_DELAY_MS * US_PER_MS;
constexpr uint32_t REPEAT_US = FlipperFocus::REPEAT_MS * US_PER_MS;
constexpr uint32_t HOLD_US = FlipperFocus::HOLD_MS * US_PER_MS;
constexpr int32_t RING_PX = 2;   // a decision: the ring's width
constexpr int32_t GAP_PX = 1;    // a decision: the gap between a control and its ring
/// The user flag of LVGL's object that marks a control taking the focus where the first flipper
/// press finds none.
constexpr uint32_t PREFERRED = 0;

namespace {

lv_group_t* group = nullptr;   // every control offered, until it is deleted
lv_style_t ring;
bool styled = false;
uint32_t stepCode = 0;   // LVGL's code of the step event, 0 before the first call
uint32_t holdCode = 0;   // LVGL's code of the hold event, 0 before the first call

lv_group_t* focusGroup() {
    if (group == nullptr) {
        group = lv_group_create();
    }
    return group;
}

/// Gets whether @p ancestor holds @p obj, or is @p obj.
bool holds(const lv_obj_t* ancestor, lv_obj_t* obj) {
    for (lv_obj_t* o = obj; o != nullptr; o = lv_obj_get_parent(o)) {
        if (o == ancestor) {
            return true;
        }
    }
    return false;
}

/// Gets the object a touch at @p p reaches, searched as the screen searches for a touch: the
/// system layer, the top layer, then the screen.
lv_obj_t* touchedAt(lv_point_t p) {
    for (lv_obj_t* layer : {lv_layer_sys(), lv_layer_top(), lv_screen_active()}) {
        if (lv_obj_t* found = lv_indev_search_obj(layer, &p)) {
            return found;
        }
    }
    return nullptr;
}

/// Gets the overlap of @p a and @p b into @p out, false where they do not overlap.
bool overlap(const lv_area_t& a, const lv_area_t& b, lv_area_t& out) {
    out.x1 = a.x1 > b.x1 ? a.x1 : b.x1;
    out.y1 = a.y1 > b.y1 ? a.y1 : b.y1;
    out.x2 = a.x2 < b.x2 ? a.x2 : b.x2;
    out.y2 = a.y2 < b.y2 ? a.y2 : b.y2;
    return out.x1 <= out.x2 && out.y1 <= out.y2;
}

/// Gets whether a touch reaches @p control. A control that a list has scrolled out of sight counts
/// as reached where a touch reaches the list, since the focus scrolls it back into sight. A control
/// outside an object that scrolls nothing, such as a page parked beside the screen, is out of
/// reach.
bool reachable(lv_obj_t* control) {
    lv_area_t seen;
    lv_obj_get_coords(control, &seen);
    lv_obj_t* target = control;
    for (lv_obj_t* p = lv_obj_get_parent(control); p != nullptr; p = lv_obj_get_parent(p)) {
        if (lv_obj_is_overflow_visible(p)) {
            continue;
        }
        lv_area_t clip;
        lv_obj_get_coords(p, &clip);
        lv_area_t inside;
        if (overlap(seen, clip, inside)) {
            seen = inside;
            continue;
        }
        // A screen and a layer have no parent and scroll nothing into sight.
        if (!lv_obj_is_scrollable(p) || lv_obj_get_parent(p) == nullptr) {
            return false;
        }
        seen = clip;
        target = p;
    }
    const lv_point_t center = {(seen.x1 + seen.x2) / controls::HALF,
                               (seen.y1 + seen.y2) / controls::HALF};
    lv_obj_t* hit = touchedAt(center);
    if (hit == nullptr) {
        return false;
    }
    // The control itself has to take the touch. A list it lies in only has to lie uncovered.
    return holds(target, hit) || (target != control && holds(hit, target));
}

/// Gets whether the ring outside @p control fits inside every object that clips the control.
bool ringFits(lv_obj_t* control) {
    lv_area_t ring;
    lv_obj_get_coords(control, &ring);
    const int32_t out = RING_PX + GAP_PX;
    ring = {ring.x1 - out, ring.y1 - out, ring.x2 + out, ring.y2 + out};
    for (lv_obj_t* p = lv_obj_get_parent(control); p != nullptr; p = lv_obj_get_parent(p)) {
        if (lv_obj_is_overflow_visible(p)) {
            continue;
        }
        lv_area_t clip;
        lv_obj_get_coords(p, &clip);
        if (ring.x1 < clip.x1 || ring.y1 < clip.y1 || ring.x2 > clip.x2 || ring.y2 > clip.y2) {
            return false;
        }
    }
    return true;
}

/// Gets whether @p control lies on the host's layer below @p host, and whether an object between
/// them takes every touch beside its controls, as a page, a dialog and the menu do.
bool onHostPanel(lv_obj_t* control, const lv_obj_t* host, bool& onHost) {
    bool panel = false;
    onHost = false;
    for (lv_obj_t* p = lv_obj_get_parent(control); p != nullptr; p = lv_obj_get_parent(p)) {
        if (p == host) {
            onHost = true;
            return panel;
        }
        panel = panel || lv_obj_is_clickable(p);
    }
    return false;
}

}   // namespace

void FlipperFocus::offer(lv_obj_t* control, bool preferred) {
    lv_group_t* g = focusGroup();
    if (g == nullptr || control == nullptr) {
        DEBUG_LOG("FlipperFocus::offer: no group in LVGL's heap or no control\n");
        return;
    }
    if (!styled) {
        lv_style_init(&ring);
        lv_style_set_outline_width(&ring, RING_PX);
        lv_style_set_outline_pad(&ring, GAP_PX);
        lv_style_set_outline_color(&ring, lv_color_hex(controls::color::BULB));
        lv_style_set_outline_opa(&ring, LV_OPA_COVER);
        styled = true;
    }
    if (lv_obj_get_group(control) == nullptr) {
        lv_group_add_obj(g, control);
    }
    lv_obj_add_style(control, &ring, LV_STATE_FOCUS_KEY);
    // The group refocuses by itself when the focused control goes, and LVGL would then scroll
    // the next one into sight. Only a focus that the flipper buttons move scrolls.
    lv_obj_set_scroll_on_focus(control, false);
    if (preferred) {
        lv_obj_set_user_flag(control, PREFERRED, true);
    }
}

void FlipperFocus::withdraw(lv_obj_t* control) {
    if (control == nullptr || lv_obj_get_group(control) == nullptr) {
        return;
    }
    lv_group_remove_obj(control);
    lv_obj_remove_state(control, LV_STATE_FOCUS_KEY);
    // offer() adds the style again, so a control offered many times holds it once.
    lv_obj_remove_style(control, &ring, LV_STATE_FOCUS_KEY);
}

lv_event_code_t FlipperFocus::stepEvent() {
    if (stepCode == 0) {
        stepCode = lv_event_register_id();
    }
    return lv_event_code_t(stepCode);
}

lv_event_code_t FlipperFocus::holdEvent() {
    if (holdCode == 0) {
        holdCode = lv_event_register_id();
    }
    return lv_event_code_t(holdCode);
}

void FlipperFocus::focus(lv_obj_t* control) {
    if (group == nullptr || control == nullptr || lv_obj_get_group(control) != group) {
        DEBUG_LOG("FlipperFocus::focus: the control takes no focus\n");
        return;
    }
    // The ring shows where the focused control carries it.
    lv_obj_t* f = lv_group_get_focused(group);
    if (f != nullptr && lv_obj_has_state(f, LV_STATE_FOCUS_KEY)) {
        lv_obj_remove_state(f, LV_STATE_FOCUS_KEY);
        focusOn(control);
    } else {
        lv_group_focus_obj(control);
    }
}

bool FlipperFocus::begin(lv_obj_t* hostLayer) {
    if (keypad != nullptr) {
        return true;
    }
    host = hostLayer;
    stepEvent();
    holdEvent();
    keypad = lv_indev_create();
    if (keypad == nullptr || focusGroup() == nullptr) {
        logWarning("screen", "LVGL has no memory for the flipper buttons' input, so they reach "
                             "only the game");
        return false;
    }
    // LVGL reads the key only when key() hands it a change.
    lv_indev_set_type(keypad, LV_INDEV_TYPE_KEYPAD);
    lv_indev_set_read_cb(keypad, readKey);
    lv_indev_set_user_data(keypad, this);
    lv_indev_set_mode(keypad, LV_INDEV_MODE_EVENT);
    return true;
}

void FlipperFocus::readKey(lv_indev_t* indev, lv_indev_data_t* data) {
    const FlipperFocus* self = static_cast<const FlipperFocus*>(lv_indev_get_user_data(indev));
    data->key = LV_KEY_ENTER;
    data->state = self->keyDown ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

bool FlipperFocus::press(uint8_t button, bool down, uint32_t timeUs) {
    if (button >= BUTTONS) {
        DEBUG_LOG("FlipperFocus::press: no button %u\n", unsigned(button));
        return false;
    }
    if (!down) {
        if (!held[button]) {
            return false;
        }
        held[button] = false;
        if (toGame[button]) {
            toGame[button] = false;
            return true;
        }
        if (both) {
            key(false);
            both = held[LEFT] || held[RIGHT];
            return false;
        }
        if (pending == button) {
            pending = NONE;
            move(button == RIGHT);
        }
        if (repeating == button) {
            repeating = NONE;
        }
        return false;
    }
    if (held[button]) {
        return toGame[button];
    }
    held[button] = true;
    const uint8_t other = button ^ 1;
    if (pending == other && timeUs - pendingUs <= BOTH_US) {
        pending = NONE;
        repeating = NONE;
        both = true;
        bothUs = timeUs;
        holdSent = false;
        key(true);
        return false;
    }
    if (both) {
        // A button pressed again while its partner of a press of both is still held.
        return false;
    }
    if (keypad == nullptr || scope() == Scope::NOBODY) {
        toGame[button] = true;
        return true;
    }
    if (pending == other) {
        // The partner's wait ended before this pass's update() saw it.
        pending = NONE;
        move(other == RIGHT);
    }
    repeating = NONE;
    pending = button;
    pendingUs = timeUs;
    return false;
}

void FlipperFocus::update(uint32_t nowUs) {
    if (both && keyDown && !holdSent && !before(nowUs, bothUs + HOLD_US)) {
        holdSent = true;
        lv_obj_t* f = lv_group_get_focused(group);
        Hold hold{false};
        if (f != nullptr) {
            lv_obj_send_event(f, holdEvent(), &hold);
        }
        if (hold.taken) {
            // The press ends without a release, so it presses nothing.
            if (f != nullptr) {
                lv_obj_send_event(f, LV_EVENT_PRESS_LOST, nullptr);
            }
            lv_indev_wait_release(keypad);
        }
        return;
    }
    if (pending != NONE && !before(nowUs, pendingUs + BOTH_US)) {
        const uint8_t b = pending;
        pending = NONE;
        move(b == RIGHT);
        if (held[b]) {
            repeating = b;
            nextRepeatUs = pendingUs + REPEAT_DELAY_US;
        }
        return;
    }
    if (repeating != NONE && !before(nowUs, nextRepeatUs)) {
        move(repeating == RIGHT);
        nextRepeatUs += REPEAT_US;
    }
}

void FlipperFocus::touched() {
    shown = false;
}

void FlipperFocus::choosing(bool open) {
    waiting = open;
}

void FlipperFocus::settle() {
    if (group == nullptr) {
        return;
    }
    lv_obj_t* f = lv_group_get_focused(group);
    if (!shown) {
        if (f != nullptr && lv_obj_has_state(f, LV_STATE_FOCUS_KEY)) {
            lv_obj_remove_state(f, LV_STATE_FOCUS_KEY);
        }
        return;
    }
    bool onHost = false;
    const bool panel = f != nullptr && onHostPanel(f, host, onHost);
    if (f != nullptr && lv_obj_has_state(f, LV_STATE_FOCUS_KEY) &&
        takes(f, onHost && panel ? Scope::HOST : Scope::GAME)) {
        return;
    }
    lv_obj_t* found[CONTROLS];
    const uint8_t n = collect(scope(), found);
    if (n == 0) {
        // Nothing takes the focus, so the ring waits for the next flipper press.
        shown = false;
        if (f != nullptr) {
            lv_obj_remove_state(f, LV_STATE_FOCUS_KEY);
        }
        return;
    }
    lv_obj_t* p = preferredOf(found, n);
    focusOn(p != nullptr ? p : found[0]);
}

FlipperFocus::Scope FlipperFocus::scope() const {
    if (group == nullptr) {
        return Scope::NOBODY;
    }
    const uint32_t count = lv_group_get_obj_count(group);
    bool game = false;
    for (uint32_t i = 0; i < count; ++i) {
        lv_obj_t* o = lv_group_get_obj_by_index(group, i);
        if (takes(o, Scope::HOST)) {
            return Scope::HOST;
        }
        game = game || takes(o, Scope::GAME);
    }
    return game ? Scope::GAME : Scope::NOBODY;
}

bool FlipperFocus::takes(lv_obj_t* control, Scope s) const {
    bool onHost = false;
    const bool panel = onHostPanel(control, host, onHost);
    if (s == Scope::HOST) {
        if (!onHost || !panel) {
            return false;
        }
    } else if (s == Scope::GAME) {
        if (onHost || !waiting) {
            return false;
        }
    } else {
        return false;
    }
    return reachable(control);
}

uint8_t FlipperFocus::collect(Scope s, lv_obj_t* (&out)[CONTROLS]) const {
    if (group == nullptr || s == Scope::NOBODY) {
        return 0;
    }
    int32_t x[CONTROLS];
    int32_t y[CONTROLS];
    uint8_t n = 0;
    const uint32_t count = lv_group_get_obj_count(group);
    for (uint32_t i = 0; i < count && n < CONTROLS; ++i) {
        lv_obj_t* o = lv_group_get_obj_by_index(group, i);
        if (!takes(o, s)) {
            continue;
        }
        lv_area_t a;
        lv_obj_get_coords(o, &a);
        // Insertion by height keeps the controls in the order of their centers from the top.
        const int32_t cx = (a.x1 + a.x2) / controls::HALF;
        const int32_t cy = (a.y1 + a.y2) / controls::HALF;
        uint8_t k = n;
        while (k > 0 && y[k - 1] > cy) {
            out[k] = out[k - 1];
            x[k] = x[k - 1];
            y[k] = y[k - 1];
            --k;
        }
        out[k] = o;
        x[k] = cx;
        y[k] = cy;
        ++n;
    }
    // A row starts at the highest control not yet placed and takes every control within ROW_PX
    // below it, which then follow one another from the left.
    uint8_t start = 0;
    while (start < n) {
        uint8_t end = start + 1;
        while (end < n && y[end] - y[start] <= ROW_PX) {
            ++end;
        }
        for (uint8_t i = start + 1; i < end; ++i) {
            lv_obj_t* o = out[i];
            const int32_t cx = x[i];
            uint8_t k = i;
            while (k > start && x[k - 1] > cx) {
                out[k] = out[k - 1];
                x[k] = x[k - 1];
                --k;
            }
            out[k] = o;
            x[k] = cx;
        }
        start = end;
    }
    return n;
}

lv_obj_t* FlipperFocus::preferredOf(lv_obj_t* const* controls, uint8_t count) {
    for (uint8_t i = 0; i < count; ++i) {
        if (lv_obj_get_user_flag(controls[i], PREFERRED)) {
            return controls[i];
        }
    }
    return nullptr;
}

// Gets the text of the first label inside a control for a debug line, "" for a control without
// one and for none.
static const char* textOf(lv_obj_t* control) {
    const char* text = "";
    if (control == nullptr) {
        return text;
    }
    lv_obj_tree_walk(
        control,
        [](lv_obj_t* o, void* user) {
            if (!lv_obj_check_type(o, &lv_label_class)) {
                return LV_OBJ_TREE_WALK_NEXT;
            }
            *static_cast<const char**>(user) = lv_label_get_text(o);
            return LV_OBJ_TREE_WALK_END;
        },
        static_cast<void*>(&text));
    return text;
}

void FlipperFocus::focusOn(lv_obj_t* control) {
    // A ring that its parent would cut, as at the header's edge or at a list's, lies inside the
    // control's rim instead.
    const int32_t inside =
        -(RING_PX + GAP_PX + lv_obj_get_style_border_width(control, LV_PART_MAIN));
    lv_obj_set_style_outline_pad(control, ringFits(control) ? GAP_PX : inside, LV_STATE_FOCUS_KEY);
    lv_group_focus_obj(control);
    lv_obj_add_state(control, LV_STATE_FOCUS_KEY);
    lv_obj_scroll_to_view_recursive(control, LV_ANIM_ON);
    DEBUG_LOG("flipper focus: on \"%s\"\n", textOf(control));
}

void FlipperFocus::move(bool forward) {
    lv_obj_t* found[CONTROLS];
    const uint8_t n = collect(scope(), found);
    if (n == 0) {
        return;
    }
    lv_obj_t* f = lv_group_get_focused(group);
    int16_t at = -1;
    for (uint8_t i = 0; i < n; ++i) {
        if (found[i] == f) {
            at = int16_t(i);
        }
    }
    const bool wasShown = shown && f != nullptr && lv_obj_has_state(f, LV_STATE_FOCUS_KEY);
    shown = true;
    if (!wasShown || at < 0) {
        // The first press shows where the focus stands. A preferred control takes it, and the
        // step as well, so the first press in the game choice already turns the ring.
        lv_obj_t* p = preferredOf(found, n);
        lv_obj_t* target = p != nullptr ? p : at >= 0 ? f : forward ? found[0] : found[n - 1];
        focusOn(target);
        if (target == p) {
            Step step{forward, false, false};
            lv_obj_send_event(p, stepEvent(), &step);
        }
        return;
    }
    Step leaving{forward, false, false};
    lv_obj_send_event(f, stepEvent(), &leaving);
    if (leaving.taken) {
        return;
    }
    lv_obj_t* next = found[(uint8_t(at) + (forward ? 1 : n - 1)) % n];
    if (next == f) {
        return;
    }
    focusOn(next);
    Step entering{forward, true, false};
    lv_obj_send_event(next, stepEvent(), &entering);
}

void FlipperFocus::key(bool down) {
    if (keypad == nullptr || group == nullptr || down == keyDown) {
        return;
    }
    if (down) {
        const Scope s = scope();
        lv_obj_t* f = lv_group_get_focused(group);
        const bool ok = f != nullptr && takes(f, s);
        if (!shown || !ok) {
            // A press of both while the ring is hidden shows it, and presses only a preferred
            // control, such as Play in the game choice.
            lv_obj_t* found[CONTROLS];
            const uint8_t n = collect(s, found);
            lv_obj_t* p = preferredOf(found, n);
            shown = n > 0;
            if (p == nullptr) {
                if (n > 0) {
                    focusOn(ok ? f : found[0]);
                }
                return;
            }
            focusOn(p);
        }
    }
    keyDown = down;
    if (down) {
        DEBUG_LOG("flipper focus: presses \"%s\"\n", textOf(lv_group_get_focused(group)));
    }
    // The keypad input holds the group only while it reads, so a focus that LVGL moves by
    // itself, when the focused control is deleted, shows no ring.
    lv_indev_set_group(keypad, group);
    lv_indev_read(keypad);
    lv_indev_set_group(keypad, nullptr);
}
