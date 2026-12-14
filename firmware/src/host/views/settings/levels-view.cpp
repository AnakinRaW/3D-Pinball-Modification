#include "levels-view.h"
#include "host/views/view-files.h"
#include "logging/debug-log.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr uint8_t FEWEST = 2;   // the levels a page shows at least
/// The widgets of the levels, two spread over the page and three stacked
constexpr const char* SPREAD[] = {"first", "second"};
constexpr const char* STACKED[] = {"top", "middle", "bottom"};

/// Gets the index of a level's widget among @p names, or -1 where it is none of them.
template <size_t N> int8_t indexIn(const SlideWidget& w, const char* const (&names)[N]) {
    for (size_t i = 0; i < N; ++i) {
        if (w.is(names[i])) {
            return int8_t(i);
        }
    }
    return -1;
}
}   // namespace

void LevelsView::build(lv_obj_t* parent, const Levels& l, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    for (lv_obj_t*& level : levels) {
        level = nullptr;
    }
    count = l.count < FEWEST ? FEWEST : (l.count > MOST ? MOST : l.count);
    if (count != l.count) {
        DEBUG_LOG("LevelsView::build: %u levels, held at %u\n", l.count, count);
    }
    const SlideLayout* layout = viewFiles().find("levels-view");
    if (layout == nullptr) {
        return;
    }
    shown = &l;
    buildLayout(slide, root, *layout, ACTIONS);
    for (uint8_t i = 0; i < count; ++i) {
        levels[i] = slide.object(count == FEWEST ? SPREAD[i] : STACKED[i]);
    }
}

void LevelsView::adjust(SlideWidget& w, uint16_t) {
    if (w.is("header")) {
        w.text = shown->title;
        return;
    }
    const int8_t spread = indexIn(w, SPREAD);
    const int8_t stacked = indexIn(w, STACKED);
    const int8_t i = count == FEWEST ? spread : stacked;
    if (i < 0) {
        // The level belongs to the arrangement the count does not take.
        w.skip = spread >= 0 || stacked >= 0;
        return;
    }
    w.text = shown->names[i];
    w.fill = shown->fill;
    w.value = shown->values[i];
}

int32_t LevelsView::level(uint8_t which) const {
    return isOpen() && which < count && levels[which] != nullptr
               ? lv_slider_get_value(controls::levelTrack(levels[which]))
               : 0;
}
