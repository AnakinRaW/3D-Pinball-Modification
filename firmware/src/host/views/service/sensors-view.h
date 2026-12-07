// Draws the ball sensors, each with whether it is recorded.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// The ball sensors in a list that scrolls, each with whether it is recorded. A tap on a sensor
/// records it again. The layout comes from sensors-view.yml.
class SensorsView : public View {
public:
    /// What the player can press. SENSOR comes with the sensor's index.
    enum Action : uint8_t { BACK, SENSOR };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"back", "sensor"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"back", "sensor"};

    /// What a sensor's line says about its recording.
    enum class Recorded : uint8_t { YES, NO, AGAIN };

    /// A sensor's line.
    struct Sensor {
        const char* name = "";   // such as "Top lane 2"
        Recorded recorded = Recorded::YES;
    };

    void build(lv_obj_t* parent, const Sensor* sensors, uint8_t count, Pressed pressed,
               void* context);

    /// Gets the objects of the last build, one for each widget of sensors-view.yml, those
    /// of a row from the last sensor.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Counts the sensors of the list sensors.
    uint16_t items(const char* list) override;

    /// Fills the layout's row for each sensor.
    void adjust(SlideWidget& w, uint16_t item) override;

    Slide slide;
    const Sensor* sensors = nullptr;   // read while build() builds
    uint8_t count = 0;
};
