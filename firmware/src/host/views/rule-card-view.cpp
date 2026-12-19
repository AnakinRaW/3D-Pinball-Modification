#include "rule-card-view.h"
#include "host/views/view-files.h"
#include <string.h>

void RuleCardView::build(lv_obj_t* parent, const Card& shown, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = viewFiles().find("rule-card-view");
    if (layout == nullptr) {
        return;
    }
    card = &shown;
    count = shown.count < LINES ? shown.count : LINES;
    buildLayout(slide, root, *layout, ACTIONS);
    card = nullptr;
}

uint16_t RuleCardView::items(const char* list) {
    return strcmp(list, "lines") == 0 ? count : 0;
}

void RuleCardView::adjust(SlideWidget& w, uint16_t item) {
    if (w.is("back")) {
        w.skip = card->inGame;
    } else if (w.is("close")) {
        w.skip = !card->inGame;
    } else if (w.is("lists")) {
        w.skip = card->inGame || !card->lists;
    } else if (w.is("heading")) {
        w.text = card->heading;
    } else if (w.is("empty")) {
        w.skip = count > 0;
    } else if (w.is("title") && item < count) {
        w.text = card->lines[item].title;
    } else if (w.is("text") && item < count) {
        w.text = card->lines[item].text;
    }
}
