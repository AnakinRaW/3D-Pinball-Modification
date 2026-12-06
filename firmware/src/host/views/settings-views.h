// Draws the pages behind the gear and the menu: Settings with its four tiles and the way to
// Service, Options with its switches, Sound and Lights with their levels, and Service with its
// steps for the operator, the ball sensors and their recording, and the touch calibration.
//
// Design: docs/firmware/host-screens.md, Settings, Sound and lights, and Status and service.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "view.h"

/// Settings: tiles for Sound, Lights, Status and Options, each with its current state, and the row
/// that leads to Service below them. The layout comes from settings-view.yml.
class SettingsView : public View {
public:
    /// What the player can press.
    enum Action : uint8_t { BACK, SOUND, LIGHTS, STATUS, SERVICE, OPTIONS };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"back",   "sound",   "lights",
                                              "status", "service", "options"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {
        "back",    "sound",      "lights",      "status",      "options",
        "service", "sound_line", "lights_line", "status_line", "options_line"};

    /// What the tiles show, each in one line.
    struct State {
        const char* sound = "";     // the volumes, each after its icon
        const char* lights = "";    // the brightnesses, each after its icon
        const char* status = "";    // the count of faults and warnings
        bool fault = false;         // a device is failed, so the Status tile glows red
        const char* options = "";   // what the options hold
    };

    void build(lv_obj_t* parent, const State& state, Pressed pressed, void* context);

    /// Gets the objects of the last build, one for each widget of settings-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Fills each tile's line, and the Status tile with the fault.
    void adjust(SlideWidget& w, uint16_t item) override;

    Slide slide;
    const State* shown = nullptr;   // read while build() builds
};

/// Options: a list of switches, one for each choice the host saves. The layout comes from
/// options-view.yml.
class OptionsView : public View {
public:
    /// What the player can press. ANIMATED and BOOT_FILM come with 1 for on and 0 for off.
    enum Action : uint8_t { BACK, ANIMATED, BOOT_FILM };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"back", "animated", "boot_film"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"back", "animated", "boot_film"};

    /// What the switches show.
    struct State {
        bool animated = true;   // the background turns
        bool bootFilm = true;   // the boot film plays at the next start
    };

    void build(lv_obj_t* parent, const State& state, Pressed pressed, void* context);

    /// Gets the objects of the last build, one for each widget of options-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Sets each switch as the state holds it.
    void adjust(SlideWidget& w, uint16_t item) override;

    Slide slide;
    State shown;   // read while build() builds
};

/// Sound or Lights: two levels under a header, each from 0 to 100 %. The layout comes from
/// levels-view.yml.
class LevelsView : public View {
public:
    /// What the player can press or move. FIRST and SECOND come with their level's value.
    enum Action : uint8_t { BACK, FIRST, SECOND };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"back", "first", "second"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"header", "back", "first", "second"};

    /// What the page shows.
    struct Levels {
        const char* title = "";   // "SOUND" or "LIGHTS"
        controls::Fill fill = controls::Fill::SOUND;
        const char* names[2] = {"", ""};   // such as "MUSIC" and "EFFECTS"
        int32_t values[2] = {0, 0};        // 0 to controls::SLIDER_MAX
    };

    void build(lv_obj_t* parent, const Levels& levels, Pressed pressed, void* context);

    /// Gets a level's value.
    ///
    /// @param which  0 for the first level, 1 for the second.
    int32_t level(uint8_t which) const;

    /// Gets the objects of the last build, one for each widget of levels-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    /// Fills the header and the two levels.
    void adjust(SlideWidget& w, uint16_t item) override;

    Slide slide;
    const Levels* shown = nullptr;   // read while build() builds
    lv_obj_t* levels[2] = {};
};

/// Service: the operator's steps, the adapter the lights run from, and the firmware and the config
/// below them. A change of the adapter asks first in a dialog that warns of an adapter too weak.
/// The layouts come from service-view.yml and adapter-dialog.yml.
class ServiceView : public View {
public:
    static constexpr uint8_t SMALL_ADAPTER_A = 3;   // lighting.md: the two adapter profiles
    static constexpr uint8_t LARGE_ADAPTER_A = 6;

    /// What the player can press. A press on the adapter's row opens the dialog, and ADAPTER
    /// comes with the adapter's new rating in amperes once the dialog confirmed it. ANSWER stays in
    /// the view: the dialog's buttons report it, with 1 for the change.
    enum Action : uint8_t { BACK, RECORD, CALIBRATE, ADAPTER, ANSWER };
    /// The names on_press takes for the actions, nullptr for an action no press reports.
    static constexpr const char* ACTIONS[] = {"back", "record", "calibrate", "adapter", nullptr};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"back",    "record",   "calibrate",
                                              "adapter", "firmware", "config"};
    /// The widgets the view needs in the layout file of the adapter's dialog.
    static constexpr const char* DIALOG_WIDGETS[] = {"backdrop", "dialog", "text", "left", "right"};

    /// What the page names.
    struct About {
        const char* firmware = "";            // the firmware's build, such as its commit
        const char* config = "";              // the config file and its state
        uint8_t adapterA = SMALL_ADAPTER_A;   // the adapter the config names, in amperes
    };

    void build(lv_obj_t* parent, const About& about, Pressed pressed, void* context);

    /// Gets the adapter's rating the page shows, in amperes.
    uint8_t adapter() const { return adapterA; }

    /// Gets the objects of the last build, one for each widget of service-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

    /// Gets the objects of the dialog that asks to change the adapter, one for each widget of
    /// adapter-dialog.yml.
    ///
    /// @note The objects stay valid while the dialog shows.
    const Slide& asked() const { return dialogSlide; }

    /// Opens the dialog on a press of the adapter's row and answers it, and reports every other
    /// press.
    void pressed(uint8_t action, int32_t value) override;

private:
    static constexpr size_t SHORT_CHARS = 24;       // a dialog's title or a button's text
    static constexpr size_t ABOUT_CHARS = 64;       // the line of the firmware or the config
    static constexpr size_t QUESTION_CHARS = 128;   // the dialog's question

    /// Fills the dialog that asks to change the adapter to the other rating.
    class Question final : public SlideContext {
    public:
        /// Writes the dialog's texts.
        ///
        /// @param toLarger  True asks to change to the larger adapter.
        explicit Question(bool toLarger);

        void adjust(SlideWidget& w, uint16_t item) override;

    private:
        bool larger = false;
        char title[SHORT_CHARS] = {};
        char text[QUESTION_CHARS] = {};
        char small[SHORT_CHARS] = {};   // the left button, at the smaller adapter
        char large[SHORT_CHARS] = {};   // the right button, at the larger adapter
    };

    /// Fills the lines of the firmware and the config.
    void adjust(SlideWidget& w, uint16_t item) override;

    /// Opens the dialog that asks to change the adapter to the other rating.
    void ask();

    /// Closes the dialog, and with @p change sets the other rating and reports it.
    void answer(bool change);

    /// Shows the adapter's rating in its row.
    void showAdapter();

    Slide slide;
    Slide dialogSlide;
    const char* firmware = "";   // read while build() builds
    const char* config = "";
    uint8_t adapterA = SMALL_ADAPTER_A;
    lv_obj_t* adapterRow = nullptr;
    lv_obj_t* dialog = nullptr;
};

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

/// The recording of one ball sensor in two stages: every sensor clear, then a ball on this one.
/// Each stage starts with Start, and the measurement then shows its progress. The layout comes from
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
    enum class Stage : uint8_t { CLEAR, MEASURING_CLEAR, BALL, MEASURING_BALL, DONE };

    /// Builds the page at the first stage, every sensor clear.
    ///
    /// @param name  The sensor's name, such as "Top lane 2". The view copies it.
    void build(lv_obj_t* parent, const char* name, Pressed pressed, void* context);

    /// Shows a stage of the recording.
    ///
    /// @param note  At DONE, a line below the result, such as the sensors that need recording
    ///              again, "" for none.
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

/// The touch calibration: a gold mark at one corner after the other, and Cancel. The layout comes
/// from calibrate-touch-view.yml.
class CalibrateTouchView : public View {
public:
    static constexpr uint8_t MARKS = 4;   // host-screens.md: one mark per corner
    /// How far a mark's center lies in from the two edges of its corner, in pixels
    static constexpr uint16_t MARK_INSET_PX = controls::MARK_INSET_PX;

    /// What the player can press.
    enum Action : uint8_t { CANCEL };
    /// The names on_press takes for the actions.
    static constexpr const char* ACTIONS[] = {"cancel"};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"mark", "pages", "cancel"};

    void build(lv_obj_t* parent, Pressed pressed, void* context);

    /// Moves the mark to the corner of @p mark: top left, top right, bottom right, bottom left.
    void setMark(uint8_t mark);

    /// Turns the mark green while the finger holds it long enough, gold otherwise.
    void setHeld(bool held);

    /// Gets the objects of the last build, one for each widget of calibrate-touch-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

private:
    Slide slide;
    lv_obj_t* cross = nullptr;
    lv_obj_t* pages = nullptr;
};
