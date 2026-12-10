#include "extras-view.h"
#include "host/views/view-files.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

void ExtrasView::build(lv_obj_t* parent, const State& state, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = viewFiles().find("extras-view");
    if (layout == nullptr) {
        return;
    }
    shown = state;
    buildLayout(slide, root, *layout, ACTIONS);
}

void ExtrasView::adjust(SlideWidget& w, uint16_t) {
    if (w.is("animated")) {
        w.on = shown.animated;
    } else if (w.is("boot_film")) {
        w.on = shown.bootFilm;
    } else if (w.is("replays")) {
        w.on = shown.replays;
    }
}
