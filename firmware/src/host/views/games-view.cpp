#include "games-view.h"
#include "host/views/host-layouts.h"
#include <string.h>

namespace {
constexpr int32_t HALF = 2;
// The ring holds five cards, the middle one and two on each side, so a drag by a whole card still
// brings a card in at the far side. It is as wide as they are, so LVGL redraws every card it moves.
constexpr int32_t RING_SIDE = 2;   // the cards on each side of the middle one
constexpr int32_t RING_CARDS = RING_SIDE * 2 + 1;
constexpr lv_opa_t NEIGHBOR_OPA = 140;       // a neighbor stands back behind the middle card
constexpr lv_opa_t BROKEN_COVER_OPA = 140;   // the storyboard's 0.55

void moveRing(void* ring, int32_t x) {
    lv_obj_set_x(static_cast<lv_obj_t*>(ring), x);
}
}   // namespace

void GamesView::build(lv_obj_t* parent, const Game* list, uint8_t n, uint8_t first, bool fault,
                      bool muted, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    games = list;
    count = n;
    failed = fault;
    index = first < n ? first : 0;
    turning = 0;
    sliding = false;
    dragged = false;
    middleCover = nullptr;
    ring = pages = muteSymbol = play = nullptr;
    const SlideLayout* layout = HostLayouts::find("games-view");
    if (layout == nullptr || HostLayouts::find("game-card") == nullptr) {
        return;
    }
    buildLayout(slide, root, *layout, ACTIONS);
    // The ring of cards lies under the header, so a neighbor slides in beneath it.
    ring = slide.object("ring");
    // The speaker stands beside the gear, so the sound mutes from the game choice at any time.
    muteSymbol = lv_obj_get_child(slide.object("mute"), 0);
    setMuted(muted);
    pages = slide.object("pages");
    play = slide.object("play");
    place();
}

void GamesView::pressed(uint8_t action, int32_t value) {
    report(action, action == PLAY ? int32_t(index) : value);
}

// The status bulb shows while a device is failed, and the pager has a bulb for each game.
void GamesView::adjust(SlideWidget& w, uint16_t) {
    if (w.is("status")) {
        w.skip = !failed;
    } else if (w.is("pages")) {
        w.pages = count;
        w.value = index;
    }
}

uint16_t GamesView::Cards::items(const char* list) {
    // A single game shows its card alone, more show two on each side of the middle one.
    if (strcmp(list, "cards") != 0) {
        return 0;
    }
    return view->count > 1 ? RING_CARDS : 1;
}

void GamesView::Cards::adjust(SlideWidget& w, uint16_t item) {
    turnTo(item);
    const bool broken = game->broken;
    if (w.is("card")) {
        w.tone = broken ? controls::Tone::FAULT : controls::Tone::NOTE;
    } else if (w.is("picture")) {
        w.skip = game->cover == nullptr;
    } else if (w.is("rays")) {
        w.skip = game->cover != nullptr;
    } else if (w.is("name")) {
        w.skip = broken;
        w.text = game->name;
    } else if (w.is("caption")) {
        w.skip = broken;
    } else if (w.is("score")) {
        w.skip = broken;
        View::score(game->highScore, digits);
        w.text = digits;
    } else if (w.is("broken_name")) {
        w.skip = !broken;
        w.text = game->name;
    } else if (w.is("error_bulb")) {
        w.skip = !broken;
    } else if (w.is("error_at")) {
        w.skip = !broken;
        w.text = game->errorAt;
    } else if (w.is("error")) {
        w.skip = !broken;
        w.text = game->error;
    }
}

void GamesView::Cards::turnTo(uint16_t item) {
    side = view->count > 1 ? int32_t(item) - RING_SIDE : 0;
    const int32_t n = view->count;
    game = &view->games[(int32_t(view->index) + side % n + n) % n];
}

void GamesView::Cards::itemBuilt(const char*, uint16_t item) {
    turnTo(item);
    lv_obj_t* c = view->cards.object("card");
    lv_obj_t* cover = view->cards.object("cover");
    // Every card takes the touch, so a finger on it drags the ring and a tap on a neighbor turns
    // the ring.
    lv_obj_set_clickable(c, true);
    lv_obj_add_event_cb(c, touched, LV_EVENT_ALL, view);
    if (side != 0) {
        lv_obj_set_style_opa(c, NEIGHBOR_OPA, 0);
        lv_obj_add_event_cb(c, tapped, LV_EVENT_CLICKED, view);
    } else {
        view->middleCover = cover;
    }
    if (game->broken) {
        lv_obj_set_style_opa(cover, BROKEN_COVER_OPA, 0);
    }
}

lv_obj_t* GamesView::Cards::picture(lv_obj_t* parent, const char*) {
    lv_obj_t* p = lv_image_create(parent);
    lv_image_set_src(p, game->cover);
    return p;
}

void GamesView::place() {
    if (ring == nullptr) {
        return;
    }
    // Cleaning the ring deletes the cover, with the wait and any video in it.
    lv_obj_clean(ring);
    cards.forget();
    middleCover = nullptr;
    previewed = false;
    const SlideLayout* layout = HostLayouts::find("game-card");
    if (layout != nullptr) {
        cards.build(ring, *layout, fill);
    }
    measure();
    lv_obj_set_x(ring, restX);
    lv_obj_set_state(play, LV_STATE_DISABLED, games[index].broken);
    controls::setPage(pages, index);
    awaitPreview();
}

void GamesView::measure() {
    lv_obj_update_layout(ring);
    lv_obj_t* first = lv_obj_get_child(ring, 0);
    const int32_t width = first != nullptr ? lv_obj_get_width(first) : 0;
    cardStep = width + lv_obj_get_style_pad_column(ring, LV_PART_MAIN);
    const int32_t sides = int32_t(lv_obj_get_child_count(ring)) / HALF;
    restX = (lv_obj_get_width(lv_obj_get_parent(ring)) - width) / HALF - sides * cardStep;
}

lv_obj_t* GamesView::preview() const {
    if (!ready() || sliding || offset() != 0) {
        return nullptr;
    }
    return middleCover;
}

void GamesView::awaitPreview() {
    if (middleCover == nullptr || previewed || games[index].broken) {
        return;
    }
    // An animation of the cover without a value to set waits for its end, and LVGL deletes it
    // with the cover.
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, middleCover);
    lv_anim_set_duration(&a, PREVIEW_MS);
    lv_anim_set_completed_cb(&a, waited);
    lv_anim_set_user_data(&a, this);
    lv_anim_start(&a);
}

void GamesView::stopAwaiting() {
    if (middleCover != nullptr) {
        lv_anim_delete(middleCover, nullptr);
    }
}

void GamesView::waited(lv_anim_t* a) {
    auto* v = static_cast<GamesView*>(lv_anim_get_user_data(a));
    if (v->previewed || v->preview() == nullptr) {
        return;
    }
    v->previewed = true;
    v->report(PREVIEW, v->index);
}

void GamesView::setMuted(bool muted) {
    if (ready() && muteSymbol != nullptr) {
        lv_label_set_text(muteSymbol, muted ? controls::ICON_MUTED : LV_SYMBOL_VOLUME_MAX);
    }
}

void GamesView::step(bool forward) {
    if (!ready() || count < 2 || sliding) {
        return;
    }
    slideTo(forward ? -cardStep : cardStep, forward ? 1 : -1);
}

void GamesView::drag(int32_t dx) {
    if (!ready() || count < 2 || sliding) {
        return;
    }
    stopAwaiting();
    const int32_t x = dx < -cardStep ? -cardStep : dx > cardStep ? cardStep : dx;
    lv_obj_set_x(ring, restX + x);
}

int32_t GamesView::offset() const {
    return ready() ? lv_obj_get_style_x(ring, LV_PART_MAIN) - restX : 0;
}

void GamesView::letGo() {
    if (!ready() || count < 2 || sliding) {
        return;
    }
    const int32_t x = offset();
    if (x <= -SNAP_PX) {
        slideTo(-cardStep, 1);
    } else if (x >= SNAP_PX) {
        slideTo(cardStep, -1);
    } else {
        slideTo(0, 0);
    }
}

void GamesView::slideTo(int32_t to, int8_t turn) {
    stopAwaiting();
    sliding = true;
    turning = turn;
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, ring);
    lv_anim_set_exec_cb(&a, moveRing);
    lv_anim_set_values(&a, lv_obj_get_style_x(ring, LV_PART_MAIN), restX + to);
    lv_anim_set_duration(&a, SLIDE_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&a, turned);
    lv_anim_set_user_data(&a, this);
    lv_anim_start(&a);
}

// Once the ring has slid, the card it brought takes the middle and the ring stands again.
void GamesView::turned(lv_anim_t* a) {
    auto* v = static_cast<GamesView*>(lv_anim_get_user_data(a));
    v->sliding = false;
    if (v->turning == 0) {
        // The card slid back, so it waits for its preview again unless it has asked already.
        v->awaitPreview();
        return;
    }
    v->index = uint8_t((v->index + v->count + v->turning) % v->count);
    v->turning = 0;
    v->place();
    v->report(SHOWN, v->index);
}

// A finger on a card drags the ring once it moved DRAG_SLOP_PX, and lets it go when it lifts. A
// finger that dragged makes no tap.
void GamesView::touched(lv_event_t* e) {
    auto* v = static_cast<GamesView*>(lv_event_get_user_data(e));
    lv_point_t at;
    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
        lv_indev_get_point(lv_indev_active(), &at);
        v->pressX = at.x;
        v->dragged = false;
        break;
    case LV_EVENT_PRESSING:
        lv_indev_get_point(lv_indev_active(), &at);
        if (at.x - v->pressX >= DRAG_SLOP_PX || v->pressX - at.x >= DRAG_SLOP_PX) {
            v->dragged = true;
        }
        if (v->dragged) {
            v->drag(at.x - v->pressX);
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (v->dragged) {
            v->letGo();
        }
        break;
    default:
        break;
    }
}

// A tap on a neighbor turns the ring toward it.
void GamesView::tapped(lv_event_t* e) {
    auto* v = static_cast<GamesView*>(lv_event_get_user_data(e));
    if (v->dragged) {
        return;
    }
    lv_obj_t* c = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
    // The middle card stands at the middle of the ring.
    v->step(int32_t(lv_obj_get_index(c)) > int32_t(lv_obj_get_child_count(v->ring)) / HALF);
}
