// The operator test's header brings the lamps ahead of the config, as FastLED needs.
#include "host/operator-test.h"
#include "host/stations/station.h"
#include "host/device-tiles.h"
#include "host/fault-causes.h"
#include <Arduino.h>
#include <stdio.h>

namespace {
constexpr uint8_t BACK = 0;   // the first action of every station leaves it
}   // namespace

Station::Station(OperatorTest& test, TestView& view, uint8_t tile)
    : Page(HostStage::TEST_STATION), test(test), view(view), tile_(tile) {}

void Station::open(lv_obj_t* layer) {
    view.build(layer, pressed, this);
    showState();
    start();
    refreshedMs = millis();
    refresh(refreshedMs);
}

void Station::update() {
    const uint32_t now = millis();
    if (now - refreshedMs < REFRESH_MS) {
        return;
    }
    refreshedMs = now;
    showState();
    refresh(now);
}

void Station::note(const char* text) {
    if (view.has("note")) {
        view.setText("note", text);
    }
}

void Station::showState() {
    const FailedDevices& failed = test.host().failedDevices();
    view.set("state", int32_t(deviceTiles::light(failed, tile_)));
    if (!deviceTiles::failed(failed, tile_)) {
        view.setText("fault", "");
        return;
    }
    const Device d = deviceTiles::firstFailed(failed, tile_);
    static_assert(FAULT_CAUSE_BYTES <= TestView::TEXT_CHARS, "a station's line holds a cause");
    char cause[FAULT_CAUSE_BYTES];
    faultCause(d, failed.code(d), cause);
    view.setText("fault", cause);
}

void Station::pressed(uint8_t action, int32_t value, void* context) {
    static_cast<Station*>(context)->take(action, value);
}

void Station::take(uint8_t action, int32_t value) {
    if (action == BACK) {
        test.back();
        return;
    }
    note("");
    press(action, value);
}
