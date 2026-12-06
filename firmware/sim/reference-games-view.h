// The game choice as C++ built it, kept beside the view that takes its layout from files, so the
// Arcade compares the pixels. The class takes the types and the actions of the view it stands for.
#pragma once
#include "host/views/games-view.h"

/// Builds a GamesView's choice from code and turns its ring, as the view did before its layout
/// files.
class ReferenceGamesView : public GamesView {
public:
    void build(lv_obj_t* parent, const Game* games, uint8_t count, uint8_t shown, bool fault,
               bool muted, Pressed pressed, void* context);
    void setMuted(bool muted);
    void step(bool forward);
    void drag(int32_t dx);
    void letGo();
    int32_t offset() const;
    uint8_t shown() const { return index; }
    lv_obj_t* preview() const;

private:
    void place();
    lv_obj_t* card(const Game& g, int32_t x, bool middle);
    void slide(int32_t to, int8_t turn);
    void awaitPreview();
    void stopAwaiting();

    static void touched(lv_event_t* e);
    static void tapped(lv_event_t* e);
    static void turned(lv_anim_t* a);
    static void waited(lv_anim_t* a);

    const Game* games = nullptr;
    uint8_t count = 0;
    uint8_t index = 0;
    int8_t turning = 0;
    bool sliding = false;
    int32_t pressX = 0;
    bool dragged = false;
    bool previewed = false;
    lv_obj_t* middleCover = nullptr;
    lv_obj_t* ring = nullptr;
    lv_obj_t* pages = nullptr;
    lv_obj_t* muteSymbol = nullptr;
    lv_obj_t* play = nullptr;
};
