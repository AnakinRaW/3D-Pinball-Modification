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

void ChooseNameView::Keys::entryBuilt(const char*, uint16_t i) {
    view->bind(view->slide.object("name"), NAME, i);
}

void ChooseNameView::build(lv_obj_t* parent, const NameFor& who, const char* const* names,
                           uint8_t count, bool lit, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    SlideLayout* layout = HostLayouts::findWith(
        "choose-name-view", {"caption", "skip", "name", "player", "last", "other"});
    if (layout == nullptr) {
        return;
    }
    char caption[CAPTION_CHARS];
    captionOf(who, caption);
    SlideWidget* captionWidget = layout->named("caption");
    captionWidget->text = caption;
    fill.view = this;
    fill.names = names;
    fill.count = count;
    fill.lit = lit;
    fill.key = layout->named("name");
    fill.player = layout->named("player");
    fill.last = layout->named("last");
    slide.build(root, *layout, fill);
    // The layout keeps no text of this call.
    captionWidget->text = "";
    fill.player->text = "";
    bind(slide.object("skip"), SKIP);
    bind(slide.object("other"), OTHER);
}

bool NameView::Keys::entry(const char* list, uint16_t i) {
    if (strcmp(list, "letters") != 0 || i > uint16_t(LAST_LETTER - FIRST_LETTER)) {
        return false;
    }
    text[0] = char(FIRST_LETTER + i);
    key->text = text;
    return true;
}

void NameView::Keys::entryBuilt(const char*, uint16_t i) {
    lv_obj_t* k = view->slide.object("letter");
    view->bind(k, KEY, FIRST_LETTER + int32_t(i));
    lv_obj_add_event_cb(k, typed, LV_EVENT_CLICKED, view);
}

void NameView::build(lv_obj_t* parent, const NameFor& who, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    memset(letters, 0, sizeof(letters));
    field = cursor = length = nullptr;
    SlideLayout* layout = HostLayouts::findWith(
        "name-view", {"caption", "field", "cursor", "length", "skip", "letter", "delete", "ok"});
    if (layout == nullptr) {
        return;
    }
    char caption[CAPTION_CHARS];
    captionOf(who, caption);
    SlideWidget* captionWidget = layout->named("caption");
    captionWidget->text = caption;
    fill.view = this;
    fill.key = layout->named("letter");
    slide.build(root, *layout, fill);
    // The layout keeps no text of this call.
    captionWidget->text = "";
    fill.key->text = "";
    field = slide.object("field");
    cursor = slide.object("cursor");
    length = slide.object("length");
    bind(slide.object("skip"), SKIP);
    lv_obj_t* del = slide.object("delete");
    bind(del, KEY, DELETE_KEY);
    lv_obj_add_event_cb(del, typed, LV_EVENT_CLICKED, this);
    lv_obj_add_event_cb(
        slide.object("ok"),
        [](lv_event_t* e) {
            auto* v = static_cast<NameView*>(lv_event_get_user_data(e));
            v->report(OK, int32_t(strlen(v->letters)));
        },
        LV_EVENT_CLICKED, this);
    showName();
}

// A letter key adds its letter while the name has room, and delete takes the last one off. The
// key's binding then tells the host.
void NameView::typed(lv_event_t* e) {
    auto* v = static_cast<NameView*>(lv_event_get_user_data(e));
    lv_obj_t* k = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
    const auto packed = reinterpret_cast<uintptr_t>(lv_obj_get_user_data(k));
    const auto letter = char(packed >> 8);
    const size_t n = strlen(v->letters);
    if (letter == DELETE_KEY) {
        if (n > 0) {
            v->letters[n - 1] = '\0';
        }
    } else if (n < LETTERS_MAX) {
        v->letters[n] = letter;
    }
    v->showName();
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
    SlideLayout* layout =
        HostLayouts::findWith("high-scores-view", {"header", "line", "place", "fresh", "holder",
                                                   "score", "others", "games", "again"});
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
    slide.build(root, *layout, fill);
    // The layout keeps no text and no place of this call.
    fill.line->y = fill.top;
    header->text = "";
    othersWidget->text = "";
    fill.place->text = "";
    fill.holder->text = "";
    fill.points->text = "";
    bind(slide.object("games"), GAMES);
    again = slide.object("again");
    bind(again, PLAY_AGAIN);
    setCountdown(seconds);
}

void HighScoresView::setCountdown(uint8_t seconds) {
    if (isOpen() && again != nullptr) {
        char text[AGAIN_CHARS];
        snprintf(text, sizeof(text), "PLAY AGAIN  #5e1016 %u#", unsigned(seconds));
        lv_label_set_text(lv_obj_get_child(again, 0), text);
    }
}
