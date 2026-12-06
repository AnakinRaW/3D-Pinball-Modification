// The stage at a game's start and end as C++ built it, kept beside the views that take their
// layouts from files, so the Arcade compares the pixels. Each class takes the types and the
// actions of the view it stands for.
#pragma once
#include "host/views/stage-views.h"

/// Builds a LaunchCardView's card from code, as the view did before its layout file.
class ReferenceLaunchCardView : public LaunchCardView {
public:
    void build(lv_obj_t* parent, const char* name, uint32_t highScore);
};

/// Builds a CurtainView's curtain from code and moves it, as the view did before its layout file.
class ReferenceCurtainView : public CurtainView {
public:
    static constexpr uint32_t CLOSE_MS = 250;   // the time the view took to close
    static constexpr uint32_t OPEN_MS = 300;    // the time the view took to open

    void build(lv_obj_t* parent);
    void close(const char* where, bool at = false);
    void open();
    bool isClosed() const { return closed; }

private:
    void move(bool closing, uint32_t ms);
    static void opened(lv_anim_t* a);

    lv_obj_t* left = nullptr;
    lv_obj_t* right = nullptr;
    lv_obj_t* plaque = nullptr;
    bool closed = false;
};

/// Builds a GameOverView's scores from code, as the view did before its layout file.
class ReferenceGameOverView : public GameOverView {
public:
    void build(lv_obj_t* parent, const Player* players, uint8_t count, Pressed pressed,
               void* context);
};
