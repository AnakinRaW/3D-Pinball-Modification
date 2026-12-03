#include "host/host-screens.h"
#include "host/file-system-access.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <Arduino.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>

constexpr char GAMES_DIRECTORY[] = "/games";   // file-system.md: a game's directory
constexpr char CHOICE_PLAQUE[] = "GAMES";      // the curtain's plaque before the game choice
constexpr char NEWER_FIRMWARE[] = "needs a newer firmware";
constexpr char GAME_FILE[] = "game.yml";
constexpr size_t DIRECTORY_LINE_MIN = 5;   // storage.md: "D 0 x", a listing's shortest directory

/// Copies @p from into @p to in capitals, cut to fit.
static void capitals(const char* from, char* to, size_t room) {
    size_t i = 0;
    for (; from[i] != '\0' && i + 1 < room; ++i) {
        to[i] = char(toupper(static_cast<unsigned char>(from[i])));
    }
    to[i] = '\0';
}

void HostScreens::begin() {
    lv_obj_t* layer = ScreenAccess::hostLayer(screen);
    ScreenAccess::showHost(screen, true);
    menu.build(layer, menuChosen, this);
    curtain.build(layer);
    stageMs = millis();
}

void HostScreens::update() {
    switch (current) {
    case Stage::WAITING:
        if (!host.ready()) {
            return;
        }
        if (card.failed().parts != 0) {
            logInfo("host", "no memory card, so the built-in game alone runs");
            fillCards();
            NoticeView::Notice n;
            n.tone = controls::Tone::WARNING;
            n.title = "NO MEMORY CARD";
            n.lines[0] = {controls::Light::WARNING, true, "Only the built-in game can run.",
                          "Insert the card and restart."};
            n.count = 1;
            notice.build(ScreenAccess::hostLayer(screen), n, noticePressed, this);
            lv_obj_move_foreground(curtain.root());
            current = Stage::NO_CARD;
            return;
        }
        directory = FileSystemAccess::openFull(files, GAMES_DIRECTORY);
        listed = 0;
        cardCount = 0;
        current = Stage::LISTING;
        directory.list(listed, listing, sizeof listing, request);
        return;
    case Stage::LISTING:
        list();
        return;
    case Stage::CLOSING:
    case Stage::RETURNING:
        if (millis() - stageMs >= CurtainView::CLOSE_MS + CURTAIN_HOLD_MS) {
            behindCurtain();
        }
        return;
    case Stage::LAUNCHING:
        if (millis() - stageMs >= LAUNCH_MS) {
            launchCard.close();
            lv_obj_t* layer = ScreenAccess::hostLayer(screen);
            status.build(layer, nullptr, nullptr);
            status.setFault(anyFailed());
            toast.build(layer, nullptr, nullptr);
            // A device that failed before the game started gets no toast, only the bulb.
            for (size_t d = 0; d < size_t(Device::COUNT); ++d) {
                failedBefore[d] = host.failedDevices().anyFailed(Device(d));
            }
            menu.raise();
            lv_obj_move_foreground(curtain.root());
            current = Stage::PLAYING;
        }
        return;
    case Stage::PLAYING: {
        followEdge();
        // A tap beside the open menu, on the game, closes it.
        TouchPoint at{};
        if (ScreenAccess::takeGesture(screen, at) == ScreenAccess::Gesture::TAP) {
            menu.close();
        }
        noteFaults();
        return;
    }
    default:
        return;
    }
}

void HostScreens::list() {
    if (request.status() == FileStatus::PENDING) {
        return;
    }
    const bool landed = request.status() == FileStatus::SUCCEEDED;
    const size_t bytes = landed ? request.bytes() : 0;
    // Each line is "D 0 <name>" for a directory and "F <size> <name>" for a file.
    size_t at = 0;
    uint32_t lines = 0;
    while (at < bytes) {
        const char* line = listing + at;
        const char* end = static_cast<const char*>(memchr(line, '\n', bytes - at));
        const size_t length = end != nullptr ? size_t(end - line) : bytes - at;
        at += length + 1;
        lines = lines + 1;
        // The shortest line of a directory is "D 0 x".
        if (length < DIRECTORY_LINE_MIN || line[0] != 'D') {
            continue;
        }
        const char* name = static_cast<const char*>(memchr(line + 2, ' ', length - 2));
        if (name == nullptr) {
            continue;
        }
        name = name + 1;
        const size_t nameLength = size_t(line + length - name);
        if (nameLength == 0 || nameLength >= ID_BYTES || cardCount + 1 >= MAX_GAMES) {
            DEBUG_LOG("HostScreens::list: a game of %u characters left out\n",
                      unsigned(nameLength));
            continue;
        }
        memcpy(ids[cardCount], name, nameLength);
        ids[cardCount][nameLength] = '\0';
        cardCount = uint8_t(cardCount + 1);
    }
    if (lines > 0) {
        listed += lines;
        directory.list(listed, listing, sizeof listing, request);
        return;
    }
    // The listing has passed its last entry, or the card holds no /games.
    fillCards();
    // A single game, the built-in one, starts at once.
    if (cardCount == 1) {
        starting = host.allGames()[0];
        closeCurtain(starting->title(), Stage::CLOSING);
        return;
    }
    showChoice();
}

void HostScreens::fillCards() {
    // The listing left the card's ids in ids[], which the firmware's games go ahead of.
    const uint8_t listedIds = card.failed().parts != 0 ? 0 : cardCount;
    uint8_t n = 0;
    for (size_t i = 0; i < host.allGameCount() && n < MAX_GAMES; ++i) {
        Game* g = host.allGames()[i];
        cards[n] = GamesView::Game{};
        cards[n].name = g->title();
        cardGame[n] = g;
        n = uint8_t(n + 1);
    }
    for (uint8_t i = 0; i < listedIds && n < MAX_GAMES; ++i) {
        bool carried = false;
        for (size_t k = 0; k < host.allGameCount(); ++k) {
            carried = carried || strcmp(host.allGames()[k]->id(), ids[i]) == 0;
        }
        if (carried) {
            continue;
        }
        // A game the firmware lacks waits for the loader of game.yml.
        capitals(ids[i], ids[i], ID_BYTES);
        cards[n] = GamesView::Game{};
        cards[n].name = ids[i];
        cards[n].broken = true;
        cards[n].errorAt = GAME_FILE;
        cards[n].error = NEWER_FIRMWARE;
        cardGame[n] = nullptr;
        n = uint8_t(n + 1);
    }
    cardCount = n;
}

void HostScreens::showChoice() {
    logInfo("host", "the game choice shows %u games", unsigned(cardCount));
    games.build(ScreenAccess::hostLayer(screen), cards, cardCount, 0, anyFailed(), gamesPressed,
                this);
    lv_obj_move_foreground(curtain.root());
    current = Stage::CHOICE;
}

void HostScreens::play(uint8_t index) {
    if (current != Stage::CHOICE && current != Stage::NO_CARD) {
        return;
    }
    if (index >= cardCount || cardGame[index] == nullptr) {
        DEBUG_LOG("HostScreens::play: card %u cannot start\n", unsigned(index));
        return;
    }
    starting = cardGame[index];
    closeCurtain(starting->title(), Stage::CLOSING);
}

void HostScreens::askToEnd() {
    if (current != Stage::PLAYING || host.game() == nullptr) {
        return;
    }
    menu.close();
    char score[View::SCORE_CHARS];
    View::score(uint32_t(host.game()->score(0)), score);
    snprintf(endTitle, sizeof endTitle, "END %s?", host.game()->title());
    snprintf(endLine, sizeof endLine, "Its score of #78ffe6 %s# is not saved.", score);
    NoticeView::Notice n;
    n.title = endTitle;
    n.lines[0] = {controls::Light::WORKS, false, endLine, ""};
    n.count = 1;
    n.primary = "END GAME";
    n.primaryPlaque = controls::Plaque::RED;
    n.secondary = "KEEP PLAYING";
    n.modal = true;
    n.width = NoticeView::DIALOG_PX;
    notice.build(ScreenAccess::hostLayer(screen), n, noticePressed, this);
    lv_obj_move_foreground(curtain.root());
    current = Stage::ENDING;
}

void HostScreens::answer(bool primary) {
    if (current == Stage::NO_CARD) {
        play(0);
        return;
    }
    if (current != Stage::ENDING) {
        return;
    }
    if (!primary) {
        notice.close();
        current = Stage::PLAYING;
        return;
    }
    closeCurtain(CHOICE_PLAQUE, Stage::RETURNING);
}

void HostScreens::closeCurtain(const char* where, Stage next) {
    curtain.close(where);
    lv_obj_move_foreground(curtain.root());
    stageMs = millis();
    current = next;
}

void HostScreens::behindCurtain() {
    lv_obj_t* layer = ScreenAccess::hostLayer(screen);
    games.close();
    notice.close();
    status.close();
    toast.close();
    menu.close();
    if (current == Stage::CLOSING) {
        launchCard.build(layer, starting->title(), 0);
        host.launch(*starting);
        current = Stage::LAUNCHING;
    } else {
        host.stop();
        games.build(layer, cards, cardCount, 0, anyFailed(), gamesPressed, this);
        current = Stage::CHOICE;
    }
    lv_obj_move_foreground(curtain.root());
    curtain.open();
    stageMs = millis();
}

void HostScreens::followEdge() {
    uint16_t x = 0;
    const ScreenAccess::Edge e = ScreenAccess::edge(screen, x);
    if (e == ScreenAccess::Edge::TOUCHED && lastEdge != ScreenAccess::Edge::TOUCHED) {
        menu.hint();
    } else if (e == ScreenAccess::Edge::SWIPING) {
        menu.follow(x);
    } else if (e == ScreenAccess::Edge::LET_GO) {
        menu.letGo(x);
    } else if (e == ScreenAccess::Edge::NONE && lastEdge == ScreenAccess::Edge::TOUCHED) {
        // A tap or a rest at the edge lets the hint stand and fade, and the game gets its touch.
        menu.releaseHint();
    }
    lastEdge = e == ScreenAccess::Edge::LET_GO ? ScreenAccess::Edge::NONE : e;
}

void HostScreens::noteFaults() {
    const FailedDevices& failed = host.failedDevices();
    for (size_t d = 0; d < size_t(Device::COUNT); ++d) {
        const bool now = failed.anyFailed(Device(d));
        if (now == failedBefore[d]) {
            continue;
        }
        failedBefore[d] = now;
        char name[ID_BYTES];
        capitals(deviceName(Device(d)), name, sizeof name);
        char title[LINE_BYTES];
        snprintf(title, sizeof title, now ? "%s FAILED" : "%s WORKS AGAIN", name);
        toast.show(now, title, "");
    }
    status.setFault(anyFailed());
}

bool HostScreens::anyFailed() const {
    for (size_t d = 0; d < size_t(Device::COUNT); ++d) {
        if (host.failedDevices().anyFailed(Device(d))) {
            return true;
        }
    }
    return false;
}

void HostScreens::gamesPressed(uint8_t action, int32_t value, void* context) {
    HostScreens* self = static_cast<HostScreens*>(context);
    if (action == GamesView::PLAY && value >= 0) {
        self->play(uint8_t(value));
    }
}

void HostScreens::noticePressed(uint8_t action, int32_t value, void* context) {
    (void)value;
    static_cast<HostScreens*>(context)->answer(action == NoticeView::PRIMARY);
}

void HostScreens::menuChosen(EdgeMenuView::Item item, void* context) {
    HostScreens* self = static_cast<HostScreens*>(context);
    if (item == EdgeMenuView::Item::END_GAME) {
        self->askToEnd();
    } else if (item == EdgeMenuView::Item::CLOSE) {
        self->menu.close();
    }
}
