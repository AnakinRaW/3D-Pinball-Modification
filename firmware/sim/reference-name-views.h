// The pages after a game as C++ built them, kept beside the views that take their layouts from
// files, so the Arcade compares the pixels. Each class takes the types and the actions of the view
// it stands for.
#pragma once
#include "host/views/name-views.h"

/// Builds a ChooseNameView's page from code, as the view did before its layout file.
class ReferenceChooseNameView : public ChooseNameView {
public:
    void build(lv_obj_t* parent, const NameFor& who, const char* const* names, uint8_t count,
               bool lit, Pressed pressed, void* context);
};

/// Builds a NameView's page from code, as the view did before its layout file.
class ReferenceNameView : public NameView {
public:
    void build(lv_obj_t* parent, const NameFor& who, Pressed pressed, void* context);
    void pressed(uint8_t action, int32_t value) override;

private:
    void showName();

    char letters[LETTERS_MAX + 1] = {};
    lv_obj_t* field = nullptr;
    lv_obj_t* cursor = nullptr;
    lv_obj_t* length = nullptr;
};

/// Builds a HighScoresView's page from code, as the view did before its layout file.
class ReferenceHighScoresView : public HighScoresView {
public:
    void build(lv_obj_t* parent, const char* game, const Entry* entries, uint8_t count,
               const char* others, uint8_t seconds, Pressed pressed, void* context);
    void setCountdown(uint8_t seconds);

private:
    lv_obj_t* again = nullptr;
};
