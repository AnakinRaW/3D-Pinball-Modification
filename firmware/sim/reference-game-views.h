// What the host shows over a running game as C++ built it, kept beside the views that take their
// layouts from files, so the Arcade compares the pixels. Each class takes the types and the actions
// of the view it stands for.
#pragma once
#include "host/views/game-views.h"

/// Builds a StatusView's overlay from code, as the view did before its layout file.
class ReferenceStatusView : public StatusView {
public:
    void build(lv_obj_t* parent, Pressed pressed, void* context);
    void setFault(bool fault);
    void setWriting(bool writing);

private:
    lv_obj_t* status = nullptr;
    lv_obj_t* card = nullptr;
};

/// Builds a ToastView's toast from code, as the view did before its layout file.
class ReferenceToastView : public ToastView {
public:
    void build(lv_obj_t* parent, Pressed pressed, void* context);
    void show(bool failed, const char* title, const char* detail, bool at = false);
    bool isShowing() const;

private:
    lv_obj_t* toast = nullptr;
};
