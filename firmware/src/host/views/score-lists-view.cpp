#include "score-lists-view.h"
#include "host/views/view-files.h"
#include <string.h>

void ScoreListsView::build(lv_obj_t* parent, const List& list, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = viewFiles().find("score-lists-view");
    if (layout == nullptr) {
        return;
    }
    shown = &list;
    buildLayout(slide, root, *layout, ACTIONS);
    shown = nullptr;
}

uint16_t ScoreListsView::items(const char* list) {
    if (strcmp(list, "entries") != 0 || shown == nullptr) {
        return 0;
    }
    return shown->count < PLACES ? shown->count : PLACES;
}

void ScoreListsView::adjust(SlideWidget& w, uint16_t item) {
    if (w.is("header")) {
        w.text = shown->game;
    } else if (w.is("list")) {
        w.text = shown->name;
    } else if (w.is("previous") || w.is("next")) {
        w.skip = !shown->stepping;
    } else if (w.is("empty")) {
        w.skip = shown->count > 0;
    } else if (item >= shown->count) {
        return;
    } else if (w.is("place")) {
        w.text = placeName(uint8_t(item + 1));
    } else if (w.is("holder")) {
        w.text = shown->entries[item].name;
    } else if (w.is("score")) {
        View::entry(shown->entries[item].value, shown->times, digits);
        w.text = digits;
    }
}
