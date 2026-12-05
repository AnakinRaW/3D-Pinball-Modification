// Tests on the computer whether the ambient lights' brightness comes out as the lighting design
// derives it, from the layout's LEDs and the cap.
//
//   design      the planned layout gives the lighting model's ambient brightness for both
//               adapters
//   per-chain   each perimeter rounds up its lit LEDs separately, as the driver lights them
//   no-ambient  a layout without perimeter and ceiling LEDs gives the most the lights need
//   no-room     a cap the playfield and the dark draw use up gives 0
//
// Run: pio test -e computer, which runs in CI as well.

#include <unity.h>
#include "drivers/ambient-brightness.h"

// design.md, Light layout, and the lighting model's figures for it
constexpr uint16_t DESIGN_LEDS = 241;            // lighting model: n_leds
constexpr uint16_t DESIGN_PERIMETER_LEDS = 79;   // each perimeter
constexpr uint16_t DESIGN_CEILING_LEDS = 26;     // lighting model: n_ceiling
constexpr uint8_t AMBIENT_MAX_3A = 110;          // lighting model: ambient_max_3a
constexpr uint8_t AMBIENT_MAX_6A = 128;          // lighting model: ambient_max_6a
// lighting.h: the power model in mW and the two profiles
constexpr uint16_t WHITE_MW = 28 + 31 + 31;
constexpr uint16_t DARK_MW = 3;
constexpr uint32_t VOLTS = 5;
constexpr uint32_t CAP_3A_MA = 2000;
constexpr uint32_t CAP_6A_MA = 2920;
constexpr uint8_t STEP_3A = 2;
constexpr uint8_t STEP_6A = 1;
constexpr uint8_t PLAYFIELD_MAX = 255;
constexpr uint8_t MOST = 128;   // lighting model: ambient_ceiling

constexpr ambient::Layout DESIGN = {DESIGN_LEDS, DESIGN_PERIMETER_LEDS, DESIGN_PERIMETER_LEDS,
                                    DESIGN_CEILING_LEDS};
constexpr ambient::Power POWER_3A = {CAP_3A_MA * VOLTS, WHITE_MW, DARK_MW};
constexpr ambient::Power POWER_6A = {CAP_6A_MA * VOLTS, WHITE_MW, DARK_MW};

void setUp() {}
void tearDown() {}

static void testDesign() {
    TEST_ASSERT_EQUAL_UINT8(AMBIENT_MAX_3A,
                            ambient::maxBrightness(DESIGN, POWER_3A, STEP_3A, PLAYFIELD_MAX, MOST));
    TEST_ASSERT_EQUAL_UINT8(AMBIENT_MAX_6A,
                            ambient::maxBrightness(DESIGN, POWER_6A, STEP_6A, PLAYFIELD_MAX, MOST));
}

// Two perimeters of 79 LEDs light 40 each at a step of 2, 80 together. One perimeter of 158 LEDs
// lights 79, so it leaves more for each LED.
static void testPerChain() {
    const ambient::Layout one = {DESIGN_LEDS, 2 * DESIGN_PERIMETER_LEDS, 0, DESIGN_CEILING_LEDS};
    TEST_ASSERT_GREATER_THAN_UINT8(
        ambient::maxBrightness(DESIGN, POWER_3A, STEP_3A, PLAYFIELD_MAX, MOST),
        ambient::maxBrightness(one, POWER_3A, STEP_3A, PLAYFIELD_MAX, MOST));
    // a step of 0 counts as 1
    TEST_ASSERT_EQUAL_UINT8(ambient::maxBrightness(DESIGN, POWER_6A, 1, PLAYFIELD_MAX, MOST),
                            ambient::maxBrightness(DESIGN, POWER_6A, 0, PLAYFIELD_MAX, MOST));
}

static void testNoAmbient() {
    const ambient::Layout playfield = {DESIGN_LEDS, 0, 0, 0};
    TEST_ASSERT_EQUAL_UINT8(
        MOST, ambient::maxBrightness(playfield, POWER_3A, STEP_3A, PLAYFIELD_MAX, MOST));
    TEST_ASSERT_EQUAL_UINT8(MOST,
                            ambient::maxBrightness({}, POWER_3A, STEP_3A, PLAYFIELD_MAX, MOST));
}

static void testNoRoom() {
    const ambient::Power small = {DESIGN_LEDS * DARK_MW, WHITE_MW, DARK_MW};
    TEST_ASSERT_EQUAL_UINT8(0, ambient::maxBrightness(DESIGN, small, STEP_3A, PLAYFIELD_MAX, MOST));
    const ambient::Power none = {0, WHITE_MW, DARK_MW};
    TEST_ASSERT_EQUAL_UINT8(0, ambient::maxBrightness(DESIGN, none, STEP_3A, PLAYFIELD_MAX, MOST));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testDesign);
    RUN_TEST(testPerChain);
    RUN_TEST(testNoAmbient);
    RUN_TEST(testNoRoom);
    return UNITY_END();
}
