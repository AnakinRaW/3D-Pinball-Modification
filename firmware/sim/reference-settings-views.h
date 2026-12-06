// The settings pages, the service pages and the touch calibration as C++ built them, kept beside
// the views that take their layouts from files, so the Arcade compares the pixels. Each class
// takes the types and the actions of the view it stands for.
#pragma once
#include "host/views/settings-views.h"

/// Builds a SettingsView's page from code, as the view did before its layout file.
class ReferenceSettingsView : public SettingsView {
public:
    void build(lv_obj_t* parent, const State& state, Pressed pressed, void* context);
};

/// Builds an OptionsView's page from code, as the view did before its layout file.
class ReferenceOptionsView : public OptionsView {
public:
    void build(lv_obj_t* parent, const State& state, Pressed pressed, void* context);
};

/// Builds a LevelsView's page from code, as the view did before its layout file.
class ReferenceLevelsView : public LevelsView {
public:
    void build(lv_obj_t* parent, const Levels& levels, Pressed pressed, void* context);
    int32_t level(uint8_t which) const;

private:
    lv_obj_t* levels[2] = {};
};

/// Builds a ServiceView's page and its dialog from code, as the view did before its layout files.
class ReferenceServiceView : public ServiceView {
public:
    void build(lv_obj_t* parent, const About& about, Pressed pressed, void* context);
    uint8_t adapter() const { return adapterA; }

    /// Opens the dialog that asks to change the adapter, as a tap on its row does.
    void askAdapter() { ask(); }

private:
    void ask();
    void showAdapter();
    static void answered(lv_event_t* e);

    uint8_t adapterA = SMALL_ADAPTER_A;
    lv_obj_t* adapterRow = nullptr;
    lv_obj_t* dialog = nullptr;
};

/// Builds a SensorsView's page from code, as the view did before its layout file.
class ReferenceSensorsView : public SensorsView {
public:
    void build(lv_obj_t* parent, const Sensor* sensors, uint8_t count, Pressed pressed,
               void* context);
};

/// Builds a RecordSensorView's page from code, as the view did before its layout file.
class ReferenceRecordSensorView : public RecordSensorView {
public:
    void build(lv_obj_t* parent, const char* name, Pressed pressed, void* context);
    void setStage(Stage stage, const char* note = "");
    void setProgress(int32_t percent);

private:
    char name[24] = {};
    lv_obj_t* text = nullptr;
    lv_obj_t* note = nullptr;
    lv_obj_t* bar = nullptr;
    lv_obj_t* start = nullptr;
    lv_obj_t* cancel = nullptr;
    lv_obj_t* finish = nullptr;
};

/// Builds a CalibrateTouchView's page from code, as the view did before its layout file.
class ReferenceCalibrateTouchView : public CalibrateTouchView {
public:
    void build(lv_obj_t* parent, Pressed pressed, void* context);
    void setMark(uint8_t mark);
    void setHeld(bool held);

private:
    lv_obj_t* cross = nullptr;
    lv_obj_t* pages = nullptr;
};
