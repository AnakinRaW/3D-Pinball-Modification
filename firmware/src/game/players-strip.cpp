#include "players-strip.h"
#include "logging/debug-log.h"
#include <stdio.h>
#include <string.h>

namespace {
constexpr char TURN_STATE[] = "turn";

/// Gets the place of a name in a list of names, or @p n where the list lacks it.
uint8_t placeOf(const char* name, const char* const* names, uint8_t n) {
    uint8_t p = 0;
    while (p < n && strcmp(names[p], name) != 0) {
        ++p;
    }
    return p;
}
}   // namespace

bool PlayersStrip::adjust(SlideWidget& w, const Game& game) const {
    const uint8_t players = game.players();
    const bool join = game.joinable() && players < Game::MAX_PLAYERS;
    if (w.is(players::STRIP)) {
        w.skip = players <= 1 && !join;
        return true;
    }
    if (w.is(players::JOIN)) {
        w.skip = !join;
        return true;
    }
    const uint8_t p = placeOf(w.name, players::SLOT, players::SLOTS);
    if (p < players::SLOTS) {
        w.skip = p >= players;
        return true;
    }
    return w.is(players::TURN_SLOT) || w.is(players::TURN_NUMBER) || w.is(players::TURN_SCORE) ||
           placeOf(w.name, players::NUMBER, players::SLOTS) < players::SLOTS ||
           placeOf(w.name, players::SCORE, players::SLOTS) < players::SLOTS;
}

bool PlayersStrip::inState(const SlideWidget& w, const char* state, const Game& game) const {
    if (strcmp(state, TURN_STATE) != 0) {
        return false;
    }
    if (w.is(players::TURN_SLOT) || w.is(players::TURN_NUMBER) || w.is(players::TURN_SCORE)) {
        return true;
    }
    const uint8_t turn = game.currentPlayer();
    return turn < players::SLOTS &&
           (w.is(players::SLOT[turn]) || w.is(players::NUMBER[turn]) || w.is(players::SCORE[turn]));
}

lv_subject_t* PlayersStrip::value(const char* name) {
    const uint8_t v = placeOf(name, VALUES, VALUE_COUNT);
    if (v >= VALUE_COUNT) {
        return nullptr;
    }
    if (subjects[v] == nullptr) {
        // LVGL makes the subject on first use, since it may not have started when the game is
        // made. The strip keeps it for good, and its text lies here.
        lv_subject_t* s = lv_subject_create(LV_SUBJECT_TYPE_STRING);
        if (s == nullptr) {
            DEBUG_LOG("PlayersStrip::value: LVGL's heap is full\n");
            return nullptr;
        }
        lv_subject_set_string_buffer_static(s, texts[v], nullptr, SCORE_TEXT_CHARS);
        subjects[v] = s;
        show(v);
    }
    return subjects[v];
}

bool PlayersStrip::follow(const Game& game) {
    const uint8_t players = game.players();
    const uint8_t turn = game.currentPlayer();
    const bool join = game.joinable() && players < Game::MAX_PLAYERS;
    const bool changed = players != count || turn != current || join != joinable;
    count = players;
    current = turn;
    joinable = join;
    bool scored = false;
    for (uint8_t p = 0; p < Game::MAX_PLAYERS; ++p) {
        const int64_t s = p < players ? game.score(p) : 0;
        if (s != scores[p]) {
            scores[p] = s;
            show(p);
            scored = scored || p == turn;
        }
    }
    if (changed || scored) {
        show(TURN_VALUE);
        show(TURN_SCORE_VALUE);
    }
    return changed;
}

void PlayersStrip::attach(const Slide& slide, Game& g) {
    game = &g;
    lv_obj_t* join = slide.object(players::JOIN);
    if (join != nullptr) {
        lv_obj_add_event_cb(join, pressed, LV_EVENT_CLICKED, this);
    }
}

void PlayersStrip::pressed(lv_event_t* e) {
    // Adding the player builds the slide anew, which deletes + PLAYER, so the player joins once
    // LVGL is done with the press.
    lv_async_call(join, lv_event_get_user_data(e));
}

void PlayersStrip::join(void* strip) {
    Game* g = static_cast<PlayersStrip*>(strip)->game;
    if (g != nullptr) {
        g->addPlayer();
    }
}

void PlayersStrip::show(uint8_t v) {
    if (v >= VALUE_COUNT || subjects[v] == nullptr) {
        return;
    }
    char text[SCORE_TEXT_CHARS];
    if (v == TURN_VALUE) {
        snprintf(text, sizeof text, "P%u", unsigned(current + 1));
    } else {
        writeShortScore(v == TURN_SCORE_VALUE ? scores[current % players::SLOTS] : scores[v], text);
    }
    lv_subject_set_string(subjects[v], text);
}
