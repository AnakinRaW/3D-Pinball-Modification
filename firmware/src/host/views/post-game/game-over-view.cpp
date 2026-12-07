#include "game-over-view.h"
#include "host/views/view-files.h"
#include <string.h>

void GameOverView::build(lv_obj_t* parent, const Player* list, uint8_t n, Pressed pressed,
                         void* context) {
    lv_obj_t* root = create(parent, true, pressed, context);
    bind(root, GO_ON);
    const SlideLayout* layout = viewFiles().find("game-over-view");
    if (layout == nullptr) {
        return;
    }
    players = list;
    count = n < PLAYERS_MAX ? n : PLAYERS_MAX;
    best = false;
    for (uint8_t i = 0; i < count; ++i) {
        best = best || players[i].place == 1;
    }
    // Several players stand by their scores, the winner first.
    for (uint8_t i = 0; i < count; ++i) {
        order[i] = i;
    }
    for (uint8_t i = 1; i < count; ++i) {
        for (uint8_t k = i; k > 0 && players[order[k]].score > players[order[k - 1]].score; --k) {
            const uint8_t t = order[k];
            order[k] = order[k - 1];
            order[k - 1] = t;
        }
    }
    slide.build(root, *layout, *this);
}

uint16_t GameOverView::items(const char* list) {
    // A single player gets no line, since the score stands large.
    return strcmp(list, "players") == 0 && count > 1 ? count : 0;
}

void GameOverView::adjust(SlideWidget& w, uint16_t item) {
    // A single player sees the score large, marked where it made the game's list below the best
    // score, which the banner already names.
    const bool single = count == 1;
    if (w.is("banner")) {
        w.skip = !best;
    } else if (w.is("single") || w.is("footer_one")) {
        w.skip = !single;
    } else if (w.is("single_score")) {
        score(single ? players[0].score : 0, digits);
        w.text = digits;
    } else if (w.is("single_top")) {
        w.skip = !single || players[0].place <= 1;
    } else if (w.is("footer_all")) {
        w.skip = single;
    } else if (item < count) {
        adjustLine(w, item);
    }
}

// The winner's line is lit and names no rank.
void GameOverView::adjustLine(SlideWidget& w, uint16_t item) {
    const Player& p = players[order[item]];
    const bool first = item == 0;
    if (w.is("line")) {
        w.lit = first;
    } else if (w.is("winner")) {
        w.skip = !first;
    } else if (w.is("rank")) {
        w.skip = first;
        number[0] = char('1' + item);
        w.text = number;
    } else if (w.is("player")) {
        name[0] = 'P';
        name[1] = char('1' + order[item]);
        w.text = name;
        w.color = first ? controls::color::CREAM : controls::color::GOLD;
    } else if (w.is("score")) {
        score(p.score, digits);
        w.text = digits;
    } else if (w.is("top")) {
        // The tag names no place in the list, which would stand beside the place in this game.
        w.skip = p.place == 0;
    }
}
