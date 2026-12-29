// Sends the colors of up to eight WS2812B LED chains from a Teensy 4.x, one chain per pin, all
// chains at once. FlexIO2 times every bit in hardware, so the LEDs show the right colors however
// busy the processor is.
//
// Each chain is a lane. Its bits leave through a FlexIO2 shifter, one timer clocks every lane, and
// DMA hands each shifter its next word, so no code runs while a frame goes out.
// drivers/ws2812-color-encoder.h computes the words. After the longest lane the lines stay low for
// longer than a WS2812B needs to take over the frame.
//
// The DMA channel takes the highest priority of PJRC's DMAChannel channels, so a channel that asks
// without a pause cannot keep it from refilling the shifters.
//
// A lane may sit on any pin that reaches FlexIO2: 6 to 13 and 32 on the Teensy 4.0, 34 to 37
// besides on the 4.1, and 40 to 45 besides on the MicroMod.
//
// One FlexIO2 and one DMA channel serve every object of this class. A frame of one object
// therefore blocks every other object: busy() holds and send() is refused for all of them until
// it has gone out. Each send() then sets FlexIO2 up for the lanes of that object.
//
// Design: docs/firmware/drivers/lighting.md.
#pragma once
#include <Arduino.h>
#include "drivers/ws2812-color-encoder.h"
#include "logging/debug-log.h"

class Ws2812Flexio2 {
public:
    static constexpr uint8_t MAX_LANES = 8;      // RM FlexIO: FlexIO2 has eight shifters
    static constexpr uint8_t NO_SIGNAL = 0xFF;   // what signalOf() gets for a pin without FlexIO2

    /// One chain: the Teensy pin its data leaves on and its LEDs.
    struct Lane {
        uint8_t pin;
        uint16_t leds;
    };

    /// WS2812B datasheet Ver. No. V5: RES, the low time that ends a frame, more than 280 µs
    static constexpr uint32_t RESET_NS = 280000;
    static constexpr uint32_t WORD_NS =
        ws2812::SYMBOLS_PER_WORD * ws2812::SYMBOL_BITS * ws2812::SYMBOL_NS;
    /// The words a shifter still holds when the DMA has written its last word: the one in its
    /// buffer and the one it shifts out, RM FlexIO. A next send() cuts them off.
    static constexpr uint32_t WORDS_QUEUED = 2;
    /// The zero words after the longest lane: more than RES even after the queued words are cut
    /// off.
    static constexpr uint32_t LATCH_WORDS = RESET_NS / WORD_NS + 1 + WORDS_QUEUED;
    /// ARM Cortex-M7: the data cache's line, which a DMA buffer aligns to
    static constexpr size_t CACHE_LINE = 32;

    /// Gets the words each lane of a frame takes, its longest lane holding @p longest LEDs.
    static constexpr uint32_t frameWords(uint16_t longest) {
        return uint32_t(longest) * ws2812::WORDS_PER_LED + LATCH_WORDS;
    }

    /// Gets what begin() takes from the heap for @p count lanes, the longest of @p longest LEDs.
    static constexpr size_t roomBytes(uint16_t longest, uint8_t count) {
        return size_t(frameWords(longest)) * count * sizeof(uint32_t) + CACHE_LINE;
    }

    /// Takes up to MAX_LANES lanes, takes the frame's words from the heap, sets up FlexIO2 and its
    /// DMA channel once and hands the pins of the lanes with LEDs to FlexIO2.
    ///
    /// Each lane needs a different pin, and every pin has to reach FlexIO2. A lane without LEDs
    /// leaves its pin as it is. A later call keeps the lanes of the first and hands their pins
    /// over again.
    ///
    /// @param lanes  The lanes, one for each chain.
    /// @param count  How many lanes @p lanes holds, up to MAX_LANES.
    /// @return       False when a lane is refused, the heap has no room or no DMA channel is
    ///               free. It also returns false when FlexIO2's clock cannot run at 120 MHz,
    ///               which the bit timing needs: PLL3 runs at another rate, or FlexIO3 is enabled
    ///               on the shared clock at another rate.
    bool begin(const Lane* lanes, uint8_t count);

    /// Gets whether a frame of any object still goes out.
    bool busy() const;

    /// Gets the FlexIO2 signal a pin of this board carries, or NO_SIGNAL for a pin that does not
    /// reach FlexIO2.
    ///
    /// @param pin  The Teensy pin.
    static uint8_t signalOf(uint8_t pin);

    /// Encodes each lane's colors, stored red, green, blue as FastLED's CRGB stores them and
    /// scaled by the brightness, and starts sending them.
    ///
    /// @param rgb         One pointer for each lane, in the order begin() took the lanes.
    /// @param brightness  The brightness every color is scaled by.
    /// @return            False, with nothing sent, before begin(), without LEDs and while a
    ///                    frame of any object still goes out.
    /// @note              Returns at once.
    bool send(const uint8_t* const* rgb, uint8_t brightness);

    /// Starts sending black to every lane, as many LEDs as the longest lane holds, without an
    /// object and without colors.
    ///
    /// The lanes need not be those of any begin(). The frame goes out as a send() does, and busy()
    /// holds for every object until it and the low time after it have. Every lane's pin goes to
    /// FlexIO2 and stays low after the frame. FlexIO2 and its DMA channel are set up where no
    /// begin() has done so. The frame takes no buffer, since every word of it is the same.
    ///
    /// @param lanes  The lanes, one for each chain.
    /// @param count  How many lanes @p lanes holds, up to MAX_LANES.
    /// @return       False, with nothing sent, when a lane is refused as begin() refuses it, while
    /// a
    ///               frame of any object still goes out, and when FlexIO2's clock or its DMA
    ///               channel do not start as begin() requires.
    /// @note         Returns at once.
    static bool blank(const Lane* lanes, uint8_t count);

private:
    bool allocated = false;
    uint8_t laneCount = 0;
    uint8_t pins[MAX_LANES] = {};
    uint8_t signals[MAX_LANES] = {};   // the FlexIO2 signal of each lane's pin
    uint16_t counts[MAX_LANES] = {};
    uint32_t* words = nullptr;   // the frame's words, the lanes' alternating, in RAM2
    uint32_t wordCount = 0;      // the words of the longest lane and the latch, per lane
};
