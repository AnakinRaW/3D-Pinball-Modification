#include "game-over-view.h"
#include "host/views/view-files.h"
#include <stdio.h>
#include <string.h>

namespace {
constexpr size_t AGAIN_CHARS = 32;
}   // namespace

void GameOverView::build(lv_obj_t* parent, const Result& r, Pressed pressed, void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    bind(root, GO_ON);
    again = nullptr;
    const SlideLayout* layout = viewFiles().find("game-over-view");
    if (layout == nullptr) {
        return;
    }
    players = r.players;
    count = r.count < PLAYERS_MAX ? r.count : PLAYERS_MAX;
    times = r.times;
    kept = r.kept;
    list = r.list;
    best = false;
    for (uint8_t i = 0; i < count; ++i) {
        best = best || players[i].place == 1;
    }
    // Several players stand by their results, the winner first.
    for (uint8_t i = 0; i < count; ++i) {
        order[i] = i;
    }
    for (uint8_t i = 1; i < count; ++i) {
        for (uint8_t k = i; k > 0 && before(order[k], order[k - 1]); --k) {
            const uint8_t t = order[k];
            order[k] = order[k - 1];
            order[k - 1] = t;
        }
    }
    buildLayout(slide, root, *layout, ACTIONS);
    again = slide.object("again");
    setCountdown(r.seconds);
    players = nullptr;
}

void GameOverView::setCountdown(uint8_t seconds) {
    if (isOpen() && again != nullptr) {
        char text[AGAIN_CHARS];
        snprintf(text, sizeof(text), "PLAY AGAIN  #%06lx %u#",
                 static_cast<unsigned long>(controls::color::SHADOW), unsigned(seconds));
        lv_label_set_text(controls::buttonLabel(again), text);
    }
}

bool GameOverView::before(uint8_t a, uint8_t b) const {
    const Player& pa = players[a];
    const Player& pb = players[b];
    // A time beats no time, and the shorter time the longer. Without times the higher score wins.
    if (times && (pa.timeMs != NO_TIME || pb.timeMs != NO_TIME)) {
        return pa.timeMs < pb.timeMs;
    }
    return pa.score > pb.score;
}

void GameOverView::writeResult(const Player& p) {
    if (times && p.timeMs != NO_TIME) {
        entry(p.timeMs, true, digits);
    } else {
        score(p.score, digits);
    }
}

uint16_t GameOverView::items(const char* listName) {
    // A single player gets no line, since the result stands large.
    return strcmp(listName, "players") == 0 && count > 1 ? count : 0;
}

void GameOverView::adjust(SlideWidget& w, uint16_t item) {
    // A single player sees the result large, marked where it made the game's list below the best,
    // which the banner already names.
    const bool single = count == 1;
    if (w.is("banner")) {
        w.skip = !best;
        w.text = times ? "NEW BEST TIME" : "NEW HIGH SCORE";
    } else if (w.is("list")) {
        // The list's name stands where no banner does.
        w.skip = best || list[0] == '\0';
        w.text = list;
    } else if (w.is("single")) {
        w.skip = !single;
    } else if (w.is("single_caption")) {
        const bool timed = single && players[0].timeMs != NO_TIME;
        w.text = !times ? "YOUR SCORE" : timed ? "YOUR TIME" : "NO TIME";
    } else if (w.is("single_score")) {
        if (single) {
            writeResult(players[0]);
        } else {
            digits[0] = '\0';
        }
        w.text = digits;
    } else if (w.is("single_top")) {
        w.skip = !single || players[0].place <= 1;
    } else if (w.is("footer_one")) {
        w.skip = !single || !kept;
    } else if (w.is("footer_all")) {
        w.skip = single || !kept;
    } else if (w.is("games") || w.is("again")) {
        w.skip = kept;
    } else if (item < count) {
        adjustLine(w, item);
    }
}

// The winner's line is lit and names no rank.
void GameOverView::adjustLine(SlideWidget& w, uint16_t item) {
    const Player& p = players[order[item]];
    const bool first = item == 0;
    const bool untimed = times && p.timeMs == NO_TIME;
    if (w.is("line")) {
        w.lit = first && !untimed;
    } else if (w.is("winner")) {
        w.skip = !first || untimed;
    } else if (w.is("rank")) {
        w.skip = first && !untimed;
        number[0] = char('1' + item);
        w.text = number;
    } else if (w.is("player")) {
        name[0] = 'P';
        name[1] = char('1' + order[item]);
        w.text = name;
        w.color = first && !untimed ? controls::color::CREAM : controls::color::GOLD;
    } else if (w.is("score")) {
        writeResult(p);
        w.text = digits;
        w.color = untimed ? controls::color::MUTED : controls::color::CYAN;
    } else if (w.is("top")) {
        // The tag names no place in the list, which would stand beside the place in this game.
        w.skip = p.place == 0;
    } else if (w.is("no_time")) {
        w.skip = !untimed;
    }
}
