#include "game-views.h"
#include "host/views/host-layouts.h"

namespace {
constexpr int32_t HALF = 2;
constexpr int32_t STATUS_BULB_PX = 16;   // the bulb the toast shrinks into

constexpr uint8_t DOTS = 3;
constexpr lv_opa_t DOT_OPAS[DOTS] = {LV_OPA_COVER, LV_OPA_50, LV_OPA_20};
constexpr uint32_t DOT_STEP_MS = 300;   // a running dot moves on

constexpr int32_t TOAST_INSET_PX = 4;
constexpr int32_t TOAST_HEIGHT = 46;
constexpr int32_t TOAST_WIDTH = controls::SCREEN_WIDTH_PX - TOAST_INSET_PX * HALF;
constexpr int32_t SCALE_WHOLE = 256;   // the shrink's steps

class NoContext : public SlideContext {};
NoContext noContext;

// The dots run by turning their opacities one place on.
void runDots(lv_timer_t* t) {
    auto* card = static_cast<lv_obj_t*>(lv_timer_get_user_data(t));
    static uint8_t phase = 0;
    phase = uint8_t((phase + 1) % DOTS);
    for (uint8_t i = 0; i < DOTS; ++i) {
        lv_obj_set_style_bg_opa(lv_obj_get_child(card, int32_t(i) + 1),
                                DOT_OPAS[(i + DOTS - phase) % DOTS], 0);
    }
}

void stopDots(lv_event_t* e) {
    lv_timer_delete(static_cast<lv_timer_t*>(lv_event_get_user_data(e)));
}

void dropTo(void* o, int32_t y) {
    lv_obj_set_y(static_cast<lv_obj_t*>(o), y);
}

// The toast shrinks toward the status bulb at the screen's top right and fades as it goes. The
// step runs from SCALE_WHOLE, the whole toast, down to 0.
void shrinkTo(void* o, int32_t step) {
    auto* toast = static_cast<lv_obj_t*>(o);
    const int32_t width =
        TOAST_WIDTH - (TOAST_WIDTH - STATUS_BULB_PX) * (SCALE_WHOLE - step) / SCALE_WHOLE;
    const int32_t height =
        TOAST_HEIGHT - (TOAST_HEIGHT - STATUS_BULB_PX) * (SCALE_WHOLE - step) / SCALE_WHOLE;
    lv_obj_set_size(toast, width, height);
    lv_obj_set_x(toast, TOAST_INSET_PX + TOAST_WIDTH - width);
    lv_obj_set_style_opa(toast, step >= SCALE_WHOLE ? lv_opa_t(LV_OPA_COVER) : lv_opa_t(step), 0);
}

void shrunk(lv_anim_t* a) {
    lv_obj_set_hidden(static_cast<lv_obj_t*>(a->var), true);
}
}   // namespace

void StatusView::build(lv_obj_t* parent, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, false, pressed, context);
    status = card = nullptr;
    SlideLayout* layout = HostLayouts::findWith("status-view", {"status", "card"});
    if (layout == nullptr) {
        return;
    }
    slide.build(root, *layout, noContext);
    status = slide.object("status");
    card = slide.object("card");
    bind(status, STATUS);
    // The icon is the card's first child, and the dots follow it from index 1.
    lv_timer_t* t = lv_timer_create(runDots, DOT_STEP_MS, card);
    lv_obj_add_event_cb(card, stopDots, LV_EVENT_DELETE, t);
    setFault(false);
    setWriting(false);
}

void StatusView::setFault(bool fault) {
    if (isOpen() && status != nullptr) {
        lv_obj_set_hidden(status, !fault);
    }
}

void StatusView::setWriting(bool writing) {
    if (isOpen() && card != nullptr) {
        lv_obj_set_hidden(card, !writing);
    }
}

void ToastView::build(lv_obj_t* parent, Pressed pressed, void* context) {
    create(parent, false, pressed, context);
    toast = nullptr;
}

void ToastView::show(bool failed, const char* title, const char* detail, bool at) {
    if (!isOpen()) {
        return;
    }
    SlideLayout* layout = HostLayouts::findWith("toast-view", {"toast", "bulb", "title", "detail"});
    if (layout == nullptr) {
        return;
    }
    if (toast != nullptr) {
        lv_anim_delete(toast, nullptr);
        lv_obj_delete(toast);
        toast = nullptr;
    }
    SlideWidget* card = layout->named("toast");
    SlideWidget* bulb = layout->named("bulb");
    SlideWidget* titleWidget = layout->named("title");
    SlideWidget* detailWidget = layout->named("detail");
    const controls::Tone tone = card->tone;
    const controls::Light light = bulb->light;
    card->tone = failed ? controls::Tone::FAULT : controls::Tone::WORKS;
    bulb->light = failed ? controls::Light::FAILED : controls::Light::WORKS;
    titleWidget->text = title;
    detailWidget->text = detail;
    slide.build(root(), *layout, noContext);
    // The layout keeps no text, no tone and no light of this call.
    card->tone = tone;
    bulb->light = light;
    titleWidget->text = "";
    detailWidget->text = "";
    toast = slide.object("toast");
    if (failed) {
        bind(toast, OPEN);
    } else {
        lv_obj_set_clickable(toast, false);
    }
    if (at) {
        lv_obj_set_y(toast, TOAST_INSET_PX);
        return;
    }
    lv_anim_t drop;
    lv_anim_init(&drop);
    lv_anim_set_var(&drop, toast);
    lv_anim_set_exec_cb(&drop, dropTo);
    lv_anim_set_values(&drop, -TOAST_HEIGHT, TOAST_INSET_PX);
    lv_anim_set_duration(&drop, DROP_MS);
    lv_anim_set_path_cb(&drop, lv_anim_path_ease_out);
    lv_anim_start(&drop);
    lv_anim_t shrink;
    lv_anim_init(&shrink);
    lv_anim_set_var(&shrink, toast);
    lv_anim_set_exec_cb(&shrink, shrinkTo);
    lv_anim_set_values(&shrink, SCALE_WHOLE, 0);
    lv_anim_set_delay(&shrink, DROP_MS + (failed ? FAULT_MS : WORKS_MS));
    lv_anim_set_duration(&shrink, DROP_MS);
    lv_anim_set_path_cb(&shrink, lv_anim_path_ease_in);
    lv_anim_set_completed_cb(&shrink, shrunk);
    lv_anim_start(&shrink);
}

bool ToastView::isShowing() const {
    return isOpen() && toast != nullptr && !lv_obj_is_hidden(toast);
}
