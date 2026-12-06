// The host's menu as C++ built it, kept beside the view that takes its layout from a file, so the
// Arcade compares the pixels. The class takes the types and the items of the view it stands for.
#pragma once
#include "host/views/edge-menu-view.h"

/// Builds an EdgeMenuView's drawer and hint from code and moves them, as the view did before its
/// layout file.
class ReferenceEdgeMenuView : public EdgeMenuView {
public:
    void build(lv_obj_t* parent, Chosen chosen, void* context);
    void show(const Status& status);
    void hint();
    void releaseHint();
    void follow(uint16_t x);
    bool letGo(uint16_t x);
    void close();
    void raise();
    bool isOpen() const { return open; }
    int32_t menuLeft() const;
    lv_opa_t hintOpacity() const;

    /// Gets the drawer, nullptr before build().
    lv_obj_t* drawerObject() const { return drawer; }

    /// Gets the tab of the hint, nullptr before build().
    lv_obj_t* tabObject() const { return tab; }

private:
    lv_obj_t* row(const char* symbol, uint32_t rgb, const char* name, Item item);
    void choose(lv_obj_t* control, Item item);
    void moveTo(int32_t x, bool snap);
    void fade(lv_anim_exec_xcb_t step, lv_opa_t to, uint32_t delayMs, uint32_t ms);
    void stopFades();

    static void clicked(lv_event_t* e);
    static void faded(lv_anim_t* a);
    static void dragged(lv_event_t* e);

    lv_obj_t* drawer = nullptr;
    lv_obj_t* tab = nullptr;
    lv_obj_t* soundRow = nullptr;
    lv_obj_t* lightsRow = nullptr;
    lv_obj_t* statusRow = nullptr;
    lv_obj_t* statusBulb = nullptr;
    lv_obj_t* muteSymbol = nullptr;
    Chosen chosen = nullptr;
    void* context = nullptr;
    bool open = false;
    int32_t pressX = 0;
    bool dragging = false;
};
