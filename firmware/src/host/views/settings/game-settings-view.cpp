#include "game-settings-view.h"
#include "host/views/view-files.h"
#include <stdio.h>
#include <string.h>

namespace {
namespace color = controls::color;
constexpr lv_opa_t TAB_OPACITY = 230;   // an unlit tab's coal, as game-settings-view.yml sets it
}   // namespace

void GameSettingsView::build(lv_obj_t* parent, const char* name, const Setting* list, uint8_t n,
                             const Stats& statistics, bool stats, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    const SlideLayout* layout = viewFiles().find("game-settings-view");
    if (layout == nullptr) {
        return;
    }
    title = name;
    settings = list;
    count = n < ROWS ? n : ROWS;
    shown = &statistics;
    for (uint8_t i = 0; i < ROWS; ++i) {
        rows[i] = nullptr;
        bulbs[i] = nullptr;
        changed[i] = i < count && list[i].changed;
    }
    buildLayout(slide, root, *layout, ACTIONS);
    shown = nullptr;
    statsOn = !stats;
    showStats(stats);
}

void GameSettingsView::show(uint8_t i, const char* value, bool away) {
    if (!isOpen() || i >= count || rows[i] == nullptr) {
        return;
    }
    controls::setDetail(rows[i], value, color::MUTED);
    changed[i] = away;
    if (bulbs[i] != nullptr) {
        lv_obj_set_hidden(bulbs[i], !away);
    }
    showDefaults();
}

void GameSettingsView::showDefaults() {
    lv_obj_t* defaults = slide.object("defaults");
    if (!isOpen() || defaults == nullptr) {
        return;
    }
    bool any = false;
    for (uint8_t i = 0; i < count; ++i) {
        any = any || changed[i];
    }
    lv_obj_set_hidden(defaults, statsOn || !any);
}

void GameSettingsView::showStats(bool stats) {
    lv_obj_t* list = slide.object("settings");
    lv_obj_t* values = slide.object("stats");
    lv_obj_t* reset = slide.object("reset");
    if (!isOpen() || list == nullptr || values == nullptr || reset == nullptr) {
        return;
    }
    statsOn = stats || count == 0;
    controls::showList(list, !statsOn);
    controls::showList(values, statsOn);
    lv_obj_set_hidden(reset, !statsOn);
    lightTab("face_settings", "text_settings", !statsOn);
    lightTab("face_stats", "text_stats", statsOn);
    showDefaults();
}

void GameSettingsView::lightTab(const char* face, const char* text, bool lit) {
    lv_obj_t* f = slide.object(face);
    lv_obj_t* t = slide.object(text);
    if (f == nullptr || t == nullptr) {
        return;
    }
    lv_obj_set_style_bg_color(f, lv_color_hex(lit ? color::GOLD : color::COAL), 0);
    lv_obj_set_style_bg_opa(f, lit ? lv_opa_t(LV_OPA_COVER) : TAB_OPACITY, 0);
    lv_obj_set_style_text_color(t, lv_color_hex(lit ? color::ON_GOLD : color::CREAM), 0);
}

void GameSettingsView::pressed(uint8_t action, int32_t value) {
    if (action == SETTINGS_TAB || action == STATS_TAB) {
        showStats(action == STATS_TAB);
    }
    report(action, value);
}

uint16_t GameSettingsView::items(const char* list) {
    if (strcmp(list, "settings") == 0) {
        return count;
    }
    if (shown == nullptr) {
        return 0;
    }
    if (strcmp(list, "entries") == 0) {
        return shown->entryCount < PLACES ? shown->entryCount : PLACES;
    }
    if (strcmp(list, "records") == 0) {
        return shown->recordCount < RECORDS ? shown->recordCount : RECORDS;
    }
    if (strcmp(list, "stats") == 0) {
        return shown->valueCount < STATS ? shown->valueCount : STATS;
    }
    return 0;
}

void GameSettingsView::adjust(SlideWidget& w, uint16_t item) {
    if (w.is("header")) {
        w.text = title;
    } else if (w.is("tab_settings") || w.is("tab_stats")) {
        // A game without settings shows STATS alone, without tabs.
        w.skip = count == 0;
    } else if (w.is("setting") && item < count) {
        w.text = settings[item].label;
        w.detail = settings[item].value;
        w.color = color::MUTED;
    } else if (w.is("changed") && item < count) {
        w.hidden = !settings[item].changed;
    } else if (w.is("empty")) {
        w.skip = shown == nullptr || shown->entryCount > 0;
    } else if (shown == nullptr) {
        return;
    } else if (w.is("place") && item < shown->entryCount) {
        snprintf(place, sizeof place, "%u", unsigned(item + 1));
        w.text = place;
    } else if (w.is("holder") && item < shown->entryCount) {
        w.text = shown->entries[item].name;
    } else if (w.is("score") && item < shown->entryCount) {
        View::entry(shown->entries[item].score, shown->times, digits);
        w.text = digits;
    } else if (w.is("record_title") && item < shown->recordCount) {
        w.text = shown->records[item].title;
    } else if (w.is("record_holder") && item < shown->recordCount) {
        w.text = shown->records[item].name;
    } else if (w.is("record_value") && item < shown->recordCount) {
        View::score(shown->records[item].value, digits);
        w.text = digits;
    } else if (w.is("stat") && item < shown->valueCount) {
        View::score(shown->values[item].value, digits);
        w.text = shown->values[item].title;
        w.detail = digits;
        w.color = color::CYAN;
    }
}

void GameSettingsView::itemBuilt(const char* list, uint16_t item) {
    if (strcmp(list, "settings") == 0 && item < count) {
        rows[item] = slide.object("setting");
        bulbs[item] = slide.object("changed");
    }
}
