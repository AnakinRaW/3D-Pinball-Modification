#include "reference-free-play.h"
#include "components/controls.h"
#include <stdio.h>

namespace {
constexpr int32_t HINT_Y = 30;       // the hint's distance below the score
constexpr size_t SCORE_CHARS = 12;   // the digits of an int32_t with its sign and 0 byte
}   // namespace

void ReferenceFreePlay::buildSlide(lv_obj_t* parent) {
    lv_obj_t* scoreLabel = lv_label_create(parent);
    lv_obj_set_style_text_font(scoreLabel, &jetbrains_mono_bold_20, 0);
    lv_obj_set_style_text_color(scoreLabel, lv_color_hex(controls::color::CYAN), 0);
    lv_obj_center(scoreLabel);
    lv_obj_t* hint = lv_label_create(parent);
    lv_obj_set_style_text_font(hint, &montserrat_semibold_12, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(controls::color::MUTED), 0);
    lv_label_set_text(hint, "Tap to score, hold to end");
    lv_obj_align(hint, LV_ALIGN_CENTER, 0, HINT_Y);
    char text[SCORE_CHARS];
    snprintf(text, sizeof text, "%ld", static_cast<long>(score(0)));
    lv_label_set_text(scoreLabel, text);
}
