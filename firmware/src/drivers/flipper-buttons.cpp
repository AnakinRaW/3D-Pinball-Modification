#include "flipper-buttons.h"
#include "core/clock.h"
#include "logging/debug-log.h"
#include "logging/logger.h"

#if !defined(BOUNCE_LOCK_OUT)
#error "the flipper buttons need Bounce2 built with BOUNCE_LOCK_OUT, which platformio.ini defines"
#endif

constexpr uint8_t PRESSED = 1;    // the payload of a press
constexpr uint8_t RELEASED = 0;   // the payload of a release
// The debouncers report a change at most one tick after it happened, and a state that has
// settled at most one tick after QUIET_MS.
constexpr uint32_t CHECK_US = DriverTick::PERIOD_US;

bool FlipperButtons::Button::readCurrentState() {
    // A button closes its pin to ground, and the port expander's pull-up holds it high while the
    // button is released.
    return (uint32_t(expander.levels()) & pin) != 0;
}

FLASHMEM void FlipperButtons::configure(uint8_t left, uint8_t right) {
    if (begun) {
        DEBUG_LOG("flippers: configure() after begin() changes nothing\n");
        return;
    }
    numbers[LEFT] = left;
    numbers[RIGHT] = right;
    for (uint8_t i = 0; i < BUTTONS; ++i) {
        buttons[i].pin = io::PortExpander::maskOf(numbers[i]);
    }
}

bool FlipperButtons::begin() {
    if (begun) {
        return begunOk;
    }
    begun = true;
    if (numbers[LEFT] == 0 || numbers[RIGHT] == 0) {
        begunOk = true;
        return true;
    }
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
    const uint16_t left = buttons[LEFT].pin;
    const uint16_t right = buttons[RIGHT].pin;
    const bool attached =
        left != 0 && right != 0 && left != right &&
        expander.attach(uint16_t(uint32_t(left) | right), [](uint16_t, uint16_t, uint32_t) {});
    // A machine without the chip has no flipper buttons, which is no failure.
    if ((left != 0 && !expander.fittedFor(left)) || (right != 0 && !expander.fittedFor(right))) {
        logInfo("flippers", "no MCP23008 reads E-%u and E-%u, so there are no flipper buttons",
                numbers[LEFT], numbers[RIGHT]);
        begunOk = true;
        return true;
    }
    if (!attached) {
        logWarning("flippers", "the port expander refused E-%u and E-%u", numbers[LEFT],
                   numbers[RIGHT]);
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

bool FlipperButtons::pressed(uint8_t button) const {
    return ready && button < BUTTONS && !buttons[button].read();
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
