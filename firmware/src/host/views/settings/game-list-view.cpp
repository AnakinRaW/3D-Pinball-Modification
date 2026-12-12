#include "game-list-view.h"
#include "host/views/view-files.h"
#include <string.h>

void GameListView::build(lv_obj_t* parent, const Game* list, uint8_t n, Pressed pressed,
                         void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = viewFiles().find("game-list-view");
    if (layout == nullptr) {
        return;
    }
    games = list;
    count = n < ROWS ? n : ROWS;
    buildLayout(slide, root, *layout, ACTIONS);
    games = nullptr;
}

uint16_t GameListView::items(const char* list) {
    return strcmp(list, "games") == 0 ? count : 0;
}

void GameListView::adjust(SlideWidget& w, uint16_t item) {
    if (w.is("game") && item < count) {
        w.text = games[item].title;
        w.detail = games[item].detail;
    }
}
