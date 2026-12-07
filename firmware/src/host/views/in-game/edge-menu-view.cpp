#include "edge-menu-view.h"
#include "components/controls.h"
#include "host/views/view-files.h"
#include "logging/debug-log.h"
#include <initializer_list>

using controls::color::FAULT_TEXT;
using controls::color::MUTED;

namespace {
class NoContext : public SlideContext {};
NoContext noContext;
}   // namespace

// The hint fades in and out through two functions, so a fade-out waiting to start leaves a fade-in
// still running alone.
static void fadeIn(void* obj, int32_t opa) {
    controls::setOpacity(obj, opa);
}

static void fadeOut(void* obj, int32_t opa) {
    controls::setOpacity(obj, opa);
}

void EdgeMenuView::build(lv_obj_t* parent, Chosen chosenFn, void* contextArg) {
    if (drawer != nullptr) {
        DEBUG_LOG("EdgeMenuView::build: built already\n");
        return;
    }
    const SlideLayout* layout = viewFiles().find("edge-menu-view");
    if (layout == nullptr) {
        return;
    }
    chosen = chosenFn;
    context = contextArg;
    Presses::build(slide, parent, *layout, noContext, *this, ACTIONS,
                   uint8_t(sizeof ACTIONS / sizeof ACTIONS[0]));

    // The drawer takes every touch on it, so a tap on the menu reaches no game.
    drawer = slide.object("drawer");
    lv_obj_update_layout(drawer);
    drawerWidth = lv_obj_get_width(drawer);
    lv_obj_set_x(drawer, closedX());
    lv_obj_set_style_opa(drawer, LV_OPA_TRANSP, 0);
    for (lv_event_code_t code :
         {LV_EVENT_PRESSED, LV_EVENT_PRESSING, LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST}) {
        lv_obj_add_event_cb(drawer, dragged, code, this);
    }
    // A press on the header or on a control in the drawer reaches the drawer as well, which the
    // drag follows.
    lv_obj_set_event_bubble(slide.object("header"), true);
    for (uint16_t i = 0; i < layout->size(); ++i) {
        if ((*layout)[i].onPress[0] != '\0' && slide.object(i) != nullptr) {
            lv_obj_set_event_bubble(slide.object(i), true);
        }
    }
    muteSymbol = controls::buttonLabel(slide.object("mute"));
    soundRow = slide.object("sound");
    lightsRow = slide.object("lights");
    statusRow = slide.object("status");
    statusBulb = slide.object("status_bulb");

    tab = slide.object("tab");
    lv_obj_set_style_opa(tab, LV_OPA_TRANSP, 0);
}

void EdgeMenuView::dragged(lv_event_t* e) {
    EdgeMenuView* self = static_cast<EdgeMenuView*>(lv_event_get_user_data(e));
    lv_indev_t* indev = lv_indev_active();
    if (!self->open || indev == nullptr) {
        return;
    }
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    const lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        self->finger.press(p.x);
        return;
    }
    const int32_t dx = self->finger.moved(p.x);
    if (code == LV_EVENT_PRESSING) {
        if (self->finger.follow(p.x, true)) {
            const int32_t left = self->openX() + (dx > 0 ? dx : 0);
            self->moveTo(left < self->closedX() ? left : self->closedX());
        }
        return;
    }
    if (self->finger.dragging) {
        self->open = dx < self->drawerWidth / controls::HALF;
        self->snap(self->open);
    }
}

void EdgeMenuView::show(const Status& status) {
    if (drawer == nullptr) {
        DEBUG_LOG("EdgeMenuView::show: no build() yet\n");
        return;
    }
    controls::setDetail(soundRow, status.sound, MUTED);
    controls::setDetail(lightsRow, status.lights, MUTED);
    controls::setDetail(statusRow, status.devices, status.fault ? FAULT_TEXT : MUTED);
    controls::setLight(statusBulb, status.fault ? controls::Light::FAILED : controls::Light::WORKS);
    lv_label_set_text(muteSymbol, status.muted ? controls::ICON_MUTED : LV_SYMBOL_VOLUME_MAX);
}

void EdgeMenuView::hint() {
    if (drawer == nullptr || open) {
        return;
    }
    slide.stop("open");
    slide.stop("close");
    // A hint from out of sight starts transparent, one still fading goes on from where it stands.
    if (menuLeft() >= closedX()) {
        lv_obj_set_style_opa(drawer, LV_OPA_TRANSP, 0);
        lv_obj_set_style_opa(tab, LV_OPA_TRANSP, 0);
    }
    lv_obj_set_x(drawer, closedX() - PEEK_PX);
    stopFades();
    fade(fadeIn, LV_OPA_COVER, 0, HINT_IN_MS);
}

void EdgeMenuView::releaseHint() {
    if (drawer == nullptr || open) {
        return;
    }
    // The fade-in goes on while the hint stands, so the hint stands at full strength.
    fade(fadeOut, LV_OPA_TRANSP, HINT_STAY_MS, HINT_FADE_MS);
}

void EdgeMenuView::follow(uint16_t x) {
    if (drawer == nullptr || open) {
        return;
    }
    stopFades();
    lv_obj_set_style_opa(drawer, LV_OPA_COVER, 0);
    lv_obj_set_style_opa(tab, LV_OPA_TRANSP, 0);
    const int32_t left = int32_t(x) < openX() ? openX() : int32_t(x);
    moveTo(left > closedX() ? closedX() : left);
}

bool EdgeMenuView::letGo(uint16_t x) {
    if (drawer == nullptr) {
        return false;
    }
    open = int32_t(x) < closedX() - drawerWidth / controls::HALF;
    stopFades();
    lv_obj_set_style_opa(drawer, LV_OPA_COVER, 0);
    lv_obj_set_style_opa(tab, LV_OPA_TRANSP, 0);
    snap(open);
    return open;
}

void EdgeMenuView::raise() {
    if (drawer != nullptr) {
        lv_obj_move_foreground(tab);
        lv_obj_move_foreground(drawer);
    }
}

void EdgeMenuView::close() {
    if (!open) {
        return;
    }
    open = false;
    snap(false);
}

int32_t EdgeMenuView::menuLeft() const {
    return drawer == nullptr ? closedX() : lv_obj_get_style_x(drawer, LV_PART_MAIN);
}

lv_opa_t EdgeMenuView::hintOpacity() const {
    return tab == nullptr ? lv_opa_t(LV_OPA_TRANSP) : lv_obj_get_style_opa(tab, LV_PART_MAIN);
}

void EdgeMenuView::moveTo(int32_t x) {
    slide.stop("open");
    slide.stop("close");
    lv_obj_set_x(drawer, x);
}

// A snap that still runs stops where it stands, and the new one goes on from there.
void EdgeMenuView::snap(bool toOpen) {
    slide.play(toOpen ? "open" : "close");
}

void EdgeMenuView::stopFades() {
    for (lv_obj_t* o : {drawer, tab}) {
        lv_anim_delete(o, fadeIn);
        lv_anim_delete(o, fadeOut);
    }
}

void EdgeMenuView::fade(lv_anim_exec_xcb_t step, lv_opa_t to, uint32_t delayMs, uint32_t ms) {
    for (lv_obj_t* o : {drawer, tab}) {
        lv_anim_delete(o, step);
        lv_anim_t a{};
        lv_anim_init(&a);
        lv_anim_set_var(&a, o);
        lv_anim_set_exec_cb(&a, step);
        // A fade that waits starts from full strength once its wait is over, and changes nothing
        // before.
        const lv_opa_t from =
            delayMs == 0 ? lv_obj_get_style_opa(o, LV_PART_MAIN) : lv_opa_t(LV_OPA_COVER);
        lv_anim_set_values(&a, from, to);
        lv_anim_set_early_apply(&a, delayMs == 0);
        lv_anim_set_delay(&a, delayMs);
        lv_anim_set_duration(&a, ms);
        if (o == drawer) {
            lv_anim_set_user_data(&a, this);
            lv_anim_set_completed_cb(&a, faded);
        }
        lv_anim_start(&a);
    }
}

// Once the hint has faded, the drawer goes back out of sight, so a later hint starts there.
void EdgeMenuView::faded(lv_anim_t* a) {
    EdgeMenuView* self = static_cast<EdgeMenuView*>(lv_anim_get_user_data(a));
    if (!self->open && lv_obj_get_style_opa(self->drawer, LV_PART_MAIN) == LV_OPA_TRANSP) {
        lv_obj_set_x(self->drawer, self->closedX());
    }
}

void EdgeMenuView::pressed(uint8_t action, int32_t) {
    if (!finger.dragging && chosen != nullptr) {
        chosen(Item(action), context);
    }
}
