#include "high-scores-view.h"
#include "host/views/view-files.h"
#include <stdio.h>
#include <string.h>

namespace {
// the high scores
constexpr int32_t CLOSER_PX = 3;   // the lines close up above the line of the players' scores
constexpr size_t AGAIN_CHARS = 32;
}   // namespace

void HighScoresView::build(lv_obj_t* parent, const char* game, const Entry* list, uint8_t n,
                           const char* others, uint8_t seconds, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    again = nullptr;
    const SlideLayout* layout = viewFiles().find("high-scores-view");
    if (layout == nullptr) {
        return;
    }
    shown = {game, list, n < PLACES ? n : PLACES, others};
    buildLayout(slide, root, *layout, ACTIONS);
    again = slide.object("again");
    setCountdown(seconds);
}

uint16_t HighScoresView::items(const char* list) {
    return strcmp(list, "entries") == 0 ? shown.count : 0;
}

void HighScoresView::adjust(SlideWidget& w, uint16_t item) {
    if (w.is("header")) {
        w.text = shown.game;
        return;
    }
    if (w.is("table")) {
        w.gap -= shown.others != nullptr ? CLOSER_PX : 0;
        return;
    }
    if (w.is("others")) {
        w.text = shown.others != nullptr ? shown.others : "";
        w.skip = shown.others == nullptr;
        return;
    }
    if (item >= shown.count) {
        return;
    }
    const Entry& e = shown.entries[item];
    if (w.is("line")) {
        w.lit = e.fresh;
    } else if (w.is("place")) {
        w.text = placeName(uint8_t(item + 1));
    } else if (w.is("fresh")) {
        w.skip = !e.fresh;
    } else if (w.is("holder")) {
        w.text = e.name;
    } else if (w.is("score")) {
        View::score(e.score, digits);
        w.text = digits;
    }
}

void HighScoresView::setCountdown(uint8_t seconds) {
    if (isOpen() && again != nullptr) {
        char text[AGAIN_CHARS];
        snprintf(text, sizeof(text), "PLAY AGAIN  #%06lx %u#",
                 static_cast<unsigned long>(controls::color::SHADOW), unsigned(seconds));
        lv_label_set_text(controls::buttonLabel(again), text);
    }
}
