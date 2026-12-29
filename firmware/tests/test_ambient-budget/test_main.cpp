// Tests on the computer how bright the ambient lights may be beside the playfield under the
// lighting's cap.
//
//   hues      a color counts as though its strongest channel stood at full value, and black counts
//             nothing
//   design    the planned layout gives the lighting model's ambient brightness for white, yellow
//             and a single color, beside a playfield in full white and beside a dark one
//   cap       ambient lights of any color at the brightness they get stay inside the room left
//   led-most  no color draws more on one LED than white does at its limit
//   reserve   the playfield's reserve rises at once, holds through a blink and then falls slowly
//   wrap      the reserve holds and falls across the wrap of the time
//
// Run: pio test -e computer, which runs in CI as well.

#include <unity.h>
#include "components/ambient-budget.h"

// The lighting model's figures for the planned layout, which it reads from config.yml. The command
// python tools/figcheck.py --write puts them here.
constexpr uint32_t DESIGN_LEDS = 244;
// the LEDs of the perimeters and the ceiling that light
constexpr uint32_t DESIGN_AMBIENT_LIT_3A = 88;
constexpr uint32_t DESIGN_AMBIENT_LIT_6A = 150;
// what the playfield shows in full white, in 256ths of an LED
constexpr uint32_t DESIGN_PLAYFIELD_STEPS_3A = 9506;
constexpr uint32_t DESIGN_PLAYFIELD_STEPS_6A = 10018;
// the brightness of the ambient lights beside a playfield in full white, and of white alone
constexpr uint8_t WHITE_MAX_3A = 190;
constexpr uint8_t WHITE_MAX_6A = 128;
constexpr uint8_t YELLOW_MAX_3A = 255;
constexpr uint8_t YELLOW_MAX_6A = 195;
constexpr uint8_t SINGLE_MAX_3A = 255;
constexpr uint8_t SINGLE_MAX_6A = 255;
constexpr uint8_t ALONE_MAX_3A = 255;
constexpr uint8_t ALONE_MAX_6A = 128;
// lighting.h: the power model in mW and the two profiles
constexpr ambient::LedDraw LED = {28, 31, 31};
constexpr uint32_t DARK_MW = 3;
constexpr uint32_t VOLTS = 5;
constexpr uint32_t CAP_3A_MA = 2000;
constexpr uint32_t CAP_6A_MA = 2920;
constexpr uint8_t WHITE_LIMIT_3A = 255;
constexpr uint8_t WHITE_LIMIT_6A = 128;
struct Supply {
    uint32_t capMa;
    uint8_t whiteLimit;
    uint32_t litLeds;
    uint32_t playfieldSteps;

    uint32_t roomMw() const { return capMa * VOLTS - DESIGN_LEDS * DARK_MW; }
    /// What the playfield draws in full white, rounded up
    uint32_t playfieldMw() const { return (playfieldSteps * LED.whiteMw() + 255) / 256; }
};
constexpr Supply SUPPLY_3A = {CAP_3A_MA, WHITE_LIMIT_3A, DESIGN_AMBIENT_LIT_3A,
                              DESIGN_PLAYFIELD_STEPS_3A};
constexpr Supply SUPPLY_6A = {CAP_6A_MA, WHITE_LIMIT_6A, DESIGN_AMBIENT_LIT_6A,
                              DESIGN_PLAYFIELD_STEPS_6A};

struct Rgb {
    uint8_t r, g, b;
};
constexpr Rgb WHITE = {255, 255, 255};
constexpr Rgb YELLOW = {255, 255, 0};
constexpr Rgb RED = {255, 0, 0};
constexpr Rgb GREEN = {0, 255, 0};
constexpr Rgb BLUE = {0, 0, 255};
constexpr Rgb SINGLES[] = {RED, GREEN, BLUE};

void setUp() {}
void tearDown() {}

static uint32_t hueOf(const Rgb& c) {
    return LED.hueMw(c.r, c.g, c.b);
}

// Gets the brightness the design's ambient lights get, all of them in one color.
static uint8_t designBrightness(const Supply& s, const Rgb& c, uint32_t playfieldMw) {
    const uint8_t all = ambient::brightness(s.roomMw() - playfieldMw, s.litLeds * hueOf(c));
    const uint8_t one = ambient::ledMost(s.whiteLimit, LED.whiteMw(), hueOf(c));
    return all < one ? all : one;
}

static void testHues() {
    TEST_ASSERT_EQUAL_UINT32(90, hueOf(WHITE));
    TEST_ASSERT_EQUAL_UINT32(59, hueOf(YELLOW));
    TEST_ASSERT_EQUAL_UINT32(28, hueOf(RED));
    TEST_ASSERT_EQUAL_UINT32(31, hueOf(GREEN));
    TEST_ASSERT_EQUAL_UINT32(31, hueOf(BLUE));
    TEST_ASSERT_EQUAL_UINT32(0, LED.hueMw(0, 0, 0));
    // a dim color counts as the full one, and a mix rounds up
    TEST_ASSERT_EQUAL_UINT32(90, LED.hueMw(1, 1, 1));
    TEST_ASSERT_EQUAL_UINT32(28, LED.hueMw(7, 0, 0));
    TEST_ASSERT_EQUAL_UINT32(44, LED.hueMw(255, 128, 0));
}

static void testDesign() {
    const uint32_t mw3a = SUPPLY_3A.playfieldMw();
    const uint32_t mw6a = SUPPLY_6A.playfieldMw();
    TEST_ASSERT_EQUAL_UINT8(WHITE_MAX_3A, designBrightness(SUPPLY_3A, WHITE, mw3a));
    TEST_ASSERT_EQUAL_UINT8(WHITE_MAX_6A, designBrightness(SUPPLY_6A, WHITE, mw6a));
    TEST_ASSERT_EQUAL_UINT8(YELLOW_MAX_3A, designBrightness(SUPPLY_3A, YELLOW, mw3a));
    TEST_ASSERT_EQUAL_UINT8(YELLOW_MAX_6A, designBrightness(SUPPLY_6A, YELLOW, mw6a));
    for (const Rgb& single : SINGLES) {
        TEST_ASSERT_EQUAL_UINT8(SINGLE_MAX_3A, designBrightness(SUPPLY_3A, single, mw3a));
        TEST_ASSERT_EQUAL_UINT8(SINGLE_MAX_6A, designBrightness(SUPPLY_6A, single, mw6a));
    }
    TEST_ASSERT_EQUAL_UINT8(ALONE_MAX_3A, designBrightness(SUPPLY_3A, WHITE, 0));
    TEST_ASSERT_EQUAL_UINT8(ALONE_MAX_6A, designBrightness(SUPPLY_6A, WHITE, 0));
}

static void testCap() {
    constexpr uint32_t LEDS = 106;
    for (uint32_t roomMw = 0; roomMw <= 10000; roomMw += 37) {
        for (uint32_t hueMw = 28; hueMw <= 90; ++hueMw) {
            const uint8_t b = ambient::brightness(roomMw, LEDS * hueMw);
            // scale8 lights a brightness b at b + 1 steps of 256, and 0 lights nothing
            const uint32_t drawMw = b == 0 ? 0 : LEDS * hueMw * (uint32_t(b) + 1) / 256;
            TEST_ASSERT_LESS_OR_EQUAL_UINT32(roomMw, drawMw);
            // one step more would pass the room
            if (b < ambient::FULL) {
                TEST_ASSERT_GREATER_THAN_UINT32(roomMw * 256, LEDS * hueMw * (uint32_t(b) + 2));
            }
        }
    }
    TEST_ASSERT_EQUAL_UINT8(ambient::FULL, ambient::brightness(0, 0));
    TEST_ASSERT_EQUAL_UINT8(0, ambient::brightness(0, 90));
}

static void testLedMost() {
    TEST_ASSERT_EQUAL_UINT8(ambient::FULL, ambient::ledMost(WHITE_LIMIT_6A, LED.whiteMw(), 0));
    TEST_ASSERT_EQUAL_UINT8(WHITE_LIMIT_6A,
                            ambient::ledMost(WHITE_LIMIT_6A, LED.whiteMw(), LED.whiteMw()));
    const uint32_t mostMw = LED.whiteMw() * (uint32_t(WHITE_LIMIT_6A) + 1);
    for (uint32_t hueMw = 1; hueMw <= LED.whiteMw(); ++hueMw) {
        const uint8_t b = ambient::ledMost(WHITE_LIMIT_6A, LED.whiteMw(), hueMw);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(mostMw, hueMw * (uint32_t(b) + 1));
        TEST_ASSERT_EQUAL_UINT8(ambient::FULL,
                                ambient::ledMost(WHITE_LIMIT_3A, LED.whiteMw(), hueMw));
    }
}

static void testReserve() {
    constexpr uint32_t DRAW_MW = 2000;
    constexpr uint32_t FRAME_MS = 10;
    constexpr uint32_t BLINK_MS = 500;
    ambient::PlayfieldReserve reserve;
    TEST_ASSERT_EQUAL_UINT32(DRAW_MW, reserve.update(DRAW_MW, 0));
    uint32_t ms = 0;
    for (; ms < 5 * BLINK_MS; ms += FRAME_MS) {
        const bool on = ms / BLINK_MS % 2 == 0;
        TEST_ASSERT_EQUAL_UINT32(DRAW_MW, reserve.update(on ? DRAW_MW : 0, ms));
    }
    // the last lit frame lies one frame back
    const uint32_t litMs = ms - FRAME_MS;
    for (; ms < litMs + ambient::PlayfieldReserve::HOLD_MS; ms += FRAME_MS) {
        TEST_ASSERT_EQUAL_UINT32(DRAW_MW, reserve.update(0, ms));
    }
    uint32_t wanted = DRAW_MW;
    while (wanted > 0) {
        const uint32_t step = FRAME_MS * ambient::PlayfieldReserve::FALL_MW_PER_MS;
        wanted = wanted > step ? wanted - step : 0;
        TEST_ASSERT_EQUAL_UINT32(wanted, reserve.update(0, ms));
        ms += FRAME_MS;
    }
    // it stops at what the playfield still draws, and a rise counts at once
    reserve.update(DRAW_MW, ms);
    TEST_ASSERT_EQUAL_UINT32(DRAW_MW / 2, reserve.update(DRAW_MW / 2, ms + 100000));
    TEST_ASSERT_EQUAL_UINT32(DRAW_MW, reserve.update(DRAW_MW, ms + 100010));
    reserve.reset();
    TEST_ASSERT_EQUAL_UINT32(0, reserve.update(0, ms + 100020));
}

static void testWrap() {
    constexpr uint32_t DRAW_MW = 2000;
    constexpr uint32_t HOLD_MS = ambient::PlayfieldReserve::HOLD_MS;
    ambient::PlayfieldReserve reserve;
    const uint32_t startMs = UINT32_MAX - HOLD_MS / 2;
    reserve.update(DRAW_MW, startMs);
    TEST_ASSERT_EQUAL_UINT32(DRAW_MW, reserve.update(0, startMs + HOLD_MS - 10));
    TEST_ASSERT_EQUAL_UINT32(DRAW_MW - 10 * ambient::PlayfieldReserve::FALL_MW_PER_MS,
                             reserve.update(0, startMs + HOLD_MS));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testHues);
    RUN_TEST(testDesign);
    RUN_TEST(testCap);
    RUN_TEST(testLedMost);
    RUN_TEST(testReserve);
    RUN_TEST(testWrap);
    return UNITY_END();
}
