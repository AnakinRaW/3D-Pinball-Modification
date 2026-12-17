// The IrPhases of firmware/src/drivers/ir-phases.h for the tests that run on the computer: the
// same interface, with no timer and no bus behind it. It notes how it was begun and started. A
// test hands the driver the readings of a phase with feed(). idle() calls the function a test put
// into onIdle, which stands in for the phases that pass while the driver waits.
#pragma once
#include <cstdint>
#include <functional>
#include <vector>

class IrPhases {
public:
    static constexpr uint8_t INPUTS = 16;
    static constexpr uint16_t FULL_SCALE = 1023;

    using Handler = void (*)(void* context, bool lit, const uint16_t* readings, uint8_t read);

    bool begin(Handler fn, void* owner) {
        begins = begins + 1;
        if (refuseBegin || handler != nullptr) {
            return false;
        }
        handler = fn;
        context = owner;
        return true;
    }

    bool start(uint32_t phase, uint32_t firstRead, const uint8_t* given, uint8_t n) {
        if (handler == nullptr || running) {
            return false;
        }
        phasesUs.push_back(phase);
        firstReadsUs.push_back(firstRead);
        inputs.assign(given, given + n);
        running = true;
        return true;
    }

    void stop() {
        if (running) {
            stops = stops + 1;
        }
        running = false;
    }

    void end() {
        stop();
        handler = nullptr;
        context = nullptr;
    }

    void idle() {
        idles = idles + 1;
        if (onIdle) {
            onIdle();
        }
    }

    uint32_t missed() const { return missedCount; }

    /// Hands the driver the readings of one phase, as the converters' interrupt would. Nothing
    /// happens while the phases stand.
    void feed(bool lit, const uint16_t* readings, uint8_t read) {
        if (running && handler != nullptr) {
            handler(context, lit, readings, read);
        }
    }

    bool refuseBegin = false;       // begin() returns false while it is set
    std::function<void()> onIdle;   // what idle() calls, nothing while empty
    uint32_t begins = 0;            // calls to begin(), refused ones included
    uint32_t stops = 0;             // calls to stop() that found the phases running
    uint32_t idles = 0;             // calls to idle()
    uint32_t missedCount = 0;       // what missed() gives
    bool running = false;
    std::vector<uint32_t> phasesUs;       // the phase of every start()
    std::vector<uint32_t> firstReadsUs;   // the first read of every start()
    std::vector<uint8_t> inputs;          // the inputs of the last start(), in read order

private:
    Handler handler = nullptr;
    void* context = nullptr;
};
