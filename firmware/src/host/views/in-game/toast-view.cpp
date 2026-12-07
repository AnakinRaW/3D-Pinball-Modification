#include "toast-view.h"
#include "host/views/view-files.h"

namespace {
constexpr int32_t SCALE_WHOLE = 256;   // the shrink's steps

void dropTo(void* o, int32_t y) {
    lv_obj_set_y(static_cast<lv_obj_t*>(o), y);
}

void shrunk(lv_anim_t* a) {
    lv_obj_set_hidden(static_cast<lv_obj_t*>(a->var), true);
}
}   // namespace

// The toast shrinks toward its top right corner and fades as it goes. The step runs from
// SCALE_WHOLE, the whole toast, down to 0.
void ToastView::shrinkTo(lv_anim_t* a, int32_t step) {
    auto* v = static_cast<ToastView*>(lv_anim_get_user_data(a));
    const int32_t width = v->full.x - (v->full.x - v->bulbPx) * (SCALE_WHOLE - step) / SCALE_WHOLE;
    const int32_t height = v->full.y - (v->full.y - v->bulbPx) * (SCALE_WHOLE - step) / SCALE_WHOLE;
    lv_obj_set_size(v->toast, width, height);
    lv_obj_set_x(v->toast, v->right - width);
    lv_obj_set_style_opa(v->toast, step >= SCALE_WHOLE ? lv_opa_t(LV_OPA_COVER) : lv_opa_t(step),
                         0);
}

void ToastView::build(lv_obj_t* parent, Pressed pressed, void* context) {
    create(parent, false, pressed, context);
    toast = nullptr;
}

void ToastView::show(bool failed, const char* title, const char* detail, bool at) {
    if (!isOpen()) {
        return;
    }
    const SlideLayout* layout = viewFiles().find("toast-view");
    if (layout == nullptr) {
        return;
    }
    if (toast != nullptr) {
        lv_anim_delete(toast, nullptr);
        lv_obj_delete(toast);
        toast = nullptr;
    }
    shown = {failed, title, detail};
    buildLayout(slide, root(), *layout, ACTIONS);
    toast = slide.object("toast");
    // Only the toast of a failed device opens the warning lights.
    if (!failed) {
        lv_obj_set_clickable(toast, false);
    }
    // The toast stands where its file places it, and shrinks to the size of its bulb.
    lv_obj_update_layout(toast);
    full = {lv_obj_get_width(toast), lv_obj_get_height(toast)};
    right = lv_obj_get_x(toast) + full.x;
    bulbPx = lv_obj_get_width(slide.object("bulb"));
    const int32_t top = lv_obj_get_y(toast);
    if (at) {
        return;
    }
    lv_anim_t drop;
    lv_anim_init(&drop);
    lv_anim_set_var(&drop, toast);
    lv_anim_set_exec_cb(&drop, dropTo);
    lv_anim_set_values(&drop, -full.y, top);
    lv_anim_set_duration(&drop, DROP_MS);
    lv_anim_set_path_cb(&drop, lv_anim_path_ease_out);
    lv_anim_start(&drop);
    lv_anim_t shrink;
    lv_anim_init(&shrink);
    lv_anim_set_var(&shrink, toast);
    lv_anim_set_custom_exec_cb(&shrink, shrinkTo);
    lv_anim_set_user_data(&shrink, this);
    lv_anim_set_values(&shrink, SCALE_WHOLE, 0);
    lv_anim_set_delay(&shrink, DROP_MS + (failed ? FAULT_MS : WORKS_MS));
    lv_anim_set_duration(&shrink, DROP_MS);
    lv_anim_set_path_cb(&shrink, lv_anim_path_ease_in);
    lv_anim_set_completed_cb(&shrink, shrunk);
    lv_anim_start(&shrink);
}

// A failed device's toast is red, one that works again green.
void ToastView::adjust(SlideWidget& w, uint16_t) {
    if (w.is("toast")) {
        w.tone = shown.failed ? controls::Tone::FAULT : controls::Tone::WORKS;
    } else if (w.is("bulb")) {
        w.light = shown.failed ? controls::Light::FAILED : controls::Light::WORKS;
    } else if (w.is("title")) {
        w.text = shown.title;
    } else if (w.is("detail")) {
        w.text = shown.detail;
    }
}

bool ToastView::isShowing() const {
    return isOpen() && toast != nullptr && !lv_obj_is_hidden(toast);
}
