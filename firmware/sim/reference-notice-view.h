// The notice's card as C++ built it, kept beside the view that takes its layout from
// notice-view.yml, so the Arcade compares the two pixel by pixel.
#pragma once
#include "host/views/notice-view.h"

/// Builds a NoticeView's card from code, as the view did before its layout file.
class ReferenceNoticeView : public View {
public:
    /// Builds the card into @p parent, as NoticeView::build() does.
    void build(lv_obj_t* parent, const NoticeView::Notice& notice, Pressed pressed, void* context);
};
