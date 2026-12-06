// The warning lights and the warnings as C++ built them, kept beside the views that take their
// layouts from warning-lights-view.yml and warnings-view.yml, so the Arcade compares the pixels.
#pragma once
#include "host/views/machine-views.h"

/// Builds a WarningLightsView's page from code, as the view did before its layout file.
class ReferenceWarningLightsView : public View {
public:
    /// Builds the page into @p parent, as WarningLightsView::build() does.
    void build(lv_obj_t* parent, const WarningLightsView::Tile* tiles, uint8_t count,
               uint8_t warnings, Pressed pressed, void* context);
};

/// Builds a WarningsView's page from code, as the view did before its layout file.
class ReferenceWarningsView : public View {
public:
    /// Builds the page into @p parent, as WarningsView::build() does.
    void build(lv_obj_t* parent, const WarningsView::Warning* warnings, uint8_t count,
               Pressed pressed, void* context);
};
