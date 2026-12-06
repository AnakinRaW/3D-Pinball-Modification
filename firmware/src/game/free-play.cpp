#include "game/free-play.h"
#include "components/lamps.h"
#include "components/screen.h"
#include "game/machine.h"
#include "host/views/host-layouts.h"
#include <string.h>

constexpr Layer LAYER = {0, 0};   // the game's one layer of lamps and its slide
constexpr char SLIDE[] = "free-play/play";

int32_t FreePlay::score(uint8_t player) const {
    return player == 0 ? points : 0;
}

void FreePlay::start(Machine& machine) {
    playing = false;
    over = false;
    points = 0;
    machine.lamps.groups(LAYER).perimeterLeft.set(Paint(RainbowColors_p, By::POSITION));
    showScore();
    lv_obj_t* parent = machine.screen.slide(LAYER);
    if (parent != nullptr) {
        buildSlide(parent);
    }
}

void FreePlay::buildSlide(lv_obj_t* parent) {
    showScore();
    const SlideLayout* layout = HostLayouts::find(SLIDE);
    if (layout != nullptr) {
        slide.build(parent, *layout, values);
    }
}

const char* const* FreePlay::slideValues(size_t& count) const {
    count = sizeof SLIDE_VALUES / sizeof SLIDE_VALUES[0];
    return SLIDE_VALUES;
}

lv_subject_t* FreePlay::Values::value(const char* name) {
    return strcmp(name, SLIDE_VALUES[0]) == 0 ? game.scoreValue : nullptr;
}

void FreePlay::play() {
    playing = true;
}

void FreePlay::end() {
    playing = false;
}

void FreePlay::stop() {
    // The host clears the slide, and the label's observer of the score goes with it.
    slide.forget();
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
    // LVGL makes the subject on first use, since it may not have started when the game is made.
    // The game keeps it for good.
    if (scoreValue == nullptr) {
        scoreValue = lv_subject_create(LV_SUBJECT_TYPE_INT);
    }
    if (scoreValue != nullptr) {
        lv_subject_set_int(scoreValue, points);
    }
}
