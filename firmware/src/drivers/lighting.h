// The lighting driver sends the colors of six LED chains under the cap of the adapter's profile.
// FastLED provides the colors and the strip's measured power model, by which the driver dims a
// frame that would draw past the cap. A rise of the lights' current is spread over several
// frames, while a fall goes out at once. drivers/ws2812-flexio2.h sends the frames, all six
// chains at once, each on its pin.
//
// Driver comes from drivers/driver-base.h. The main task hands the adapter's rating and the LEDs
// of each chain from the config to configure() before begin(). A bench program configures the
// LEDs it has. begin() leaves the pin of a chain of no LEDs as it is, which blank() leaves low.
//
// Design: docs/firmware/drivers/lighting.md.
#pragma once
#include <Arduino.h>
// FastLED's fl/gfx/colorutils.h turns warnings off twice and back on once, so without
// the push and pop -Wunused-parameter and -Wreturn-type stay off for all code after it.
#pragma GCC diagnostic push
#include <FastLED.h>
#pragma GCC diagnostic pop
#include "logging/debug-log.h"
#include "drivers/current-ramp.h"
#include "drivers/driver-base.h"
#include "drivers/ws2812-flexio2.h"

/// What the lighting may light and how bright, for one adapter rating.
struct Profile {
    uint8_t perimeterStep;   // 2 lights every second perimeter LED, 1 lights every one
    uint8_t ambientWhite;   // the brightness a white LED of the perimeters or the ceiling may reach
    uint8_t playfieldMax;   // the brightness the playfield lights may reach
    uint32_t capMa;         // the lighting's cap, in mA at 5 V
    bool fewerLampLeds;     // true leaves some LEDs of a playfield lamp of several dark
};

class Lighting : public Driver {
public:
    static constexpr uint8_t CHAINS = 6;   // design.md: chains A to F
    static_assert(CHAINS <= Ws2812Flexio2::MAX_LANES, "every chain takes a FlexIO2 shifter");
    /// The lighting model's n_chain_limit: one meter of the 160 LEDs/m strip.
    static constexpr uint16_t MAX_CHAIN_LEDS = 160;

    /// The two profiles of design.md, Current ceiling. The larger adapter lights every perimeter
    /// LED, so a white one may draw half of what one of the smaller adapter's may, and a strip
    /// carries about the same current with both.
    static constexpr Profile PROFILE_3A = {2, 255, 255, 2000, true};
    static constexpr Profile PROFILE_6A = {1, 128, 255, 2900, false};

    /// What one LED of the strip draws at full value, in mW at 5 V and rounded up, from the
    /// currents measured in docs/research/Custom/sezo-ws2812b-strip.md.
    static constexpr uint8_t RED_MW = 28;
    static constexpr uint8_t GREEN_MW = 31;
    static constexpr uint8_t BLUE_MW = 31;
    static constexpr uint8_t DARK_MW = 3;
    static constexpr uint8_t VOLTS = 5;   // the machine's rail

    /// How many frames a rise of the lights' current from dark to the cap takes at least. From
    /// one frame to the next the current rises by at most this part of the cap.
    static constexpr uint8_t RAMP_FRAMES = 3;   // lighting model: n_ramp

    /// The error codes of failed(): the heap had no room, and the output did not start.
    static constexpr uint32_t NO_ROOM = 1u << 0;
    static constexpr uint32_t NO_OUTPUT = 1u << 1;

    /// Gets what begin() takes from the heap for the colors of @p leds LEDs. The output's frame
    /// comes on top, Ws2812Flexio2::roomBytes().
    static constexpr size_t roomBytes(uint16_t leds) { return leds * sizeof(CRGB); }

    /// lighting.adapter_a's range, the two adapters the design derives.
    static constexpr uint8_t ADAPTER_MIN_A = 3;
    static constexpr uint8_t ADAPTER_MAX_A = 6;

    /// The config's lighting.adapter_a, 3 A by default, and each chain's LEDs, which the main task
    /// takes from the lamps of the config.
    struct Settings {
        uint8_t adapterA = ADAPTER_MIN_A;
        uint16_t leds[CHAINS] = {};
    };

    /// Starts sending black to MAX_CHAIN_LEDS LEDs on each of the six chains, so every LED a chain
    /// can hold turns dark, whatever the config names.
    ///
    /// It needs no configure() and no begin(). show() is refused until the frame has gone out.
    ///
    /// @return  False when the output does not start the frame.
    /// @note    The main task calls it first at the start. Returns at once.
    static bool blank();

    /// Takes the adapter's rating and the LEDs of each chain.
    ///
    /// A value outside its range counts as the nearer end. Without it, begin() takes the 3 A
    /// profile and no chain.
    ///
    /// @param settings  The adapter's rating and the LEDs of each chain.
    /// @note            The main task calls it before begin().
    void configure(const Settings& settings);

    /// Selects the profile for the adapter and the configured LEDs, sets FastLED's power model,
    /// takes the colors from the heap and starts the output on the chains with LEDs.
    ///
    /// A later call keeps the chains of the first.
    ///
    /// @return  False when the heap has no room or the output does not start.
    bool begin() override;

    /// Gets the LED chains as failed once begin() has returned false.
    Fault failed() const override { return {PartMask(code != 0 ? 1 : 0), code}; }

    /// Gets the profile the lighting runs with.
    const Profile& profile() const { return current; }

    /// Gets what the colors of all LEDs may draw together under the profile's cap, in mW at 5 V.
    ///
    /// The dark draw of every LED is taken off already.
    uint32_t colorRoomMw() const;

    /// Gets how many LEDs a chain holds.
    ///
    /// Gets 0 for any chain other than 0 to 5.
    ///
    /// @param c  The chain, 0 to 5.
    uint16_t leds(uint8_t c) const;

    /// Gets the LEDs of a chain, whose colors the next show() sends.
    ///
    /// Gets nullptr for any chain other than 0 to 5 and for a chain without LEDs.
    ///
    /// @param c  The chain, 0 to 5.
    CRGB* chain(uint8_t c);

    /// Scales the colors of every LED under the profile's cap and the ramp, and starts sending
    /// them.
    ///
    /// The ramp lets the lights' current rise by at most one part in RAMP_FRAMES of the cap
    /// above what the last frame sent drew, so a step from dark to full takes RAMP_FRAMES frames.
    /// A frame that draws less than the last goes out undimmed by the ramp. After begin() the
    /// ramp starts from dark LEDs. The current is the one FastLED's power model gives.
    ///
    /// @return  False, with nothing sent, before begin(), without LEDs and while the last frame
    ///          still goes out.
    /// @note    Returns at once.
    bool show();

    /// Gets the brightness the last show() scaled every color by, 255 where neither the cap nor
    /// the ramp dimmed anything.
    uint8_t brightness() const { return shown; }

    /// Gets what the frame the last show() sent draws by FastLED's power model, in mW at 5 V.
    ///
    /// Gets the dark LEDs' draw after begin() and before the first frame.
    uint32_t drawMw() const { return ramp.drawnMw(); }

    /// Gets the brightness of 0 to 255 at which the LEDs stay under a cap, by FastLED's power
    /// model.
    ///
    /// Gets 255 where the LEDs stay under the cap at full value.
    ///
    /// @param leds   The LEDs' colors.
    /// @param count  How many LEDs.
    /// @param capMa  The cap, in mA.
    static uint8_t brightnessUnder(const CRGB* leds, uint16_t count, uint32_t capMa);

private:
    /// Gets what the colors draw at a brightness by FastLED's power model, in mW.
    uint32_t drawMwAt(uint8_t brightness) const;

    Settings settings;   // what configure() took
    uint32_t code = 0;   // why the last begin() returned false
    Profile current = PROFILE_3A;
    bool allocated = false;
    uint16_t counts[CHAINS] = {};
    CRGB* chains[CHAINS] = {};
    CRGB* colors = nullptr;   // the LEDs of every chain, chain after chain
    uint16_t total = 0;       // the LEDs of every chain together
    uint8_t shown = 255;
    bool emptyReported = false;   // show() has named the refusal without LEDs
    CurrentRamp ramp{RAMP_FRAMES};
    Ws2812Flexio2 output;
};
