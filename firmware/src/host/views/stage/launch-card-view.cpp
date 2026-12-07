#include "launch-card-view.h"
#include "host/views/view-files.h"
#include <string.h>

void LaunchCardView::build(lv_obj_t* parent, const char* name, uint32_t highScore) {
    lv_obj_t* root = create(parent, true, nullptr, nullptr);
    const SlideLayout* layout = viewFiles().find("launch-card-view");
    if (layout == nullptr) {
        return;
    }
    char text[SCORE_CHARS];
    score(highScore, text);
    game = name;
    digits = text;
    slide.build(root, *layout, *this);
}

void LaunchCardView::adjust(SlideWidget& w, uint16_t) {
    if (w.is("name")) {
        w.text = game;
    } else if (w.is("score")) {
        w.text = digits;
    }
}
