#include "launch-card-view.h"
#include "host/views/view-files.h"
#include <string.h>

void LaunchCardView::build(lv_obj_t* parent, const Card& card) {
    lv_obj_t* root = create(parent, true, nullptr, nullptr);
    const SlideLayout* layout = viewFiles().find("launch-card-view");
    if (layout == nullptr) {
        return;
    }
    shown = &card;
    slide.build(root, *layout, *this);
    shown = nullptr;
}

void LaunchCardView::adjust(SlideWidget& w, uint16_t) {
    if (w.is("name")) {
        w.text = shown->name;
    } else if (w.is("modes")) {
        w.skip = shown->modes[0] == '\0';
        w.text = shown->modes;
    } else if (w.is("best")) {
        w.skip = shown->caption[0] == '\0';
        w.y = shown->modes[0] == '\0' ? BOX_Y_PX : BOX_BELOW_MODES_PX;
    } else if (w.is("caption")) {
        w.text = shown->caption;
    } else if (w.is("score")) {
        w.text = shown->best;
    }
}
