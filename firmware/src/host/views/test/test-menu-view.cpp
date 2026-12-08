#include "test-menu-view.h"
#include <string.h>

void TestMenuView::tiles(const char* const* list, uint8_t count, uint16_t stations) {
    names = list;
    tileCount = count < TILES_MAX ? count : TILES_MAX;
    withStation = stations;
}

uint16_t TestMenuView::items(const char* list) {
    return strcmp(list, "stations") == 0 ? tileCount : 0;
}

void TestMenuView::adjust(SlideWidget& w, uint16_t item) {
    TestView::adjust(w, item);
    if (item >= tileCount) {
        return;
    }
    const bool station = ((uint32_t(withStation) >> item) & 1U) != 0;
    if (w.is("station")) {
        w.tone = station ? controls::Tone::NOTE : controls::Tone::WORKS;
        // A tile without a station takes no touch.
        if (!station) {
            w.onPress = "";
        }
    } else if (w.is("device")) {
        w.text = names[item];
        w.color = station ? controls::color::CREAM : controls::color::DIM_TEXT;
    }
}
