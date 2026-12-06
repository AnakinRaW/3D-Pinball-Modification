// Free play's slide as C++ built it, kept beside the game that takes its slide from a file, so the
// Arcade compares the pixels.
#pragma once
#include "game/free-play.h"

/// Builds a FreePlay's slide from code, as the game did before its slide file.
class ReferenceFreePlay : public FreePlay {
public:
    /// Builds the score in the middle of @p parent and the hint below it.
    void buildSlide(lv_obj_t* parent);
};
