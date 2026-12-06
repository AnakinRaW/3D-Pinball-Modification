#include "name-views.h"
#include "host/views/host-layouts.h"
#include <stdio.h>
#include <string.h>
#include "stage-views.h"

namespace {
constexpr int32_t RIM_PX = 2;   // the name box's rim

// the box naming the player
constexpr int32_t BOX_TEXT_X = 8;
constexpr size_t CAPTION_CHARS = 48;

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
void captionOf(const NameFor& who, char (&caption)[CAPTION_CHARS]) {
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

bool ChooseNameView::Keys::entry(const char* list, uint16_t i) {
    if (strcmp(list, "names") != 0 || i >= count || i >= NAMES_MAX) {
        return false;
    }
    // The name this player entered last is lit, with its bulb.
    const bool first = lit && i == 0;
    player->text = names[i];
    key->lit = first;
    last->skip = !first;
    return true;
}

void ChooseNameView::build(lv_obj_t* parent, const NameFor& who, const char* const* names,
                           uint8_t count, bool lit, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    SlideLayout* layout = HostLayouts::find("choose-name-view");
    if (layout == nullptr) {
        return;
    }
    char caption[CAPTION_CHARS];
    captionOf(who, caption);
    SlideWidget* captionWidget = layout->named("caption");
    captionWidget->text = caption;
    fill.names = names;
    fill.count = count;
    fill.lit = lit;
    fill.key = layout->named("name");
    fill.player = layout->named("player");
    fill.last = layout->named("last");
    buildLayout(slide, root, *layout, fill, ACTIONS);
    // The layout keeps no text of this call.
    captionWidget->text = "";
    fill.player->text = "";
}

bool NameView::Keys::entry(const char* list, uint16_t i) {
    if (strcmp(list, "letters") != 0 || i > uint16_t(LAST_LETTER - FIRST_LETTER)) {
        return false;
    }
    text[0] = char(FIRST_LETTER + i);
    key->text = text;
    return true;
}

void NameView::build(lv_obj_t* parent, const NameFor& who, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    memset(letters, 0, sizeof(letters));
    field = cursor = length = nullptr;
    SlideLayout* layout = HostLayouts::find("name-view");
    if (layout == nullptr) {
        return;
    }
    char caption[CAPTION_CHARS];
    captionOf(who, caption);
    SlideWidget* captionWidget = layout->named("caption");
    captionWidget->text = caption;
    fill.key = layout->named("letter");
    buildLayout(slide, root, *layout, fill, ACTIONS);
    // The layout keeps no text of this call.
    captionWidget->text = "";
    fill.key->text = "";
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

bool HighScoresView::Lines::entry(const char* list, uint16_t i) {
    if (strcmp(list, "entries") != 0 || i >= count || i >= PLACES) {
        return false;
    }
    const Entry& e = entries[i];
    line->y = top + step * int32_t(i);
    line->lit = e.fresh;
    place->text = placeName(uint8_t(i + 1));
    fresh->skip = !e.fresh;
    holder->text = e.name;
    View::score(e.score, digits);
    points->text = digits;
    return true;
}

void HighScoresView::build(lv_obj_t* parent, const char* game, const Entry* entries, uint8_t count,
                           const char* others, uint8_t seconds, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    again = nullptr;
    SlideLayout* layout = HostLayouts::find("high-scores-view");
    if (layout == nullptr) {
        return;
    }
    SlideWidget* header = layout->named("header");
    SlideWidget* othersWidget = layout->named("others");
    header->text = game;
    othersWidget->text = others != nullptr ? others : "";
    othersWidget->skip = others == nullptr;
    fill.entries = entries;
    fill.count = count;
    fill.line = layout->named("line");
    fill.place = layout->named("place");
    fill.fresh = layout->named("fresh");
    fill.holder = layout->named("holder");
    fill.points = layout->named("score");
    // The lines stand closer where the line of the players' scores follows them.
    fill.top = fill.line->y;
    fill.step = others != nullptr ? TABLE_STEP_SHORT_PX : TABLE_STEP_PX;
    buildLayout(slide, root, *layout, fill, ACTIONS);
    // The layout keeps no text and no place of this call.
    fill.line->y = fill.top;
    header->text = "";
    othersWidget->text = "";
    fill.place->text = "";
    fill.holder->text = "";
    fill.points->text = "";
    again = slide.object("again");
    setCountdown(seconds);
}

void HighScoresView::setCountdown(uint8_t seconds) {
    if (isOpen() && again != nullptr) {
        char text[AGAIN_CHARS];
        snprintf(text, sizeof(text), "PLAY AGAIN  #5e1016 %u#", unsigned(seconds));
        lv_label_set_text(lv_obj_get_child(again, 0), text);
    }
}
