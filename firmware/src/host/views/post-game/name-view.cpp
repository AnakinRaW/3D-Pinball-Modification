#include "name-view.h"
#include "host/views/view-files.h"
#include <stdio.h>
#include <string.h>

namespace {
// the keys
constexpr char FIRST_LETTER = 'A';
constexpr char LAST_LETTER = 'Z';
constexpr int32_t DELETE_KEY = 0;   // KEY's value for delete
constexpr size_t LENGTH_CHARS = 24;
}   // namespace

void NameFor::caption(char (&out)[CAPTION_CHARS]) const {
    char digits[View::SCORE_CHARS];
    View::score(score, digits);
    if (place != 0) {
        snprintf(out, sizeof(out), "PLAYER %u \xC2\xB7 %s \xC2\xB7 #%06lx %s#", unsigned(player),
                 View::placeName(place), static_cast<unsigned long>(controls::color::CYAN), digits);
    } else {
        snprintf(out, sizeof(out), "PLAYER %u \xC2\xB7 #%06lx %s#", unsigned(player),
                 static_cast<unsigned long>(controls::color::CYAN), digits);
    }
}

void NameView::build(lv_obj_t* parent, const NameFor& who, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    memset(letters, 0, sizeof(letters));
    field = length = nullptr;
    const SlideLayout* layout = viewFiles().find("name-view");
    if (layout == nullptr) {
        return;
    }
    char text[NameFor::CAPTION_CHARS];
    who.caption(text);
    caption = text;
    buildLayout(slide, root, *layout, ACTIONS);
    field = slide.object("field");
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
    char text[LENGTH_CHARS];
    snprintf(text, sizeof(text), "%u / %u", unsigned(strlen(letters)), unsigned(LETTERS_MAX));
    lv_label_set_text(length, text);
}
