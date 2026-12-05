#include "game/free-play.h"
#include "components/lamps.h"
#include "components/screen.h"
#include "game/machine.h"
#include "host/views/controls.h"
#include <stdio.h>

constexpr Layer LAYER = {0, 0};      // the game's one layer of lamps and its slide
constexpr int32_t HINT_Y = 30;       // the hint's distance below the score
constexpr size_t SCORE_CHARS = 12;   // the digits of an int32_t with its sign and 0 byte

int32_t FreePlay::score(uint8_t player) const {
    return player == 0 ? points : 0;
}

void FreePlay::start(Machine& machine) {
    playing = false;
    over = false;
    points = 0;
    machine.lamps.groups(LAYER).perimeterLeft.set(Paint(RainbowColors_p, By::POSITION));
    lv_obj_t* slide = machine.screen.slide(LAYER);
    scoreLabel = nullptr;
    if (slide == nullptr) {
        return;
    }
    scoreLabel = lv_label_create(slide);
    lv_obj_set_style_text_font(scoreLabel, &jetbrains_mono_bold_20, 0);
    lv_obj_set_style_text_color(scoreLabel, lv_color_hex(controls::color::CYAN), 0);
    lv_obj_center(scoreLabel);
    lv_obj_t* hint = lv_label_create(slide);
    lv_obj_set_style_text_font(hint, &montserrat_semibold_12, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(controls::color::MUTED), 0);
    lv_label_set_text(hint, "Tap to score, hold to end");
    lv_obj_align(hint, LV_ALIGN_CENTER, 0, HINT_Y);
    showScore();
}

void FreePlay::play() {
    playing = true;
}

void FreePlay::end() {
    playing = false;
}

void FreePlay::stop() {
    // The host clears the slide with the label.
    scoreLabel = nullptr;
}

void FreePlay::event(const PinballEvent& e) {
    if (!playing) {
        return;
    }
    if (e.type == EventType::SCREEN_TAPPED || e.type == EventType::TOGGLE_SWITCHED) {
        points = points + POINTS;
        showScore();
    } else if (e.type == EventType::SCREEN_HELD) {
        over = true;
    }
}

void FreePlay::update(uint32_t now) {
    (void)now;
}

void FreePlay::showScore() {
    if (scoreLabel == nullptr) {
        return;
    }
    char text[SCORE_CHARS];
    snprintf(text, sizeof text, "%ld", static_cast<long>(points));
    lv_label_set_text(scoreLabel, text);
}
