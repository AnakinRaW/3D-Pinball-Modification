#include "name-views.h"
#include "host/views/host-layouts.h"
#include <stdio.h>
#include <string.h>
#include "stage-views.h"

namespace {
constexpr int32_t RIM_PX = 2;   // the name box's rim

// the box naming the player
constexpr int32_t BOX_TEXT_X = 8;

// the keys
constexpr char FIRST_LETTER = 'A';
constexpr char LAST_LETTER = 'Z';
constexpr int32_t DELETE_KEY = 0;   // KEY's value for delete
constexpr int32_t FIELD_SPACE_PX = 2;
constexpr int32_t CURSOR_GAP_PX = 3;
constexpr int32_t CURSOR_Y = 19;
constexpr size_t LENGTH_CHARS = 24;

// the high scores
constexpr int32_t TABLE_STEP_PX = 27;
constexpr int32_t TABLE_STEP_SHORT_PX = 24;   // the table's step with a line of scores below it
constexpr size_t AGAIN_CHARS = 32;

/// Writes the caption of the box that names the player, the place and the score.
void captionOf(const NameFor& who, char (&caption)[NameFor::CAPTION_CHARS]) {
    char digits[View::SCORE_CHARS];
    View::score(who.score, digits);
    if (who.place != 0) {
        snprintf(caption, sizeof(caption), "PLAYER %u \xC2\xB7 %s \xC2\xB7 #78ffe6 %s#",
                 unsigned(who.player), placeName(who.place), digits);
    } else {
        snprintf(caption, sizeof(caption), "PLAYER %u \xC2\xB7 #78ffe6 %s#", unsigned(who.player),
                 digits);
    }
}
}   // namespace

void ChooseNameView::build(lv_obj_t* parent, const NameFor& who, const char* const* list, uint8_t n,
                           bool first, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = HostLayouts::find("choose-name-view");
    if (layout == nullptr) {
        return;
    }
    char text[NameFor::CAPTION_CHARS];
    captionOf(who, text);
    caption = text;
    names = list;
    count = n < NAMES_MAX ? n : NAMES_MAX;
    lit = first;
    buildLayout(slide, root, *layout, ACTIONS);
}

uint16_t ChooseNameView::items(const char* list) {
    return strcmp(list, "names") == 0 ? count : 0;
}

void ChooseNameView::adjust(SlideWidget& w, uint16_t item) {
    // The name this player entered last is lit, with its bulb.
    const bool last = lit && item == 0;
    if (w.is("caption")) {
        w.text = caption;
    } else if (w.is("name")) {
        w.lit = last;
    } else if (w.is("player") && item < count) {
        w.text = names[item];
    } else if (w.is("last")) {
        w.skip = !last;
    }
}

void NameView::build(lv_obj_t* parent, const NameFor& who, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    memset(letters, 0, sizeof(letters));
    field = cursor = length = nullptr;
    const SlideLayout* layout = HostLayouts::find("name-view");
    if (layout == nullptr) {
        return;
    }
    char text[NameFor::CAPTION_CHARS];
    captionOf(who, text);
    caption = text;
    buildLayout(slide, root, *layout, ACTIONS);
    field = slide.object("field");
    cursor = slide.object("cursor");
    length = slide.object("length");
    showName();
}

// A letter key adds its letter while the name has room, and delete takes the last one off. The
// host then hears the key.
void NameView::pressed(uint8_t action, int32_t value) {
    const size_t n = strlen(letters);
    if (action == KEY) {
        // A key's value is its place among the letters.
        const char letter = char(FIRST_LETTER + value);
        if (n < LETTERS_MAX) {
            letters[n] = letter;
        }
        showName();
        report(KEY, letter);
    } else if (action == ERASE) {
        if (n > 0) {
            letters[n - 1] = '\0';
        }
        showName();
        report(KEY, DELETE_KEY);
    } else if (action == OK) {
        report(OK, int32_t(n));
    } else {
        report(action, value);
    }
}

uint16_t NameView::items(const char* list) {
    return strcmp(list, "letters") == 0 ? uint16_t(LAST_LETTER - FIRST_LETTER + 1) : 0;
}

void NameView::adjust(SlideWidget& w, uint16_t item) {
    if (w.is("caption")) {
        w.text = caption;
    } else if (w.is("letter")) {
        letter[0] = char(FIRST_LETTER + item);
        w.text = letter;
    }
}

void NameView::showName() {
    if (field == nullptr) {
        return;
    }
    lv_label_set_text(field, letters);
    lv_point_t size;
    lv_text_get_size(&size, letters, &jetbrains_mono_bold_20, FIELD_SPACE_PX, 0, LV_COORD_MAX,
                     LV_TEXT_FLAG_NONE);
    lv_obj_set_pos(cursor, BOX_TEXT_X - RIM_PX + size.x + CURSOR_GAP_PX, CURSOR_Y - RIM_PX);
    char text[LENGTH_CHARS];
    snprintf(text, sizeof(text), "%u / %u", unsigned(strlen(letters)), unsigned(LETTERS_MAX));
    lv_label_set_text(length, text);
}

void HighScoresView::build(lv_obj_t* parent, const char* game, const Entry* list, uint8_t n,
                           const char* others, uint8_t seconds, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    again = nullptr;
    const SlideLayout* layout = HostLayouts::find("high-scores-view");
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
        // The lines stand closer where the line of the players' scores follows them.
        const int32_t step = shown.others != nullptr ? TABLE_STEP_SHORT_PX : TABLE_STEP_PX;
        w.y += step * int32_t(item);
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
        snprintf(text, sizeof(text), "PLAY AGAIN  #5e1016 %u#", unsigned(seconds));
        lv_label_set_text(lv_obj_get_child(again, 0), text);
    }
}
