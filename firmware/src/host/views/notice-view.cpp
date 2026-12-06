#include "notice-view.h"
#include "host/views/host-layouts.h"
#include <string.h>

namespace {
constexpr int32_t HALF = 2;
constexpr int32_t TEXT_ROOM_PX = 16;   // a button's rim and the room inside it, both sides
constexpr uint8_t NOT_NUMBERED = 0xFF;

/// Gets the number of a widget named @p stem with a number, such as 1 for "title_1".
///
/// @return  NOT_NUMBERED for any other name.
uint8_t numberOf(const SlideWidget& w, const char* stem) {
    const size_t n = strlen(stem);
    if (strncmp(w.name, stem, n) != 0 || w.name[n] != '_' || w.name[n + 1] < '0' ||
        w.name[n + 1] > '9' || w.name[n + 2] != '\0') {
        return NOT_NUMBERED;
    }
    return uint8_t(w.name[n + 1] - '0');
}

/// Sets a button's text a size smaller where it would reach the plaque's rim, as the storyboard
/// does for KEEP PLAYING.
void fit(lv_obj_t* button) {
    lv_obj_t* l = lv_obj_get_child(button, 0);
    lv_point_t size;
    lv_text_get_size(&size, lv_label_get_text(l), lv_obj_get_style_text_font(l, LV_PART_MAIN), 0, 0,
                     LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (size.x > lv_obj_get_style_width(button, LV_PART_MAIN) - TEXT_ROOM_PX) {
        lv_obj_set_style_text_font(button, &archivo_black_12, 0);
    }
}
}   // namespace

void NoticeView::build(lv_obj_t* parent, const Notice& notice, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = HostLayouts::find("notice-view");
    if (layout == nullptr) {
        return;
    }
    const SlideWidget* body = layout->named("body");
    const SlideWidget* buttons = layout->named("buttons");
    // Two buttons share the body's width beside the gap between them and their glow.
    buttonWidth = (notice.width - body->padding.left - body->padding.right - buttons->gap -
                   controls::GAP_PX * HALF) /
                  HALF;
    shown = &notice;
    buildLayout(slide, root, *layout, ACTIONS);
    if (notice.secondary != nullptr) {
        fit(slide.object("secondary"));
    }
    fit(slide.object("primary"));
}

void NoticeView::adjust(SlideWidget& w, uint16_t) {
    const Notice& notice = *shown;
    if (w.is("background")) {
        // A modal card dims the page beneath. Any other stands on the sunburst background over a
        // clear backdrop.
        w.skip = notice.modal;
    } else if (w.is("backdrop")) {
        w.shade = notice.modal;
    } else if (w.is("card")) {
        w.tone = notice.tone;
        w.text = notice.title;
        w.width = notice.width;
    } else if (w.is("secondary")) {
        w.skip = notice.secondary == nullptr;
        w.text = notice.secondary != nullptr ? notice.secondary : "";
        w.width = buttonWidth;
    } else if (w.is("primary")) {
        w.text = notice.primary;
        w.plaque = notice.primaryPlaque;
        w.width = buttonWidth;
    } else {
        adjustLine(w);
    }
}

// The rows past the notice's lines are left out, and a line without detail shows none.
void NoticeView::adjustLine(SlideWidget& w) const {
    const uint8_t row = numberOf(w, "line");
    const uint8_t bulb = numberOf(w, "bulb");
    const uint8_t title = numberOf(w, "title");
    const uint8_t detail = numberOf(w, "detail");
    if (row != NOT_NUMBERED) {
        w.skip = row >= shown->count;
    } else if (bulb < shown->count) {
        w.skip = !shown->lines[bulb].bulb;
        w.light = shown->lines[bulb].light;
    } else if (title < shown->count) {
        w.text = shown->lines[title].title;
    } else if (detail < shown->count) {
        w.text = shown->lines[detail].detail;
        w.skip = shown->lines[detail].detail[0] == '\0';
    }
}
