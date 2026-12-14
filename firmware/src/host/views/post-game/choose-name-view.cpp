#include "choose-name-view.h"
#include "host/views/view-files.h"
#include <stdio.h>
#include <string.h>

void ChooseNameView::build(lv_obj_t* parent, const NameFor& who, const char* const* list, uint8_t n,
                           bool first, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = viewFiles().find("choose-name-view");
    if (layout == nullptr) {
        return;
    }
    char text[NameFor::CAPTION_CHARS];
    who.caption(text);
    caption = text;
    whom = &who;
    names = list;
    count = n < NAMES_MAX ? n : NAMES_MAX;
    lit = first;
    buildLayout(slide, root, *layout, ACTIONS);
    whom = nullptr;
}

uint16_t ChooseNameView::items(const char* list) {
    return strcmp(list, "names") == 0 ? count : 0;
}

void ChooseNameView::adjust(SlideWidget& w, uint16_t item) {
    // The name this player entered last is lit, with its bulb.
    const bool last = lit && item == 0;
    if (whom != nullptr && whom->adjust(w, caption)) {
        return;
    }
    if (w.is("name")) {
        w.lit = last;
    } else if (w.is("player") && item < count) {
        w.text = names[item];
    } else if (w.is("last")) {
        w.skip = !last;
    }
}
