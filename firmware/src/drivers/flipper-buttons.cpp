#include "flipper-buttons.h"
#include "core/clock.h"
#include "logging/logger.h"

#if !defined(BOUNCE_LOCK_OUT)
#error "the flipper buttons need Bounce2 built with BOUNCE_LOCK_OUT, which platformio.ini defines"
#endif

constexpr uint8_t PRESSED = 1;    // the payload of a press
constexpr uint8_t RELEASED = 0;   // the payload of a release
constexpr uint8_t CHIP = 1;       // the port expander's chip that reads E-9 and E-10
// The debouncers report a change at most one tick after it happened, and a state that has
// settled at most one tick after QUIET_MS.
constexpr uint32_t CHECK_US = DriverTick::PERIOD_US;
constexpr uint16_t BOTH_PINS = uint16_t(uint32_t(FlipperButtons::PINS[FlipperButtons::LEFT]) |
                                        FlipperButtons::PINS[FlipperButtons::RIGHT]);

bool FlipperButtons::Button::readCurrentState() {
    // A button closes its pin to ground, and the port expander's pull-up holds it high while the
    // button is released.
    return (uint32_t(expander.levels()) & pin) != 0;
}

bool FlipperButtons::begin() {
    if (begun) {
        return begunOk;
    }
    begun = true;
    if (!queue.attach(storage, QUEUE_DEPTH, out)) {
        logWarning("flippers", "the event queue takes no further queue");
        return false;
    }
    if (!ticker.attach([this] { check(); }, CHECK_US)) {
        logWarning("flippers", "the driver tick has no free slot");
        return false;
    }
    // The driver reads the buttons through the port expander's levels, so the pins' changes need
    // no listener. Attaching them keeps every other driver off them.
    const bool attached = expander.attach(BOTH_PINS, [](uint16_t, uint16_t, uint32_t) {});
    // A chip missing at the start counts as failed until the next start.
    if (!expander.fittedFor(BOTH_PINS)) {
        missing = true;
        logWarning("flippers", "no MCP23008 reads E-9 and E-10, so no press is seen");
        return false;
    }
    if (!attached) {
        logWarning("flippers", "the port expander refused E-9 and E-10");
        return false;
    }
    // The state at the start counts as reported, so a button held at the start gives no event.
    noInterrupts();
    for (Button& b : buttons) {
        b.interval(QUIET_MS);
        b.start();
    }
    ready = true;
    interrupts();
    begunOk = true;
    return true;
}

Fault FlipperButtons::failed() const {
    if (!missing) {
        return {};
    }
    return {1, expander.errors(CHIP)};
}

bool FlipperButtons::pressed(uint8_t button) const {
    return begunOk && button < BUTTONS && !buttons[button].read();
}

void FlipperButtons::check() {
    if (!ready) {
        return;
    }
    for (uint8_t i = 0; i < BUTTONS; ++i) {
        if (buttons[i].update()) {
            const uint8_t state = buttons[i].read() ? RELEASED : PRESSED;
            out->publish<DriverEventType::FLIPPER_BUTTON>(nowUs(), i, state);
        }
    }
}
