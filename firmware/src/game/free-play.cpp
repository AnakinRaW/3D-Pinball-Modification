#include "game/free-play.h"
#include "components/lamps.h"
#include "components/screen.h"
#include "game/machine.h"
#include "logging/debug-log.h"
#include <string.h>

constexpr Layer LAYER = {0, 0};   // the game's one layer of lamps and its slide
constexpr char SLIDE[] = "free-play/play";

int64_t FreePlay::score(uint8_t player) const {
    return player < playerCount ? points[player] : 0;
}

bool FreePlay::joinable() const {
    return playing && !over && current == 0 && playerCount < MAX_PLAYERS;
}

bool FreePlay::addPlayer() {
    if (!joinable()) {
        DEBUG_LOG("FreePlay::addPlayer: no player may join now\n");
        return false;
    }
    points[playerCount] = 0;
    playerCount = uint8_t(playerCount + 1);
    showScore();
    return true;
}

void FreePlay::start(Machine& machine) {
    slideParent = nullptr;
    playing = false;
    over = false;
    playerCount = 1;
    current = 0;
    for (int32_t& p : points) {
        p = 0;
    }
    machine.lamps.groups(LAYER).perimeterLeft.set(Paint(RainbowColors_p, By::POSITION));
    showScore();
    lv_obj_t* parent = machine.screen.slide(LAYER);
    if (parent != nullptr) {
        buildSlide(parent, machine.slides);
    }
}

void FreePlay::buildSlide(lv_obj_t* parent, SlideFiles& slides) {
    setScore();
    strip.follow(*this);
    buildInto(parent, slides);
}

void FreePlay::buildInto(lv_obj_t* parent, SlideFiles& slides) {
    slideParent = parent;
    files = &slides;
    const SlideLayout* layout = slides.find(SLIDE);
    if (layout == nullptr) {
        return;
    }
    slide.build(parent, *layout, values);
    strip.attach(slide, *this);
}

const char* const* FreePlay::slideValues(size_t& count) const {
    count = sizeof SLIDE_VALUES / sizeof SLIDE_VALUES[0];
    return SLIDE_VALUES;
}

lv_subject_t* FreePlay::Values::value(const char* name) {
    return strcmp(name, SLIDE_VALUES[0]) == 0 ? game.scoreValue : game.strip.value(name);
}

void FreePlay::Values::adjust(SlideWidget& w, uint16_t item) {
    (void)item;
    game.strip.adjust(w, game);
}

bool FreePlay::Values::inState(const SlideWidget& w, const char* state, uint16_t item) {
    (void)item;
    return game.strip.inState(w, state, game);
}

void FreePlay::play() {
    playing = true;
    // A player may join from now on, so + PLAYER shows.
    showScore();
}

void FreePlay::end() {
    playing = false;
    showScore();
}

void FreePlay::stop() {
    // The host clears the slide, and the labels' observers of the scores go with it.
    slide.forget();
    slideParent = nullptr;
}

void FreePlay::event(const PinballEvent& e) {
    if (!playing) {
        return;
    }
    if (e.type == EventType::SCREEN_TAPPED || e.type == EventType::TOGGLE_SWITCHED) {
        points[current] = points[current] + POINTS;
        showScore();
    } else if (e.type == EventType::SCREEN_HELD) {
        // A resting finger ends the turn, and the last player's turn ends play.
        if (current + 1 < playerCount) {
            current = uint8_t(current + 1);
            showScore();
        } else {
            over = true;
            showScore();
        }
    }
}

void FreePlay::update(uint32_t now) {
    (void)now;
}

void FreePlay::showScore() {
    setScore();
    if (strip.follow(*this) && slideParent != nullptr && files != nullptr) {
        // The strip's slots changed, so the slide builds anew with them.
        slide.forget();
        lv_obj_clean(slideParent);
        buildInto(slideParent, *files);
    }
}

void FreePlay::setScore() {
    // LVGL makes the subject on first use, since it may not have started when the game is made.
    // The game keeps it for good.
    if (scoreValue == nullptr) {
        scoreValue = lv_subject_create(LV_SUBJECT_TYPE_INT);
    }
    if (scoreValue != nullptr) {
        lv_subject_set_int(scoreValue, points[current]);
    }
}
