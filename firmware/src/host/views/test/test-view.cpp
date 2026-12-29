#include "test-view.h"
#include "components/slide-reader.h"
#include "host/views/view-files.h"
#include "logging/debug-log.h"
#include <Arduino.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {
/// The room for the values of the test view built last. The test shows one page at a time. Each
/// subject is set up anew at the build of the view that takes the room.
DMAMEM lv_subject_t* subjects[TestView::VALUES_MAX];   // in LVGL's heap
DMAMEM char texts[TestView::TEXTS_MAX][TestView::TEXT_CHARS];

const TestView* holder = nullptr;   // the view whose values the room holds
uint8_t held = 0;                   // how many subjects the holder set up
constexpr int BASE_TEN = 10;
constexpr size_t ITEM_DIGITS = 6;   // a dot and an item up to 65535
}   // namespace

TestView::TestView(const char* layout, const Value* values, uint8_t count,
                   const char* const* actions, uint8_t actionCount)
    : file(layout), values(values), count(count), actions(actions), actionCount(actionCount) {}

bool TestView::holdsValues() const {
    return holder == this;
}

void TestView::start() {
    // The objects that followed the last holder's values went with its page, so the subjects hold
    // no observer that would outlive them.
    for (uint8_t i = 0; i < held; ++i) {
        lv_subject_delete(subjects[i]);
        subjects[i] = nullptr;
    }
    held = 0;
    holder = this;
    uint8_t text = 0;
    const uint8_t n = count < VALUES_MAX ? count : VALUES_MAX;
    for (uint8_t i = 0; i < n; ++i) {
        const bool isText = values[i].kind == Kind::TEXT;
        if (isText && text == TEXTS_MAX) {
            break;
        }
        lv_subject_t* s = lv_subject_create(isText ? LV_SUBJECT_TYPE_STRING : LV_SUBJECT_TYPE_INT);
        if (s == nullptr) {
            break;
        }
        if (isText) {
            texts[text][0] = '\0';
            lv_subject_set_string_buffer_static(s, texts[text], nullptr, TEXT_CHARS);
            text = uint8_t(text + 1);
        }
        subjects[i] = s;
        held = uint8_t(i + 1);
    }
    if (held < count) {
        DEBUG_LOG("TestView: %s holds more values than the room, %u of %u set up\n", file,
                  unsigned(held), unsigned(count));
    }
}

void TestView::build(lv_obj_t* parent, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    start();
    built_ = viewFiles().find(file);
    if (built_ == nullptr) {
        DEBUG_LOG("TestView: no layout %s\n", file);
        return;
    }
    keep(slide);
    Presses::build(slide, root, *built_, *this, *this, actions, actionCount);
    // A widget outside a list that is named after a number follows it.
    for (uint16_t w = 0; w < built_->size(); ++w) {
        const SlideWidget& widget = (*built_)[w];
        if (widget.name[0] == '\0' || widget.repeat[0] != '\0') {
            continue;
        }
        const uint8_t place = find(widget.name);
        lv_obj_t* o = slide.object(w);
        if (place < count && o != nullptr && values[place].kind == Kind::NUMBER) {
            follow(o, widget.kind, place);
        }
    }
}

void TestView::itemBuilt(const char*, uint16_t item) {
    if (built_ == nullptr) {
        return;
    }
    // A value named "bulb.3" belongs to the widget "bulb" of item 3.
    for (uint8_t i = 0; i < count && i < held; ++i) {
        const char* dot = strchr(values[i].name, '.');
        if (dot == nullptr || values[i].kind != Kind::NUMBER ||
            strtol(dot + 1, nullptr, BASE_TEN) != long(item)) {
            continue;
        }
        char name[TEXT_CHARS];
        const size_t n = size_t(dot - values[i].name);
        if (n >= sizeof name) {
            continue;
        }
        memcpy(name, values[i].name, n);
        name[n] = '\0';
        const SlideWidget* widget = built_->named(name);
        lv_obj_t* o = slide.object(name);
        if (widget != nullptr && o != nullptr) {
            follow(o, widget->kind, i);
        }
    }
}

void TestView::adjust(SlideWidget& w, uint16_t item) {
    if (w.text == nullptr) {
        return;
    }
    size_t at = 0;
    bool named = false;
    const char* rest = w.text;
    const auto add = [&](const char* text, size_t n) {
        if (at + n < sizeof itemText) {
            memcpy(itemText + at, text, n);
        }
        at += n;
    };
    for (const char* open = strchr(rest, '{'); open != nullptr; open = strchr(rest, '{')) {
        const char* close = strchr(open, '}');
        if (close == nullptr) {
            break;
        }
        char name[TEXT_CHARS];
        char itemName[TEXT_CHARS + ITEM_DIGITS];
        snprintf(name, sizeof name, "%.*s", static_cast<int>(close - open - 1), open + 1);
        snprintf(itemName, sizeof itemName, "%s.%u", name, unsigned(item));
        const bool ofItem = find(name) >= count && find(itemName) < count;
        add(rest, size_t(open + 1 - rest));
        add(ofItem ? itemName : open + 1, ofItem ? strlen(itemName) : size_t(close - open - 1));
        add(close, 1);
        named = named || ofItem;
        rest = close + 1;
    }
    if (!named) {
        return;
    }
    add(rest, strlen(rest));
    if (at >= sizeof itemText) {
        DEBUG_LOG("TestView: the text %s is too long for its item's values\n", w.text);
        return;
    }
    itemText[at] = '\0';
    // The slide builds the widget right after this call, so one buffer serves every label.
    w.text = itemText;
}

uint8_t TestView::find(const char* name) const {
    for (uint8_t i = 0; i < count; ++i) {
        if (strcmp(values[i].name, name) == 0) {
            return i;
        }
    }
    return count;
}

lv_subject_t* TestView::value(const char* name) {
    const uint8_t i = find(name);
    return holdsValues() && i < held ? subjects[i] : nullptr;
}

void TestView::follow(lv_obj_t* o, WidgetKind kind, uint8_t place) {
    lv_subject_add_observer_obj(subjects[place], changed, o,
                                reinterpret_cast<void*>(uintptr_t(kind)));
}

void TestView::changed(lv_observer_t* observer, lv_subject_t* subject) {
    const auto kind = WidgetKind(reinterpret_cast<uintptr_t>(lv_observer_get_user_data(observer)));
    show(lv_observer_get_target_obj(observer), kind, lv_subject_get_int(subject));
}

void TestView::show(lv_obj_t* o, WidgetKind kind, int32_t number) {
    switch (kind) {
    case WidgetKind::BULB:
        controls::setLight(o, controls::Light(number));
        return;
    case WidgetKind::PROGRESS:
        lv_bar_set_value(o, number, LV_ANIM_OFF);
        return;
    case WidgetKind::COMPASS:
        controls::setCompass(o, number);
        return;
    default:
        lv_obj_set_hidden(o, number == 0);
        return;
    }
}

void TestView::set(const char* name, int32_t number) {
    const uint8_t i = find(name);
    if (!holdsValues() || i >= held || values[i].kind != Kind::NUMBER) {
        DEBUG_LOG("TestView::set: %s refused in %s\n", name, file);
        return;
    }
    if (lv_subject_get_int(subjects[i]) != number) {
        lv_subject_set_int(subjects[i], number);
    }
}

void TestView::setText(const char* name, const char* text) {
    const uint8_t i = find(name);
    if (!holdsValues() || i >= held || values[i].kind != Kind::TEXT) {
        DEBUG_LOG("TestView::setText: %s refused in %s\n", name, file);
        return;
    }
    char cut[TEXT_CHARS];
    snprintf(cut, sizeof cut, "%s", text);
    if (strcmp(lv_subject_get_string(subjects[i]), cut) != 0) {
        lv_subject_set_string(subjects[i], cut);
    }
}

int32_t TestView::number(const char* name) const {
    const uint8_t i = find(name);
    if (!holdsValues() || i >= held || values[i].kind != Kind::NUMBER) {
        return 0;
    }
    return lv_subject_get_int(subjects[i]);
}

const char* TestView::text(const char* name) const {
    const uint8_t i = find(name);
    if (!holdsValues() || i >= held || values[i].kind != Kind::TEXT) {
        return "";
    }
    return lv_subject_get_string(subjects[i]);
}

size_t TestView::line(char* out, size_t room) const {
    if (room == 0) {
        return 0;
    }
    int n = snprintf(out, room, "%s%s", LINE_START, file);
    size_t at = n > 0 ? size_t(n) : room;
    for (uint8_t i = 0; i < count && at < room; ++i) {
        if (values[i].kind == Kind::NUMBER) {
            n = snprintf(out + at, room - at, "%c%s=%ld", SEPARATOR, values[i].name,
                         static_cast<long>(number(values[i].name)));
            at = n > 0 ? at + size_t(n) : room;
            continue;
        }
        n = snprintf(out + at, room - at, "%c%s=", SEPARATOR, values[i].name);
        at = n > 0 ? at + size_t(n) : room;
        // A separator or a line break inside a text would split the line, so each becomes a space.
        for (const char* c = text(values[i].name); *c != '\0' && at < room; ++c) {
            out[at++] = *c == SEPARATOR || *c == '\n' || *c == '\r' ? ' ' : *c;
        }
    }
    if (at >= room) {
        out[0] = '\0';
        return 0;
    }
    out[at] = '\0';
    return at;
}

uint8_t TestView::actionOf(const char* name) const {
    const uint8_t action = SlideReader::actionOf(actions, actionCount, name);
    if (action < actionCount) {
        return action;
    }
    const uint8_t computer = SlideReader::actionOf(remote, remoteCount, name);
    return computer < remoteCount ? uint8_t(actionCount + computer) : actionsHeld();
}
