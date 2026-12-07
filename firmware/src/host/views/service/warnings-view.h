// Draws the list of the warnings the logger holds since the start.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// The warnings since start, equal lines counted, in a list that scrolls. The layout comes from
/// warnings-view.yml.
class WarningsView : public View {
public:
    /// What the player can press.
    enum Action : uint8_t { BACK };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"back"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"back", "count", "source", "times", "text"};

    /// A warning: where it came from, what it says and how often it came.
    struct Warning {
        const char* source = "";   // such as "Config"
        const char* text = "";
        uint16_t count = 1;
    };

    void build(lv_obj_t* parent, const Warning* warnings, uint8_t count, Pressed pressed,
               void* context);

    /// Gets the objects of the last build, one for each widget of warnings-view.yml, those of an
    /// entry from the last entry.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    static constexpr size_t TIMES_CHARS = 12;   // "×65535" and its end
    static constexpr size_t COUNT_CHARS = 4;    // a count of warnings up to 255 and its end

    /// Counts the entries of the list warnings.
    uint16_t items(const char* list) override;

    /// Fills the header's count and the layout's entry for each warning.
    void adjust(SlideWidget& w, uint16_t item) override;

    Slide slide;
    const Warning* warnings = nullptr;   // read while build() builds
    uint8_t count = 0;
    char total[COUNT_CHARS] = {};
    char times[TIMES_CHARS] = {};
};
