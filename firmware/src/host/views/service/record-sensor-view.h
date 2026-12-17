// Draws the recording of one ball sensor in its two stages.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// The recording of one ball sensor in two stages: every sensor clear, then a ball on this one.
/// Each stage starts with Start, and the measurement then shows its progress. A recording ends
/// recorded or not, each with a line that says why. The layout comes from
/// record-sensor-view.yml.
class RecordSensorView : public View {
public:
    /// What the player can press.
    enum Action : uint8_t { CANCEL, START, DONE };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"cancel", "start", "done"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"header", "text",  "note", "bar",
                                              "cancel", "start", "done"};

    /// Where the recording stands.
    enum class Stage : uint8_t { CLEAR, MEASURING_CLEAR, BALL, MEASURING_BALL, DONE, FAILED };

    /// Builds the page at the first stage, every sensor clear.
    ///
    /// @param name  The sensor's name, such as "Top lane 2". The view copies it.
    void build(lv_obj_t* parent, const char* name, Pressed pressed, void* context);

    /// Shows a stage of the recording.
    ///
    /// @param note  At DONE and FAILED, a line below the result, such as why the sensor is not
    ///              recorded, "" for none.
    void setStage(Stage stage, const char* note = "");

    /// Shows how far a measurement has come, 0 to controls::SLIDER_MAX.
    void setProgress(int32_t percent);

    /// Gets the objects of the last build, one for each widget of record-sensor-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Names the sensor in the header.
    void adjust(SlideWidget& w, uint16_t item) override;

    Slide slide;
    char name[24] = {};
    const char* title = "";   // the sensor's name in capitals, read while build() builds
    lv_obj_t* text = nullptr;
    lv_obj_t* note = nullptr;
    lv_obj_t* bar = nullptr;
    lv_obj_t* start = nullptr;
    lv_obj_t* cancel = nullptr;
    lv_obj_t* finish = nullptr;
};
