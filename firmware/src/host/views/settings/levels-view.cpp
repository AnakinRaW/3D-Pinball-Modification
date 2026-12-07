#include "levels-view.h"
#include "host/views/view-files.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr int32_t HALF = 2;
}   // namespace

void LevelsView::build(lv_obj_t* parent, const Levels& l, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    levels[0] = levels[1] = nullptr;
    const SlideLayout* layout = viewFiles().find("levels-view");
    if (layout == nullptr) {
        return;
    }
    shown = &l;
    buildLayout(slide, root, *layout, ACTIONS);
    levels[0] = slide.object("first");
    levels[1] = slide.object("second");
}

void LevelsView::adjust(SlideWidget& w, uint16_t) {
    if (w.is("header")) {
        w.text = shown->title;
    } else if (w.is("first") || w.is("second")) {
        const uint8_t i = w.is("first") ? 0 : 1;
        w.text = shown->names[i];
        w.fill = shown->fill;
        w.value = shown->values[i];
    }
}

int32_t LevelsView::level(uint8_t which) const {
    return isOpen() && which < HALF && levels[which] != nullptr
               ? lv_slider_get_value(controls::levelTrack(levels[which]))
               : 0;
}
