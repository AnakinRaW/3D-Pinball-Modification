// Tests on the computer whether the lamps show what their effects give, on a fake lighting driver
// whose chains the tests read. The tests set the time through the fake GPT2 counter, which
// update() takes for the frame period, and through the fake millis(), which the effects run by.
//
//   effects    every effect shows its color at every moment, run() moves its pattern one lamp
//              per step in its direction, and a brightness outside 0 to 1 takes the nearer end
//   overlap    removing the modes laid over a blink shows the effect below each time, and the
//              blink goes on in its old rhythm
//   six-modes  a lamp and a strip refuse and count a sixth effect and keep their five
//   groups     each group holds the lamps the chains and the profile give, a range cuts a part
//              past its end, and the ambient path starts at the left perimeter's first lamp
//   separate   two playfield lamps hold different effects, and clearing one leaves the other
//   spans      a playfield lamp lights each LED it names with an even share of its color, and an
//              LED no lamp names stays dark
//   led-shares  a lamp's LEDs show the share the settings give, at most the whole color, a lit
//              color stays lit on a lamp of several LEDs, and the share follows the brightness
//   leds-3a    with the 3 A profile a lamp of three LEDs or more lights every second one, or the
//              ones the settings name, and the lit ones share its color
//   ambient-budget  the ambient lights take what the cap leaves beside the playfield, a color
//              that draws less than white more of it
//   ambient-steady  a blinking playfield leaves the ambient lights as bright as they are
//              is each lit LED's value plus one step, and a lamp without LEDs counts nothing
//   names      a lamp and a named group are reached by their names, a group's effect runs in the
//              group's order, and an unknown name reaches no lamp
//   chains     a group lies on the chain the config names, and a chain two groups name goes to
//              the first
//   gaps       a perimeter's hidden LEDs stay dark, a run passes them in the time they take, and
//              after skipGaps() it steps over them at an even pace
//   sync       the same run on both perimeters, whose hidden stretches differ, keeps its heads
//              level and reaches both tops in the same frame
//   path-gaps  a run along the perimeter path crosses both perimeters' hidden stretches without a
//              pause
//   heights    the same run on two perimeters of different course lights LEDs of the same height
//              in every frame and reaches both tops in the same frame, and a height out of order
//              is left out
//   millis-wrap  a blink, a fade and lasting() keep their rhythm, their pace and their end across
//              the wrap of millis()
//   since      effects dated back show at once what their rhythm gives then, a start ahead counts
//              as now, a fade goes on from its new start color, and lasting() still ends them
//   one-warning  a mistake repeated across many lamps, groups or points gives one warning with
//              its count, and the lamps and groups it concerns are left out
//   brightness-held  the brightnesses read back as set, held inside 0 to 1, and clear() sets
//              both to 1
//   no-room    a begin() that finds no room for one of its arrays returns false, every group then
//              holds no lamps and takes every call, and a begin() with room lights the lamps
//              and takes the bytes roomBytes() gives
//   parts      a part of a group runs an effect as the whole group does on the part's lamps, and
//              each lamp of a range names its place in the playfield
//   raise      a strip's effect lifted with raise() shows over a later effect of equal priority on
//              an overlapping strip
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/lamps.h"
#include "logging/warning-list.h"
#include <new>
#include <unity.h>

constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t TEST_GAP_US = 1000000;   // between two tests, so their frames never meet
constexpr uint32_t TEST_GAP_MS = TEST_GAP_US / US_PER_MS;
constexpr uint32_t WRAP_LEAD_MS = 100;   // millis-wrap starts this long before millis() wraps
constexpr uint8_t PLAYFIELD_CHAIN = 3;   // chain D, which holds the first playfield lamps
constexpr uint8_t LEFT_CHAIN = 0;        // chain A, the left perimeter
constexpr uint8_t RIGHT_CHAIN = 1;       // chain B, the right perimeter
constexpr uint8_t CEILING_CHAIN = 2;
// what the few LEDs of the tests' ambient lights get beside their few playfield lamps
constexpr uint8_t AMBIENT_SCALE = 255;
constexpr uint8_t RANGE = 4;       // the lamps a range run covers
constexpr uint16_t STEP_MS = 20;   // a range run's ms per lamp
// a strip run at 125 mm/s crosses a 3 A perimeter lamp, 12.5 mm, in 100 ms
constexpr uint16_t STRIP_MM_PER_S = 125;
constexpr uint32_t STRIP_LAMP_MS = 100;
// the chains the tests configure: 79 LEDs on chain A give 40 lamps on the 3 A profile, and every
// other chain holds a few
constexpr uint16_t TEST_LEDS[Lighting::CHAINS] = {79, 9, 6, 8, 2, 3};
constexpr uint16_t LEFT_LAMPS_3A = 40;

// a palette whose sixteen entries differ, so every index gives its own color
const TProgmemRGBPalette16 TEST_PALETTE = {
    0x100000, 0x200000, 0x300000, 0x400000, 0x500000, 0x600000, 0x700000, 0x800000,
    0x000010, 0x000020, 0x000030, 0x000040, 0x000050, 0x000060, 0x000070, 0x000080,
};

// an effect a game writes: the first color for 50 ms, then the second
class Late : public Effect {
public:
    uint8_t value(uint32_t ms, const Spot&) const override { return ms < 50 ? 0 : 255; }
};

static Lighting lighting;
static Lamps lamps(lighting);
// the layout: every playfield LED of TEST_LEDS is a lamp of one LED, named p0 to p12 in the order
// of chains D, E and F, and the named group ring takes p2, p0 and p1 in this order
constexpr uint16_t LAYOUT_LAMPS = 13;
const uint16_t LED_NUMBERS[] = {0, 1, 2, 3, 4, 5, 6, 7};   // a lamp of LED k points at entry k
static char layoutNames[LAYOUT_LAMPS][sizeof "p65535"];
static Lamps::LampSettings layoutLamps[LAYOUT_LAMPS];
const char* const RING[] = {"p2", "p0", "p1"};
constexpr uint16_t RING_LAMPS = sizeof RING / sizeof RING[0];
const uint16_t RING_ORDER[] = {2, 0, 1};
const Lamps::LampGroupSettings LAYOUT_GROUPS[] = {{"ring", RING, RING_LAMPS}};
// spans: the lower section's 8 LEDs on chain D lit by a lamp of LEDs 0 and 1, one of LED 3 and
// one of LEDs 5, 2 and 7, the middle section's 2 on chain E by a lamp of LED 1, and the upper
// section's 3 on chain F by one lamp of all three. LEDs 4 and 6 of chain D and LED 0 of chain E
// stay dark.
const uint16_t SPAN_A[] = {0, 1};
const uint16_t SPAN_B[] = {3};
const uint16_t SPAN_C[] = {5, 2, 7};
const uint16_t SPAN_D[] = {1};
const uint16_t SPAN_E[] = {0, 1, 2};
const Lamps::LampSettings SPAN_LAMP_SETTINGS[] = {
    {"a", Lamps::Group::PLAYFIELD_LOWER, SPAN_A, 2},
    {"b", Lamps::Group::PLAYFIELD_LOWER, SPAN_B, 1},
    {"c", Lamps::Group::PLAYFIELD_LOWER, SPAN_C, 3},
    {"d", Lamps::Group::PLAYFIELD_MIDDLE, SPAN_D, 1},
    {"e", Lamps::Group::PLAYFIELD_UPPER, SPAN_E, 3},
};
constexpr uint16_t SPAN_LAMPS = sizeof SPAN_LAMP_SETTINGS / sizeof SPAN_LAMP_SETTINGS[0];
constexpr uint8_t DARK = 0xFF;   // an LED no lamp takes
// the scale of each LED of a lamp of 1, 2 or 3 LEDs at the even share, 255 / n rounded
constexpr uint8_t EVEN_SCALE[] = {0, 255, 128, 85};
static Lamps spanned(lighting);
// led-shares: the lower section's 10 LEDs on chain D, lit by a lamp of three LEDs at the even
// share, one of three at the share 1, one of two at the share 0.5, one of one LED at a share past
// 1 and one of one LED at the even share
constexpr uint16_t SHARE_LEDS = 10;
const uint16_t SHARE_EVEN[] = {0, 1, 2};
const uint16_t SHARE_FULL[] = {3, 4, 5};
const uint16_t SHARE_HALF[] = {6, 7};
const uint16_t SHARE_OVER[] = {8};
const uint16_t SHARE_SINGLE[] = {9};
constexpr float HALF_SHARE = 0.5f;
constexpr float PAST_ONE = 2;
const Lamps::LampSettings SHARE_LAMPS[] = {
    {"even", Lamps::Group::PLAYFIELD_LOWER, SHARE_EVEN, 3},
    {"full", Lamps::Group::PLAYFIELD_LOWER, SHARE_FULL, 3, 1},
    {"half", Lamps::Group::PLAYFIELD_LOWER, SHARE_HALF, 2, HALF_SHARE},
    {"over", Lamps::Group::PLAYFIELD_LOWER, SHARE_OVER, 1, PAST_ONE},
    {"single", Lamps::Group::PLAYFIELD_LOWER, SHARE_SINGLE, 1},
};
constexpr uint16_t SHARE_LAMP_COUNT = sizeof SHARE_LAMPS / sizeof SHARE_LAMPS[0];
// the lamp of each LED, in the order of SHARE_LAMPS, and each lamp's scale at the brightness 1
const uint8_t SHARE_LAMP_OF[SHARE_LEDS] = {0, 0, 0, 1, 1, 1, 2, 2, 3, 4};
const uint8_t SHARE_SCALE[SHARE_LAMP_COUNT] = {85, 255, 128, 255, 255};
// the even lamp's scale at the brightness 0.5: 255 * 0.5 / 3, rounded
constexpr uint8_t SHARE_EVEN_AT_HALF = 43;
static Lighting shareLighting;
static Lamps shareLamps(shareLighting);
// leds-3a: the lower section's 21 LEDs on chain D, lit by lamps of one, two, three and five LEDs
// that name none, one of three that names its last, one of two that names its first, one of
// three that names another lamp's LED, and one of two at the share 0.5 that names its last
constexpr uint16_t THIN_LEDS = 21;
const uint16_t THIN_ONE[] = {0};
const uint16_t THIN_TWO[] = {1, 2};
const uint16_t THIN_THREE[] = {3, 4, 5};
const uint16_t THIN_FIVE[] = {6, 7, 8, 9, 10};
const uint16_t THIN_LAST[] = {11, 12, 13};
const uint16_t THIN_FIRST[] = {14, 15};
const uint16_t THIN_ELSEWHERE[] = {16, 17, 18};
const uint16_t THIN_SHARE[] = {19, 20};
const uint16_t NAMED_LAST[] = {13};
const uint16_t NAMED_FIRST[] = {14};
const uint16_t NAMED_ELSEWHERE[] = {0};
const uint16_t NAMED_SHARE[] = {20};
constexpr float EVEN = Lamps::LampSettings::EVEN_SHARE;
const Lamps::LampSettings THIN_LAMPS[] = {
    {"one", Lamps::Group::PLAYFIELD_LOWER, THIN_ONE, 1},
    {"two", Lamps::Group::PLAYFIELD_LOWER, THIN_TWO, 2},
    {"three", Lamps::Group::PLAYFIELD_LOWER, THIN_THREE, 3},
    {"five", Lamps::Group::PLAYFIELD_LOWER, THIN_FIVE, 5},
    {"last", Lamps::Group::PLAYFIELD_LOWER, THIN_LAST, 3, EVEN, NAMED_LAST, 1},
    {"first", Lamps::Group::PLAYFIELD_LOWER, THIN_FIRST, 2, EVEN, NAMED_FIRST, 1},
    {"elsewhere", Lamps::Group::PLAYFIELD_LOWER, THIN_ELSEWHERE, 3, EVEN, NAMED_ELSEWHERE, 1},
    {"share", Lamps::Group::PLAYFIELD_LOWER, THIN_SHARE, 2, HALF_SHARE, NAMED_SHARE, 1},
};
constexpr uint16_t THIN_LAMP_COUNT = sizeof THIN_LAMPS / sizeof THIN_LAMPS[0];
// the scale of each LED of the lamps above with both profiles: 255 over the lit LEDs, rounded
const uint8_t THIN_SCALE_3A[THIN_LEDS] = {255, 128, 128, 128, 0, 128, 85, 0,   85, 0,  85,
                                          0,   0,   255, 255, 0, 128, 0,  128, 0,  128};
const uint8_t THIN_SCALE_6A[THIN_LEDS] = {255, 128, 128, 85,  85,  85, 51, 51, 51,  51, 51,
                                          85,  85,  85,  128, 128, 85, 85, 85, 128, 128};
static Lighting thinLighting;
static Lamps thinLamps(thinLighting);
// ambient-budget and ambient-steady: a whole layout, both perimeters with 79 LEDs and a hidden
// stretch each, the ceiling with 26 and 60 on the playfield in lamps of one to three
constexpr uint16_t BUDGET_PERIMETER_LEDS = 79;
const uint16_t BUDGET_LEFT_GAPS[] = {43, 19};
const uint16_t BUDGET_RIGHT_GAPS[] = {50, 15};
constexpr uint16_t BUDGET_CEILING_LEDS = 26;
constexpr uint16_t BUDGET_PLAYFIELD_LEDS = 60;
constexpr uint16_t BUDGET_LAMPS_OF_3 = 6;   // the first BUDGET_FULL_LAMPS in full color per LED
constexpr uint16_t BUDGET_FULL_LAMPS = 2;
constexpr uint16_t BUDGET_LAMPS_OF_2 = 13;
constexpr uint16_t BUDGET_LAMPS_OF_1 = 16;
constexpr uint16_t BUDGET_LAMPS = BUDGET_LAMPS_OF_3 + BUDGET_LAMPS_OF_2 + BUDGET_LAMPS_OF_1;
// what the lighting model's formula gives this layout, beside a white playfield and alone
constexpr uint8_t FULL_WHITE_3A = 190;
constexpr uint8_t FULL_YELLOW_3A = 255;
constexpr uint8_t WHITE_ALONE_3A = 255;
static uint16_t budgetLeds[BUDGET_PLAYFIELD_LEDS];
static char budgetNames[BUDGET_LAMPS][sizeof "b65535"];
static Lamps::LampSettings budgetSettings[BUDGET_LAMPS];
static Lighting budgetLighting;
static Lamps budgetLamps(budgetLighting);

// chains: the playfield's lower section on chain A with a lamp of 1 LED and one of 3, the ceiling
// on a chain past F and the upper section on chain A, which the lower section takes first
constexpr uint8_t CHAIN_A = 0;
constexpr uint8_t PAST_F = 7;
constexpr uint16_t BENCH_LEDS = 4;
const uint16_t BENCH_FIRST[] = {0};
const uint16_t BENCH_SECOND[] = {1, 2, 3};
const Lamps::LampSettings BENCH_LAMPS[] = {
    {"first", Lamps::Group::PLAYFIELD_LOWER, BENCH_FIRST, 1},
    {"second", Lamps::Group::PLAYFIELD_LOWER, BENCH_SECOND, 3},
};
static Lighting bench;
static Lamps benchLamps(bench);

// gaps: the right perimeter on chain B, 12 LEDs, with LEDs 2 to 4 and LED 8 hidden
constexpr uint8_t CHAIN_B = 1;
constexpr uint16_t GAP_LEDS = 12;
const uint16_t GAPS[] = {2, 3, 8, 1};
const uint16_t VISIBLE[] = {0, 1, 5, 6, 7, 9, 10, 11};
constexpr uint16_t VISIBLE_COUNT = sizeof VISIBLE / sizeof VISIBLE[0];
// a run at 125 mm/s crosses a 6 A lamp, 6.25 mm, in 50 ms
constexpr uint32_t GAP_LAMP_MS = 50;
static Lighting gapLighting;
static Lamps gapLamps(gapLighting);
// sync and path-gaps: both perimeters with 79 LEDs, on chains A and B, with hidden stretches as
// the machine has them: LEDs 43 to 61 on the left, 50 to 64 on the right
constexpr uint16_t SYNC_LEDS = 79;
const uint16_t SYNC_LEFT_GAPS[] = {43, 19};
const uint16_t SYNC_RIGHT_GAPS[] = {50, 15};
constexpr uint16_t SYNC_LEFT_LAMPS = 60;
constexpr uint16_t SYNC_RIGHT_LAMPS = 64;
// the last lamp of both perimeters: LED 78 on the 6 A profile, LED 77 on the 3 A profile, where
// both perimeters hold an even count of visible LEDs
constexpr uint16_t SYNC_LAST_6A = 78;
constexpr uint16_t SYNC_LAST_3A = 77;
constexpr uint32_t SYNC_PROFILE_MS = 5000;   // the time one profile's run gets
constexpr int16_t NONE_LIT = -1;
static Lighting syncLighting;
static Lamps syncLamps(syncLighting);
// heights: the perimeters of sync with heights in mm made up for the test. The right perimeter
// runs sideways from LED 43 to LED 49 and climbs 3 mm there. Both reach 455 mm at LED 78. The
// left's point for LED 60 comes after LED 72 and is left out.
const uint16_t HEIGHT_LEFT[] = {0, 0, 72, 450, 60, 500, 78, 455};
const uint16_t HEIGHT_LEFT_KEPT[] = {0, 0, 72, 450, 78, 455};
const uint16_t HEIGHT_RIGHT[] = {0, 0, 43, 269, 49, 272, 78, 455};
constexpr uint16_t HEIGHT_TOP_MM = 455;
constexpr uint32_t QUARTERS_PER_MM = 4;   // positions count quarter millimeters
constexpr uint32_t MS_PER_S = 1000;
constexpr uint32_t PITCH_QUARTERS = 25;   // 6.25 mm from LED to LED
constexpr uint8_t MAX_LIT = 8;            // the most LEDs a chase lights on a sideways stretch
static Lighting heightLighting;
static Lamps heightLamps(heightLighting);
// one-warning: the lower section's 4 LEDs on chain D. Lamps x and y take LEDs past them, z takes
// LED 0, a second z takes LED 1, a lamp without a name LED 2, w takes LED 0 that z takes, v names
// LED 2 twice, and u takes no LED. Only the first z is kept. The named groups are g with z and
// the unknown q and r, one without a name, and a second g, so only the first g is kept, with z
// alone. The left perimeter on chain A leaves out its points for LEDs 5 and 4, which come after
// LED 10.
constexpr uint8_t CHAIN_D = 3;
constexpr uint16_t WARN_LOWER_LEDS = 4;
constexpr uint16_t WARN_LEFT_LEDS = 20;
const uint16_t WARN_LED_0[] = {0};
const uint16_t WARN_LED_1[] = {1};
const uint16_t WARN_LED_2[] = {2};
const uint16_t WARN_LED_5[] = {5};
const uint16_t WARN_LED_9[] = {9};
const uint16_t WARN_TWICE[] = {2, 2};
const Lamps::LampSettings WARN_LAMPS[] = {
    {"x", Lamps::Group::PLAYFIELD_LOWER, WARN_LED_5, 1},
    {"y", Lamps::Group::PLAYFIELD_LOWER, WARN_LED_9, 1},
    {"z", Lamps::Group::PLAYFIELD_LOWER, WARN_LED_0, 1},
    {"z", Lamps::Group::PLAYFIELD_LOWER, WARN_LED_1, 1},
    {"", Lamps::Group::PLAYFIELD_LOWER, WARN_LED_2, 1},
    {"w", Lamps::Group::PLAYFIELD_LOWER, WARN_LED_0, 1},
    {"v", Lamps::Group::PLAYFIELD_LOWER, WARN_TWICE, 2},
    {"u", Lamps::Group::PLAYFIELD_LOWER, nullptr, 0},
};
const char* const WARN_G[] = {"z", "q", "r"};
const char* const WARN_G_AGAIN[] = {"z"};
const Lamps::LampGroupSettings WARN_GROUPS[] = {
    {"g", WARN_G, 3},
    {nullptr, WARN_G_AGAIN, 1},
    {"g", WARN_G_AGAIN, 1},
};
const uint16_t WARN_HEIGHTS[] = {0, 0, 10, 100, 5, 200, 4, 300};
static Lighting warnLighting;
static Lamps warnLamps(warnLighting);
static uint32_t startUs = 0;
static uint32_t startMs = 0;

// brightness-held: the brightnesses read back as set, held inside 0 to 1, and clear() sets both
// to 1.
static void testBrightnessHeld() {
    lamps.brightness(0.5f, 0.25f);
    TEST_ASSERT_EQUAL_FLOAT(0.5f, lamps.playfieldBrightness());
    TEST_ASSERT_EQUAL_FLOAT(0.25f, lamps.ambientBrightness());
    lamps.brightness(2, -1);
    TEST_ASSERT_EQUAL_FLOAT(1, lamps.playfieldBrightness());
    TEST_ASSERT_EQUAL_FLOAT(0, lamps.ambientBrightness());
    lamps.brightness(0.3f, 0.3f);
    lamps.clear();
    TEST_ASSERT_EQUAL_FLOAT(1, lamps.playfieldBrightness());
    TEST_ASSERT_EQUAL_FLOAT(1, lamps.ambientBrightness());
}

void setUp() {
    lamps.clear();
    lighting.current = Lighting::PROFILE_3A;
    startUs = GPT2_CNT + TEST_GAP_US;
    GPT2_CNT = startUs;
    startMs = fakeMillis + TEST_GAP_MS;
    fakeMillis = startMs;
}

void tearDown() {}

// Sets the time to ms after the test's start.
static void at(uint32_t ms) {
    GPT2_CNT = startUs + ms * US_PER_MS;
    fakeMillis = startMs + ms;
}

// Hands on the frame at ms after the test's start. Frames lie at least a frame period apart.
static void frame(uint32_t ms) {
    at(ms);
    TEST_ASSERT_TRUE_MESSAGE(lamps.update(GPT2_CNT), "no frame");
}

static CRGB crgb(Color c) {
    return CRGB(c.r, c.g, c.b);
}

static CRGB scaled(CRGB c, uint8_t scale) {
    return c.nscale8(scale);
}

static CRGB playfieldLamp(uint16_t i) {
    return lighting.chain(PLAYFIELD_CHAIN)[i];
}

// a lamp of the left perimeter on the 3 A profile, which lights every second LED
static CRGB leftLamp(uint16_t i) {
    return lighting.chain(LEFT_CHAIN)[2 * i];
}

static void expect(const CRGB& wanted, const CRGB& seen, const char* what) {
    char message[96];
    snprintf(message, sizeof message, "%s: %02x%02x%02x, expected %02x%02x%02x", what, seen.r,
             seen.g, seen.b, wanted.r, wanted.g, wanted.b);
    TEST_ASSERT_TRUE_MESSAGE(wanted == seen, message);
}

static void expectLamp(uint16_t lamp, const CRGB& wanted, const char* what) {
    expect(wanted, playfieldLamp(lamp), what);
}

// effects: each built-in effect, a palette of each kind, the brightness, lasting() and an
// effect of the test's own on the first playfield lamps, and runs on a range and a strip.
static void testEffects() {
    Layer mode = {0, 1};
    LampGroups g = lamps.groups(mode);
    Lamp lamp = g.playfield[0];

    lamp.set(Color::RED);
    frame(0);
    expectLamp(0, crgb(Color::RED), "set");
    lamp.off();
    frame(10);
    expectLamp(0, CRGB(0, 0, 0), "off");

    at(100);
    lamp.blink(Color::GREEN, 100, 50, Off::DARK);
    const uint32_t blinkAt[] = {100, 190, 200, 240, 250, 350};
    const bool blinkOn[] = {true, true, false, false, true, false};
    for (uint8_t i = 0; i < 6; ++i) {
        frame(blinkAt[i]);
        expectLamp(0, blinkOn[i] ? crgb(Color::GREEN) : CRGB(0, 0, 0), "blink");
    }

    at(400);
    lamp.alternate(Color::RED, Color::BLUE, 30, 70);
    frame(400);
    expectLamp(0, crgb(Color::RED), "alternate a");
    frame(430);
    expectLamp(0, crgb(Color::BLUE), "alternate b");
    frame(500);
    expectLamp(0, crgb(Color::RED), "alternate a again");

    at(600);
    lamp.pulse(Color::BLACK, Color::WHITE, 200);
    frame(600);
    expectLamp(0, CRGB(0, 0, 0), "pulse start");
    frame(650);
    expectLamp(0, blend(CRGB(0, 0, 0), crgb(Color::WHITE), cubicwave8(64)), "pulse rising");
    frame(700);
    expectLamp(0, crgb(Color::WHITE), "pulse half");
    frame(800);
    expectLamp(0, CRGB(0, 0, 0), "pulse period");

    at(900);
    lamp.set(Color::BLUE);
    frame(900);
    at(910);
    lamp.fade(Color::RED, 100);
    frame(910);
    expectLamp(0, crgb(Color::BLUE), "fade start");
    frame(960);
    expectLamp(0, blend(crgb(Color::BLUE), crgb(Color::RED), ease8InOutCubic(127)), "fade half");
    frame(1010);
    expectLamp(0, crgb(Color::RED), "fade end");
    frame(1300);
    expectLamp(0, crgb(Color::RED), "fade stays");

    expect(CRGB(76, 0, 0), crgb(Color::RED.dim(30)), "dim");

    at(1400);
    LampRange range = g.playfield.sub(0, RANGE);
    range.set(Paint(TEST_PALETTE, By::POSITION));
    frame(1400);
    for (uint8_t i = 0; i < RANGE; ++i) {
        expectLamp(i, ColorFromPalette(TEST_PALETTE, uint8_t(i * 255 / (RANGE - 1))),
                   "palette by position");
    }
    at(1500);
    lamp.set(Paint(TEST_PALETTE, By::TIME));
    frame(1600);
    expectLamp(0, ColorFromPalette(TEST_PALETTE, 10), "palette by time");
    at(1700);
    lamp.pulse(Color::BLACK, Paint(TEST_PALETTE, By::VALUE), 200);
    frame(1800);
    expectLamp(0, ColorFromPalette(TEST_PALETTE, 255), "palette by value");

    at(1900);
    lamp.set(Color::WHITE);
    g.perimeterLeft.set(Color::WHITE);
    lamps.brightness(0.5f, 0.25f);
    frame(1900);
    expectLamp(0, scaled(crgb(Color::WHITE), 128), "playfield brightness");
    // a quarter of the full brightness, rounded as lamps rounds it
    expect(scaled(crgb(Color::WHITE), uint8_t(AMBIENT_SCALE / 4.0f + 0.5f)), leftLamp(0),
           "ambient brightness");
    lamps.brightness(2, -1);
    frame(1910);
    expectLamp(0, crgb(Color::WHITE), "playfield brightness above 1");
    expect(CRGB(0, 0, 0), leftLamp(0), "ambient brightness below 0");
    lamps.brightness(1, 1);
    g.perimeterLeft.clear();

    at(2000);
    lamp.set(Color::RED).lasting(50);
    frame(2040);
    expectLamp(0, crgb(Color::RED), "before lasting ends");
    frame(2050);
    expectLamp(0, CRGB(0, 0, 0), "after lasting ends");

    at(2100);
    lamp.play(Late(), Color::BLACK, Color::GREEN);
    frame(2140);
    expectLamp(0, CRGB(0, 0, 0), "own effect, first color");
    frame(2150);
    expectLamp(0, crgb(Color::GREEN), "own effect, second color");

    // runs over four lamps: one step is STEP_MS
    const Pattern patterns[] = {Pattern::CHASE, Pattern::WIPE};
    const Direction directions[] = {Direction::UP, Direction::DOWN};
    uint32_t t = 2200;
    for (Pattern p : patterns) {
        for (Direction d : directions) {
            at(t);
            range.run(p, d, Color::RED, STEP_MS, Color::BLACK);
            for (uint8_t k = 0; k < 2 * RANGE; ++k) {
                frame(t + k * STEP_MS);
                for (uint8_t i = 0; i < RANGE; ++i) {
                    const uint8_t from = d == Direction::UP ? i : uint8_t(RANGE - 1 - i);
                    const bool lit = p == Pattern::CHASE ? from == k % RANGE : from <= k;
                    expectLamp(i, lit ? crgb(Color::RED) : CRGB(0, 0, 0),
                               p == Pattern::CHASE ? "chase" : "wipe");
                }
            }
            t += 2 * RANGE * STEP_MS + STEP_MS;
        }
    }
    at(t);
    range.run(Pattern::ASTEROID, Direction::UP, Color::RED, STEP_MS, Color::BLACK);
    frame(t + 3 * STEP_MS);
    expectLamp(3, crgb(Color::RED), "asteroid head");
    expectLamp(2, blend(CRGB(0, 0, 0), crgb(Color::RED), 128), "asteroid tail");
    expectLamp(1, CRGB(0, 0, 0), "asteroid behind its tail");
    range.clear();
    t += 10 * STEP_MS;

    // a run along the left perimeter: one lamp per STRIP_LAMP_MS, up and down
    const uint16_t side = g.perimeterLeft.size();
    TEST_ASSERT_EQUAL_UINT16(LEFT_LAMPS_3A, side);
    for (Direction d : directions) {
        at(t);
        g.perimeterLeft.run(Pattern::CHASE, d, Color::RED, STRIP_MM_PER_S, Color::BLACK);
        for (uint16_t k = 0; k < side; k += 7) {
            frame(t + k * STRIP_LAMP_MS + STRIP_LAMP_MS / 2);
            for (uint16_t i = 0; i < side; ++i) {
                const uint16_t from = d == Direction::UP ? i : uint16_t(side - 1 - i);
                const CRGB wanted = from == k ? crgb(Color::RED) : CRGB(0, 0, 0);
                expect(scaled(wanted, AMBIENT_SCALE), leftLamp(i), "strip chase");
            }
        }
        t += side * STRIP_LAMP_MS + STRIP_LAMP_MS;
    }
}

// overlap: a blink of the lowest mode, two modes over it, removed one after the other, on a
// playfield lamp and on the ambient lights over the left perimeter's blink.
static void testOverlap() {
    Layer low = {1, 1};
    Layer middle = {2, 2};
    Layer high = {3, 3};
    Lamp lamp = lamps.groups(low).playfield[0];
    lamp.blink(Color::GREEN, 100, 100, Off::DARK);
    lamps.groups(low).perimeterLeft.blink(Color::GREEN, 100, 100, Off::DARK);
    at(30);
    lamps.groups(middle).playfield[0].set(Color::RED);
    lamps.groups(middle).ambient.set(Color::RED);
    at(60);
    lamps.groups(high).playfield[0].blink(Color::BLUE, 20, 20);
    lamps.groups(high).ambient.blink(Color::BLUE, 20, 20);
    frame(60);
    expectLamp(0, crgb(Color::BLUE), "high on");
    expect(scaled(crgb(Color::BLUE), AMBIENT_SCALE), leftLamp(0), "high on, strip");
    frame(80);
    expectLamp(0, crgb(Color::RED), "high off shows middle");
    expect(scaled(crgb(Color::RED), AMBIENT_SCALE), leftLamp(0), "middle, strip");

    at(90);
    lamps.remove(high);
    frame(90);
    expectLamp(0, crgb(Color::RED), "middle after high left");
    lamps.remove(middle);
    frame(150);
    expectLamp(0, CRGB(0, 0, 0), "blink off in its rhythm");
    expect(CRGB(0, 0, 0), leftLamp(0), "strip blink off");
    frame(200);
    expectLamp(0, crgb(Color::GREEN), "blink on in its rhythm");
    expect(scaled(crgb(Color::GREEN), AMBIENT_SCALE), leftLamp(0), "strip blink on");

    // equal priorities: the later call shows, and clear() shows the one below again
    Layer same = {4, 1};
    at(210);
    lamps.groups(same).playfield[0].set(Color::WHITE);
    frame(210);
    expectLamp(0, crgb(Color::WHITE), "later of equal priorities");
    lamps.groups(same).playfield[0].clear();
    frame(220);
    expectLamp(0, crgb(Color::GREEN), "clear shows the blink");
}

// six-modes: a playfield lamp and the ceiling, set for six modes.
static void testSixModes() {
    const uint32_t before = lamps.refused();
    Layer modes[] = {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 6}};
    const Color colors[] = {Color::RED,   Color::GREEN, Color::BLUE,
                            Color::WHITE, Color::AMBER, Color::RED.dim(50)};
    for (uint8_t m = 0; m < 6; ++m) {
        lamps.groups(modes[m]).playfield[0].set(colors[m]);
        lamps.groups(modes[m]).ceiling.set(colors[m]);
    }
    TEST_ASSERT_EQUAL_UINT32(before + 2, lamps.refused());
    uint32_t t = 0;
    for (int8_t m = 4; m >= 0; --m) {
        frame(t);
        expectLamp(0, crgb(colors[m]), "the top of the five");
        expect(scaled(crgb(colors[m]), AMBIENT_SCALE), lighting.chain(CEILING_CHAIN)[0],
               "the top of the five, ceiling");
        lamps.remove(modes[m]);
        t += 10;
    }
    frame(t);
    expectLamp(0, CRGB(0, 0, 0), "nothing of the sixth");
    expect(CRGB(0, 0, 0), lighting.chain(CEILING_CHAIN)[0], "nothing of the sixth, ceiling");
}

// groups: the sizes of every group on both profiles, with the chains of TEST_LEDS, and the parts
// of a range at and past its end.
static void testGroups() {
    Layer mode = {0, 1};
    const uint16_t ceiling = TEST_LEDS[2];
    const uint16_t playfield = TEST_LEDS[3] + TEST_LEDS[4] + TEST_LEDS[5];
    const Profile profiles[] = {Lighting::PROFILE_3A, Lighting::PROFILE_6A};
    for (const Profile& p : profiles) {
        lighting.current = p;
        const uint16_t left = (TEST_LEDS[0] + p.perimeterStep - 1) / p.perimeterStep;
        const uint16_t right = (TEST_LEDS[1] + p.perimeterStep - 1) / p.perimeterStep;
        LampGroups g = lamps.groups(mode);
        TEST_ASSERT_EQUAL_UINT16(left, g.perimeterLeft.size());
        TEST_ASSERT_EQUAL_UINT16(right, g.perimeterRight.size());
        TEST_ASSERT_EQUAL_UINT16(ceiling, g.ceiling.size());
        TEST_ASSERT_EQUAL_UINT16(left + right, g.perimeter.size());
        TEST_ASSERT_EQUAL_UINT16(left + ceiling + right, g.ambient.size());
        TEST_ASSERT_EQUAL_UINT16(playfield, g.playfield.size());
    }
    LampGroups g = lamps.groups(mode);
    TEST_ASSERT_EQUAL_UINT16(3, g.playfield.sub(playfield - 3, 10).size());
    TEST_ASSERT_EQUAL_UINT16(0, g.playfield.sub(playfield, 1).size());
    g.playfield[playfield].set(Color::RED);
    frame(0);
    for (uint16_t i = 0; i < TEST_LEDS[3]; ++i) {
        expectLamp(i, CRGB(0, 0, 0), "a lamp past the playfield's end lights none");
    }

    // the ambient path runs up the left, across the ceiling and down the right
    lighting.current = Lighting::PROFILE_6A;
    g.ambient.run(Pattern::WIPE, Direction::UP, Color::BLUE, STEP_MS, Color::BLACK);
    frame(10);
    expect(scaled(crgb(Color::BLUE), AMBIENT_SCALE), leftLamp(0),
           "the path's first lamp is the left perimeter's first");
    expect(CRGB(0, 0, 0), lighting.chain(RIGHT_CHAIN)[0], "the right perimeter's bottom dark");
}

// separate: two playfield lamps of one mode with different effects, then one of them cleared.
static void testSeparate() {
    Layer mode = {0, 1};
    LampGroups g = lamps.groups(mode);
    g.playfield[0].blink(Color::GREEN, 100, 100, Off::DARK);
    g.playfield[1].set(Color::RED);
    frame(0);
    expectLamp(0, crgb(Color::GREEN), "lamp 0 blinks");
    expectLamp(1, crgb(Color::RED), "lamp 1 holds its own color");
    expectLamp(2, CRGB(0, 0, 0), "lamp 2 holds nothing");
    at(50);
    g.playfield[1].clear();
    frame(100);
    expectLamp(0, CRGB(0, 0, 0), "lamp 0 blinks off in its rhythm");
    expectLamp(1, CRGB(0, 0, 0), "lamp 1 cleared");
    frame(200);
    expectLamp(0, crgb(Color::GREEN), "lamp 0 blinks on after the other's clear");
}

// spans: each lamp of spanned lights every LED it names, and the LEDs no lamp names stay dark.
static void testSpans() {
    Layer mode = {0, 1};
    lighting.current = Lighting::PROFILE_6A;   // every LED of a lamp lights
    LampGroups g = spanned.groups(mode);
    TEST_ASSERT_EQUAL_UINT16(SPAN_LAMPS, g.playfield.size());
    const Color colors[SPAN_LAMPS] = {Color::RED, Color::GREEN, Color::BLUE, Color::WHITE,
                                      Color::AMBER};
    for (uint16_t i = 0; i < SPAN_LAMPS; ++i) {
        g.playfield[i].set(colors[i]);
    }
    at(0);
    TEST_ASSERT_TRUE(spanned.update(GPT2_CNT));
    // the lamp of each LED on chains D, E and F, as SPAN_LAMP_SETTINGS names them
    const uint8_t chainD[] = {0, 0, 2, 1, DARK, 2, DARK, 2};
    const uint8_t chainE[] = {DARK, 3};
    const uint8_t chainF[] = {4, 4, 4};
    const uint8_t* lampOf[] = {chainD, chainE, chainF};
    for (uint8_t c = 0; c < 3; ++c) {
        for (uint16_t i = 0; i < TEST_LEDS[PLAYFIELD_CHAIN + c]; ++i) {
            const uint8_t lamp = lampOf[c][i];
            const CRGB wanted =
                lamp == DARK ? CRGB(0, 0, 0)
                             : crgb(colors[lamp])
                                   .nscale8_video(EVEN_SCALE[SPAN_LAMP_SETTINGS[lamp].ledCount]);
            expect(wanted, lighting.chain(PLAYFIELD_CHAIN + c)[i],
                   "each LED shows its share of its lamp, or dark");
        }
    }
}

// names: the layout's lamps and its group ring by their names, and names no lamp and no group has.
static void testNames() {
    Layer mode = {0, 1};
    TEST_ASSERT_EQUAL_STRING("p0", lamps.lampName(0));
    TEST_ASSERT_EQUAL_STRING("p12", lamps.lampName(LAYOUT_LAMPS - 1));
    TEST_ASSERT_NULL(lamps.lampName(LAYOUT_LAMPS));
    TEST_ASSERT_EQUAL_UINT16(1, lamps.lampGroupCount());
    TEST_ASSERT_EQUAL_STRING("ring", lamps.lampGroupName(0));
    TEST_ASSERT_NULL(lamps.lampGroupName(1));

    lamps.lamp("p4", mode).set(Color::RED);
    lamps.lamp("nothing", mode).set(Color::BLUE);
    LampRange unknown = lamps.range("nothing", mode);
    TEST_ASSERT_EQUAL_UINT16(0, unknown.size());
    unknown.set(Color::BLUE);
    frame(0);
    for (uint16_t i = 0; i < TEST_LEDS[PLAYFIELD_CHAIN]; ++i) {
        expectLamp(i, i == 4 ? crgb(Color::RED) : CRGB(0, 0, 0), "only p4 lights");
    }

    // a chase along ring lights p2, p0 and p1 in this order, one per STEP_MS
    LampRange ring = lamps.range("ring", mode);
    TEST_ASSERT_EQUAL_UINT16(RING_LAMPS, ring.size());
    at(100);
    ring.run(Pattern::CHASE, Direction::UP, Color::GREEN, STEP_MS, Color::BLACK);
    for (uint16_t k = 0; k < RING_LAMPS; ++k) {
        frame(100 + k * STEP_MS);
        for (uint16_t i = 0; i < RING_LAMPS; ++i) {
            expectLamp(RING_ORDER[i], i == k ? crgb(Color::GREEN) : CRGB(0, 0, 0),
                       "the chase follows the group's order");
        }
    }
    ring.sub(1, 1).set(Color::WHITE);
    frame(200);
    expectLamp(RING_ORDER[1], crgb(Color::WHITE), "a part of a group keeps the group's order");
}

// parts: a part runs as the whole group does, and lampOf() names each lamp's place.
static void testParts() {
    Layer mode = {0, 1};
    LampRange ring = lamps.range("ring", mode);
    for (uint16_t i = 0; i < RING_LAMPS; ++i) {
        TEST_ASSERT_EQUAL_UINT16(RING_ORDER[i], ring.lampOf(i));
    }
    TEST_ASSERT_EQUAL_UINT16(LampRange::NO_LAMP, ring.lampOf(RING_LAMPS));
    TEST_ASSERT_EQUAL_UINT16(2, ring.part(1, 5).size());
    // a chase on the ring's last two lamps lights nothing while its head stands on the first lamp
    ring.part(1, 2).run(Pattern::CHASE, Direction::UP, Color::GREEN, STEP_MS, Color::BLACK);
    for (uint16_t k = 0; k < RING_LAMPS; ++k) {
        frame(k * STEP_MS);
        for (uint16_t i = 0; i < RING_LAMPS; ++i) {
            expectLamp(RING_ORDER[i], i == k && i > 0 ? crgb(Color::GREEN) : CRGB(0, 0, 0),
                       "the part shows the whole ring's chase on its lamps");
        }
    }
}

// raise: a lifted strip effect shows over a later one of equal priority.
static void testRaise() {
    Layer mode = {0, 1};
    LampGroups g = lamps.groups(mode);
    g.ambient.set(Color::BLUE);
    g.perimeterLeft.set(Color::RED);
    g.ambient.set(Color::GREEN);
    frame(0);
    expect(scaled(crgb(Color::GREEN), AMBIENT_SCALE), leftLamp(0), "the later effect on top");
    g.perimeterLeft.raise();
    g.ceiling.raise();
    frame(20);
    expect(scaled(crgb(Color::RED), AMBIENT_SCALE), leftLamp(0), "the lifted effect on top");
    expect(scaled(crgb(Color::GREEN), AMBIENT_SCALE), lighting.chain(CEILING_CHAIN)[0],
           "a strip without an effect stays as it is");
}

// Hands a Lamps' groups to its lighting driver and starts both. Gets what chainLeds() said.
static bool start(Lighting& driver, Lamps& lamps, const Lamps::Settings& groups) {
    Lighting::Settings settings;
    const bool placed = Lamps::chainLeds(groups, settings.leds);
    driver.configure(settings);
    lamps.configure(groups);
    driver.begin();
    lamps.begin();
    return placed;
}

// chains: the groups land on the chains the settings give, and the second group on chain A and
// the group past F hold no lamps.
static void testChains() {
    Layer mode = {0, 1};
    LampGroups g = benchLamps.groups(mode);
    TEST_ASSERT_EQUAL_UINT16(2, g.playfield.size());
    TEST_ASSERT_EQUAL_UINT16(0, g.ceiling.size());
    TEST_ASSERT_EQUAL_UINT16(0, g.perimeterLeft.size());
    TEST_ASSERT_EQUAL_UINT16(BENCH_LEDS, bench.leds(CHAIN_A));
    g.playfield[0].set(Color::RED);
    g.playfield[1].set(Color::BLUE);
    at(0);
    TEST_ASSERT_TRUE(benchLamps.update(GPT2_CNT));
    expect(crgb(Color::RED), bench.chain(CHAIN_A)[0], "the lower section's first lamp on chain A");
    for (uint16_t i = 1; i < BENCH_LEDS; ++i) {
        expect(crgb(Color::BLUE).nscale8_video(EVEN_SCALE[3]), bench.chain(CHAIN_A)[i],
               "its second lamp of 3 LEDs, a third of the color on each");
    }
}

// led-shares: each LED shows its lamp's share of the color, a dim color stays lit on the LEDs of
// the even lamp, and the brightness scales the share.
static void testLedShares() {
    Layer mode = {0, 1};
    LampGroups g = shareLamps.groups(mode);
    TEST_ASSERT_EQUAL_UINT16(SHARE_LAMP_COUNT, g.playfield.size());
    g.playfield.set(Color::WHITE);
    at(0);
    TEST_ASSERT_TRUE(shareLamps.update(GPT2_CNT));
    const CRGB* chain = shareLighting.chain(CHAIN_D);
    for (uint16_t i = 0; i < SHARE_LEDS; ++i) {
        expect(crgb(Color::WHITE).nscale8_video(SHARE_SCALE[SHARE_LAMP_OF[i]]), chain[i],
               "each LED shows its lamp's share");
    }
    // three LEDs at the even share sum to about the color of one LED at the whole color
    TEST_ASSERT_UINT16_WITHIN(2, chain[9].r, uint16_t(chain[0].r + chain[1].r + chain[2].r));

    // the lowest red step keeps the lowest step on each LED of the even lamp
    g.playfield[0].set(Color{1, 0, 0});
    at(TEST_GAP_MS / 10);
    TEST_ASSERT_TRUE(shareLamps.update(GPT2_CNT));
    for (uint16_t i = 0; i < 3; ++i) {
        expect(CRGB(1, 0, 0), chain[i], "a dim color stays lit on a lamp of three LEDs");
    }

    g.playfield[0].set(Color::WHITE);
    shareLamps.brightness(HALF_SHARE, 1);
    at(2 * TEST_GAP_MS / 10);
    TEST_ASSERT_TRUE(shareLamps.update(GPT2_CNT));
    expect(crgb(Color::WHITE).nscale8_video(SHARE_EVEN_AT_HALF), chain[0],
           "the brightness scales the share");
    shareLamps.brightness(0, 1);
    at(3 * TEST_GAP_MS / 10);
    TEST_ASSERT_TRUE(shareLamps.update(GPT2_CNT));
    for (uint16_t i = 0; i < SHARE_LEDS; ++i) {
        expect(CRGB(0, 0, 0), chain[i], "the brightness 0 turns every LED dark");
    }
    shareLamps.clear();
}

// leds-3a: with the 3 A profile each lamp lights the LEDs the rule or its settings pick, which
// share its color, and its other LEDs stay dark. The 6 A profile lights every LED.
static void testLeds3a() {
    struct Case {
        const Profile& profile;
        const uint8_t* scale;
    };
    const Case cases[] = {{Lighting::PROFILE_3A, THIN_SCALE_3A},
                          {Lighting::PROFILE_6A, THIN_SCALE_6A},
                          {Lighting::PROFILE_3A, THIN_SCALE_3A}};
    Layer mode = {0, 1};
    LampGroups g = thinLamps.groups(mode);
    TEST_ASSERT_EQUAL_UINT16(THIN_LAMP_COUNT, g.playfield.size());
    g.playfield.set(Color::WHITE);
    uint32_t ms = 0;
    for (const Case& c : cases) {
        thinLighting.current = c.profile;
        at(ms);
        ms += TEST_GAP_MS / 10;
        TEST_ASSERT_TRUE(thinLamps.update(GPT2_CNT));
        for (uint16_t i = 0; i < THIN_LEDS; ++i) {
            expect(crgb(Color::WHITE).nscale8_video(c.scale[i]), thinLighting.chain(CHAIN_D)[i],
                   "each LED shows its share under the profile");
        }
    }
}

// Hands on the frame at ms after the test's start to the lamps of.
static void frameOf(Lamps& of, uint32_t ms) {
    at(ms);
    TEST_ASSERT_TRUE_MESSAGE(of.update(GPT2_CNT), "no frame");
}

// Gets what every LED of a driver draws by its power model, its dark draw included, in mW.
static uint32_t drawnMw(Lighting& driver) {
    uint32_t scaled = 0;
    uint32_t leds = 0;
    for (uint8_t c = 0; c < Lighting::CHAINS; ++c) {
        for (uint16_t i = 0; i < driver.leds(c); ++i) {
            const CRGB& led = driver.chain(c)[i];
            scaled +=
                led.r * Lighting::RED_MW + led.g * Lighting::GREEN_MW + led.b * Lighting::BLUE_MW;
        }
        leds += driver.leds(c);
    }
    return (scaled + 254) / 255 + leds * Lighting::DARK_MW;
}

// ambient-budget: on a whole layout the ambient lights take what the cap leaves
// beside the playfield, more for a color that draws less than white, and the whole stays inside
// the cap in every case.
static void testAmbientBudget() {
    struct Case {
        const Profile& profile;
        Color playfield;
        Color ambient;
        uint8_t brightness;
        const char* what;
    };
    const Color yellow{255, 255, 0};
    const Case cases[] = {
        {Lighting::PROFILE_3A, Color::WHITE, Color::WHITE, FULL_WHITE_3A, "3 A, white on white"},
        {Lighting::PROFILE_3A, Color::WHITE, yellow, FULL_YELLOW_3A, "3 A, yellow on white"},
        {Lighting::PROFILE_3A, Color::WHITE, Color{255, 0, 0}, 255, "3 A, red on white"},
        {Lighting::PROFILE_3A, Color::WHITE, Color{0, 0, 255}, 255, "3 A, blue on white"},
        {Lighting::PROFILE_3A, Color::BLACK, Color::WHITE, WHITE_ALONE_3A, "3 A, white alone"},
        {Lighting::PROFILE_6A, Color::WHITE, Color::WHITE, 128, "6 A, white on white"},
        {Lighting::PROFILE_6A, Color::WHITE, yellow, 195, "6 A, yellow on white"},
        {Lighting::PROFILE_6A, Color::WHITE, Color{255, 0, 0}, 255, "6 A, red on white"},
        {Lighting::PROFILE_6A, Color::BLACK, Color::WHITE, 128, "6 A, white alone"},
    };
    uint32_t ms = 0;
    for (const Case& c : cases) {
        budgetLighting.current = c.profile;
        budgetLamps.clear();
        LampGroups g = budgetLamps.groups({0, 1});
        g.playfield.set(c.playfield);
        g.ambient.set(c.ambient);
        frameOf(budgetLamps, ms += 10);
        expect(scaled(crgb(c.ambient), c.brightness), budgetLighting.chain(LEFT_CHAIN)[0], c.what);
        expect(scaled(crgb(c.ambient), c.brightness), budgetLighting.chain(CEILING_CHAIN)[0],
               c.what);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(c.brightness, budgetLamps.ambientLimit(), c.what);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32_MESSAGE(c.profile.capMa * Lighting::VOLTS,
                                                 drawnMw(budgetLighting), c.what);
    }

    // The game's brightness is the most, so it changes nothing where the cap leaves less.
    budgetLighting.current = Lighting::PROFILE_3A;
    budgetLamps.clear();
    LampGroups g = budgetLamps.groups({0, 1});
    g.playfield.set(Color::WHITE);
    g.ambient.set(Color::WHITE);
    budgetLamps.brightness(1, 0.9f);
    frameOf(budgetLamps, ms += 10);
    expect(scaled(crgb(Color::WHITE), FULL_WHITE_3A), budgetLighting.chain(LEFT_CHAIN)[0],
           "a game's brightness above what the cap leaves");
    TEST_ASSERT_EQUAL_UINT8(FULL_WHITE_3A, budgetLamps.ambientLimit());
    budgetLamps.brightness(1, 0.25f);
    frameOf(budgetLamps, ms += 10);
    expect(scaled(crgb(Color::WHITE), 64), budgetLighting.chain(LEFT_CHAIN)[0],
           "a game's brightness below what the cap leaves");

    // Every LED counts at its color's full value, so a fade to white keeps its shape.
    budgetLamps.brightness(1, 1);
    g.ambient.pulse(Color::BLACK, Color::WHITE, 200);
    const uint32_t pulseMs = ms;
    for (uint32_t k = 1; k < 20; ++k) {
        frameOf(budgetLamps, pulseMs + 10 * k);
        TEST_ASSERT_EQUAL_UINT8(FULL_WHITE_3A, budgetLamps.ambientLimit());
    }
    budgetLamps.clear();
}

// ambient-steady: the ambient lights keep their brightness while the playfield blinks, dim in the
// frame the playfield brightens, and brighten slowly once it has stayed dark.
static void testAmbientSteady() {
    budgetLighting.current = Lighting::PROFILE_3A;
    budgetLamps.clear();
    LampGroups g = budgetLamps.groups({0, 1});
    g.ambient.set(Color::WHITE);
    frameOf(budgetLamps, 0);
    TEST_ASSERT_EQUAL_UINT8(WHITE_ALONE_3A, budgetLamps.ambientLimit());
    at(10);
    g.playfield.blink(Color::WHITE, 400, 400, Off::DARK);
    uint32_t ms = 10;
    for (; ms < 2400; ms += 10) {
        frameOf(budgetLamps, ms);
        TEST_ASSERT_EQUAL_UINT8(FULL_WHITE_3A, budgetLamps.ambientLimit());
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(Lighting::PROFILE_3A.capMa * Lighting::VOLTS,
                                         drawnMw(budgetLighting));
    }
    g.playfield.clear();
    uint8_t last = FULL_WHITE_3A;
    for (; ms < 5000; ms += 10) {
        frameOf(budgetLamps, ms);
        const uint8_t now = budgetLamps.ambientLimit();
        TEST_ASSERT_TRUE(now >= last && now - last <= 2);
        last = now;
    }
    TEST_ASSERT_EQUAL_UINT8(WHITE_ALONE_3A, last);
    budgetLamps.clear();
}

// Gets whether the gap test's right perimeter shows led.
static bool gapVisible(uint16_t led) {
    for (uint16_t v : VISIBLE) {
        if (v == led) {
            return true;
        }
    }
    return false;
}

// gaps: a chase along the right perimeter takes GAP_LAMP_MS for every LED, hidden or not, and
// lights only the visible ones. After skipGaps() it lights the visible LEDs one after the other,
// one per GAP_LAMP_MS. On the 3 A profile every second visible LED is a lamp.
static void testGaps() {
    Layer mode = {0, 1};
    gapLighting.current = Lighting::PROFILE_6A;
    LampGroups g = gapLamps.groups(mode);
    TEST_ASSERT_EQUAL_UINT16(VISIBLE_COUNT, g.perimeterRight.size());
    TEST_ASSERT_EQUAL_UINT16(VISIBLE_COUNT, g.perimeterRight.skipGaps().size());
    const uint8_t scale = AMBIENT_SCALE;
    at(0);
    g.perimeterRight.run(Pattern::CHASE, Direction::UP, Color::RED, STRIP_MM_PER_S, Color::BLACK);
    for (uint16_t head = 0; head < GAP_LEDS; ++head) {
        frameOf(gapLamps, head * GAP_LAMP_MS + GAP_LAMP_MS / 2);
        for (uint16_t led = 0; led < GAP_LEDS; ++led) {
            const bool lit = led == head && gapVisible(led);
            expect(scaled(lit ? crgb(Color::RED) : CRGB(0, 0, 0), scale),
                   gapLighting.chain(CHAIN_B)[led], "the chase passes behind the hidden LEDs");
        }
    }

    const uint32_t start = GAP_LEDS * GAP_LAMP_MS;
    at(start);
    g.perimeterRight.skipGaps().run(Pattern::CHASE, Direction::UP, Color::RED, STRIP_MM_PER_S,
                                    Color::BLACK);
    for (uint16_t k = 0; k < VISIBLE_COUNT; ++k) {
        frameOf(gapLamps, start + k * GAP_LAMP_MS + GAP_LAMP_MS / 2);
        for (uint16_t led = 0; led < GAP_LEDS; ++led) {
            const bool lit = led == VISIBLE[k];
            expect(scaled(lit ? crgb(Color::RED) : CRGB(0, 0, 0), scale),
                   gapLighting.chain(CHAIN_B)[led], "the chase on the visible LEDs");
        }
    }
    gapLighting.current = Lighting::PROFILE_3A;
    TEST_ASSERT_EQUAL_UINT16((VISIBLE_COUNT + 1) / 2, g.perimeterRight.size());
}

// Gets the one LED a chain lights, NONE_LIT for none. A second lit LED fails the test.
static int16_t litLed(Lighting& driver, uint8_t chain) {
    int16_t lit = NONE_LIT;
    for (uint16_t led = 0; led < driver.leds(chain); ++led) {
        const CRGB& c = driver.chain(chain)[led];
        if (c.r != 0 || c.g != 0 || c.b != 0) {
            TEST_ASSERT_EQUAL_INT16_MESSAGE(NONE_LIT, lit, "a chase lights one LED");
            lit = int16_t(led);
        }
    }
    return lit;
}

// sync: a chase started on both perimeters in one pass lights the same LED on both sides in
// every frame where both light one, and lights the last lamp of both in the same frame, on both
// profiles.
static void testSync() {
    Layer mode = {0, 1};
    const Profile profiles[] = {Lighting::PROFILE_6A, Lighting::PROFILE_3A};
    const uint16_t lastLeds[] = {SYNC_LAST_6A, SYNC_LAST_3A};
    const uint32_t frameMs = Lamps::FRAME_US / US_PER_MS;
    for (uint8_t k = 0; k < 2; ++k) {
        syncLighting.current = profiles[k];
        LampGroups g = syncLamps.groups(mode);
        const uint32_t start = k * SYNC_PROFILE_MS;
        at(start);
        g.perimeterLeft.run(Pattern::CHASE, Direction::UP, Color::RED, STRIP_MM_PER_S,
                            Color::BLACK);
        g.perimeterRight.run(Pattern::CHASE, Direction::UP, Color::RED, STRIP_MM_PER_S,
                             Color::BLACK);
        uint32_t leftTopMs = 0;
        uint32_t rightTopMs = 0;
        for (uint32_t ms = frameMs; ms < SYNC_LEDS * GAP_LAMP_MS; ms += frameMs) {
            frameOf(syncLamps, start + ms);
            const int16_t left = litLed(syncLighting, LEFT_CHAIN);
            const int16_t right = litLed(syncLighting, RIGHT_CHAIN);
            if (left != NONE_LIT && right != NONE_LIT) {
                TEST_ASSERT_EQUAL_INT16_MESSAGE(left, right, "both heads at the same height");
            }
            if (left == lastLeds[k] && leftTopMs == 0) {
                leftTopMs = ms;
            }
            if (right == lastLeds[k] && rightTopMs == 0) {
                rightTopMs = ms;
            }
        }
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(lastLeds[k] * GAP_LAMP_MS, leftTopMs,
                                         "the left head reaches its top lamp");
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(leftTopMs, rightTopMs,
                                         "both heads reach the top together");
    }
}

// Gets the height of led in quarter millimeters from points of an LED and its height in mm, which
// all lie in order: even between two points, one pitch per LED above the last.
template <size_t N> static uint32_t heightOf(const uint16_t (&points)[N], uint16_t led) {
    uint16_t lastLed = points[0];
    uint32_t lastQ = points[1] * QUARTERS_PER_MM;
    for (size_t k = 2; k < N; k += 2) {
        const uint16_t nextLed = points[k];
        const uint32_t nextQ = points[k + 1] * QUARTERS_PER_MM;
        if (led <= nextLed) {
            return lastQ + (nextQ - lastQ) * (led - lastLed) / (nextLed - lastLed);
        }
        lastLed = nextLed;
        lastQ = nextQ;
    }
    return lastQ + uint32_t(led - lastLed) * PITCH_QUARTERS;
}

// Gets the LEDs a chain lights, at most MAX_LIT, into lit. Returns how many it lights.
static uint8_t litLeds(Lighting& driver, uint8_t chain, uint16_t (&lit)[MAX_LIT]) {
    uint8_t n = 0;
    for (uint16_t led = 0; led < driver.leds(chain); ++led) {
        const CRGB& c = driver.chain(chain)[led];
        if (c.r != 0 || c.g != 0 || c.b != 0) {
            TEST_ASSERT_LESS_THAN_UINT8_MESSAGE(MAX_LIT, n, "a chase lights a few LEDs");
            lit[n++] = led;
        }
    }
    return n;
}

// heights: a chase started on both perimeters in one pass lights LEDs whose heights lie less than
// a pitch apart in every frame where both light one, also while the right runs sideways, and
// lights both top LEDs in the same frame.
static void testHeights() {
    Layer mode = {0, 1};
    heightLighting.current = Lighting::PROFILE_6A;
    LampGroups g = heightLamps.groups(mode);
    at(0);
    g.perimeterLeft.run(Pattern::CHASE, Direction::UP, Color::RED, STRIP_MM_PER_S, Color::BLACK);
    g.perimeterRight.run(Pattern::CHASE, Direction::UP, Color::RED, STRIP_MM_PER_S, Color::BLACK);
    const uint32_t frameMs = Lamps::FRAME_US / US_PER_MS;
    // a run at 125 mm/s climbs 1 mm in 8 ms
    const uint32_t topMs = HEIGHT_TOP_MM * MS_PER_S / STRIP_MM_PER_S;
    uint32_t leftTopMs = 0;
    uint32_t rightTopMs = 0;
    uint16_t left[MAX_LIT];
    uint16_t right[MAX_LIT];
    for (uint32_t ms = frameMs; ms < topMs + GAP_LAMP_MS; ms += frameMs) {
        frameOf(heightLamps, ms);
        const uint8_t nLeft = litLeds(heightLighting, LEFT_CHAIN, left);
        const uint8_t nRight = litLeds(heightLighting, RIGHT_CHAIN, right);
        for (uint8_t a = 0; a < nLeft; ++a) {
            for (uint8_t b = 0; b < nRight; ++b) {
                const uint32_t hLeft = heightOf(HEIGHT_LEFT_KEPT, left[a]);
                const uint32_t hRight = heightOf(HEIGHT_RIGHT, right[b]);
                const uint32_t apart = hLeft > hRight ? hLeft - hRight : hRight - hLeft;
                TEST_ASSERT_LESS_THAN_UINT32_MESSAGE(PITCH_QUARTERS, apart,
                                                     "both heads at the same height");
            }
        }
        if (nLeft > 0 && left[nLeft - 1] == SYNC_LEDS - 1 && leftTopMs == 0) {
            leftTopMs = ms;
        }
        if (nRight > 0 && right[nRight - 1] == SYNC_LEDS - 1 && rightTopMs == 0) {
            rightTopMs = ms;
        }
    }
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(topMs, leftTopMs, "the left head reaches its top LED");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(leftTopMs, rightTopMs, "both heads reach the top together");
}

// Gets the n-th visible LED of a sync perimeter, whose one hidden stretch gap gives.
static uint16_t visibleLed(const uint16_t (&gap)[2], uint16_t n) {
    return n < gap[0] ? n : uint16_t(n + gap[1]);
}

// path-gaps: a chase along the perimeter path lights its lamps one after the other, one per
// GAP_LAMP_MS, up the left's visible LEDs and down the right's, without a pause at either hidden
// stretch.
static void testPathGaps() {
    Layer mode = {0, 1};
    syncLamps.clear();
    syncLighting.current = Lighting::PROFILE_6A;
    LampGroups g = syncLamps.groups(mode);
    TEST_ASSERT_EQUAL_UINT16(SYNC_LEFT_LAMPS + SYNC_RIGHT_LAMPS, g.perimeter.size());
    at(0);
    g.perimeter.run(Pattern::CHASE, Direction::UP, Color::RED, STRIP_MM_PER_S, Color::BLACK);
    for (uint16_t k = 0; k < SYNC_LEFT_LAMPS + SYNC_RIGHT_LAMPS; ++k) {
        frameOf(syncLamps, k * GAP_LAMP_MS + GAP_LAMP_MS / 2);
        const int16_t left = litLed(syncLighting, LEFT_CHAIN);
        const int16_t right = litLed(syncLighting, RIGHT_CHAIN);
        if (k < SYNC_LEFT_LAMPS) {
            TEST_ASSERT_EQUAL_INT16_MESSAGE(visibleLed(SYNC_LEFT_GAPS, k), left,
                                            "up the left without a pause");
            TEST_ASSERT_EQUAL_INT16(NONE_LIT, right);
        } else {
            const uint16_t down = SYNC_RIGHT_LAMPS - 1 - (k - SYNC_LEFT_LAMPS);
            TEST_ASSERT_EQUAL_INT16(NONE_LIT, left);
            TEST_ASSERT_EQUAL_INT16_MESSAGE(visibleLed(SYNC_RIGHT_GAPS, down), right,
                                            "down the right without a pause");
        }
    }
}

// millis-wrap: a blink, a fade and a color lasting 150 ms, started 90 ms before millis() wraps,
// on the first three playfield lamps.
static void testMillisWrap() {
    startMs = uint32_t(0) - WRAP_LEAD_MS;   // millis() gives 0 at 100 ms
    Layer mode = {0, 1};
    LampGroups g = lamps.groups(mode);
    Lamp blinking = g.playfield[0];
    Lamp fading = g.playfield[1];
    Lamp lasting = g.playfield[2];

    fading.set(Color::BLUE);
    frame(0);
    at(10);
    blinking.blink(Color::GREEN, 100, 50, Off::DARK);
    fading.fade(Color::RED, 200);
    lasting.set(Color::RED).lasting(150);

    frame(95);
    expectLamp(0, crgb(Color::GREEN), "blink on before the wrap");
    frame(110);
    expectLamp(0, CRGB(0, 0, 0), "blink off after the wrap");
    expectLamp(1, blend(crgb(Color::BLUE), crgb(Color::RED), ease8InOutCubic(127)),
               "fade half across the wrap");
    expectLamp(2, crgb(Color::RED), "lasting before its end");
    frame(165);
    expectLamp(0, crgb(Color::GREEN), "blink on again after the wrap");
    expectLamp(2, CRGB(0, 0, 0), "lasting after its end");
    frame(210);
    expectLamp(1, crgb(Color::RED), "fade end");
}

// since: a pulse on a lamp and on a strip dated back by half a period, a pulse dated ahead, a
// fade dated back by half its time, and a color dated back with lasting() after it.
static void testSince() {
    Layer mode = {0, 1};
    LampGroups g = lamps.groups(mode);
    Lamp pulsing = g.playfield[0];
    Lamp ahead = g.playfield[1];
    Lamp fading = g.playfield[2];

    at(100);
    pulsing.pulse(Color::BLACK, Color::WHITE, 200).since(startMs);
    g.perimeterLeft.pulse(Color::BLACK, Color::WHITE, 200).since(startMs);
    frame(100);
    expectLamp(0, crgb(Color::WHITE), "pulse at half a period at once");
    expect(scaled(crgb(Color::WHITE), AMBIENT_SCALE), leftLamp(0),
           "strip pulse at half a period at once");
    frame(200);
    expectLamp(0, CRGB(0, 0, 0), "pulse at its period");

    at(300);
    ahead.pulse(Color::BLACK, Color::WHITE, 200).since(startMs + 400);
    frame(300);
    expectLamp(1, CRGB(0, 0, 0), "a start ahead counts as now");
    frame(400);
    expectLamp(1, crgb(Color::WHITE), "pulse half from now");

    fading.set(Color::BLUE);
    frame(500);
    at(510);
    fading.fade(Color::RED, 100).since(startMs + 460);
    frame(510);
    expectLamp(2, blend(crgb(Color::BLUE), crgb(Color::RED), ease8InOutCubic(127)),
               "fade half at once, from the color it began with");
    frame(560);
    expectLamp(2, crgb(Color::RED), "fade end");

    at(700);
    pulsing.set(Color::RED).since(startMs).lasting(50);
    frame(740);
    expectLamp(0, crgb(Color::RED), "dated back, before lasting ends");
    frame(750);
    expectLamp(0, CRGB(0, 0, 0), "dated back, after lasting ends");
}

// one-warning: a mistake repeated across many lamps, groups or points gives one warning with its
// count, and only the lamps and groups without a mistake are kept.
static void testOneWarning() {
    Lamps::Settings groups;
    Lamps::GroupSettings& left = groups.of(Lamps::Group::PERIMETER_LEFT);
    left.chain = 0;
    left.leds = WARN_LEFT_LEDS;
    left.heights = WARN_HEIGHTS;
    left.heightCount = sizeof WARN_HEIGHTS / (2 * sizeof WARN_HEIGHTS[0]);
    Lamps::GroupSettings& lower = groups.of(Lamps::Group::PLAYFIELD_LOWER);
    lower.chain = CHAIN_D;
    lower.leds = WARN_LOWER_LEDS;
    groups.lamps = WARN_LAMPS;
    groups.lampCount = sizeof WARN_LAMPS / sizeof WARN_LAMPS[0];
    groups.lampGroups = WARN_GROUPS;
    groups.lampGroupCount = sizeof WARN_GROUPS / sizeof WARN_GROUPS[0];

    const uint8_t before = warningList.count();
    TEST_ASSERT_TRUE(start(warnLighting, warnLamps, groups));
    const char* const expected[] = {
        "group 0 leaves out 2 heights past its chain or out of order, the first at LED 5",
        "1 playfield lamps have no name, the first is entry 4",
        "1 playfield lamps take the name of an earlier one, the first is z",
        "1 playfield lamps take no LED, the first is u",
        "2 playfield lamps take an LED past their section's LEDs, the first is x",
        "2 playfield lamps take an LED an earlier lamp takes, the first is w",
        "1 named groups have no name, the first is entry 1",
        "1 named groups take the name of an earlier one, the first is g",
        "2 names in named groups name no lamp, the first is q",
    };
    constexpr uint8_t WARNINGS = sizeof expected / sizeof expected[0];
    TEST_ASSERT_EQUAL_UINT8(before + WARNINGS, warningList.count());
    Layer mode = {0, 1};
    TEST_ASSERT_EQUAL_UINT16(1, warnLamps.groups(mode).playfield.size());
    TEST_ASSERT_EQUAL_STRING("z", warnLamps.lampName(0));
    TEST_ASSERT_EQUAL_UINT16(1, warnLamps.lampGroupCount());
    TEST_ASSERT_EQUAL_UINT16(1, warnLamps.range("g", mode).size());
    for (uint8_t i = 0; i < WARNINGS; ++i) {
        WarningEntry e;
        TEST_ASSERT_TRUE(warningList.read(uint8_t(before + i), e));
        TEST_ASSERT_EQUAL_STRING("lamps", e.who);
        TEST_ASSERT_EQUAL_STRING(expected[i], e.text);
        TEST_ASSERT_EQUAL_UINT16(1, e.count);
    }
}

// how many arrays the heap still gives before it refuses, negative for a heap that never refuses
static int32_t heapArrays = -1;
static size_t heapBytes = 0;   // what the arrays took

/// Stands in for the heap of the arrays that the firmware takes with new (std::nothrow), so
/// no-room can let it run out.
void* operator new[](std::size_t bytes, const std::nothrow_t&) noexcept {
    if (heapArrays == 0) {
        return nullptr;
    }
    if (heapArrays > 0) {
        --heapArrays;
    }
    heapBytes += bytes;
    return ::operator new[](bytes);
}

// no-room: the layout on all six chains, with a heap that refuses the first array, then the second
// and so on until the begin() has room for all.
constexpr int32_t MOST_ARRAYS = 100;   // far more than a begin() takes
static Lighting roomLighting;
// what the layout names: p0 to p9 take 3 bytes each with their end, p10 to p12 take 4, the names of
// the group ring 5
constexpr uint16_t ROOM_NAME_BYTES = 10 * 3 + 3 * 4 + 5;
constexpr Lamps::RoomCounts ROOM_COUNTS = {TEST_LEDS[LEFT_CHAIN],
                                           TEST_LEDS[RIGHT_CHAIN],
                                           TEST_LEDS[CEILING_CHAIN],
                                           LAYOUT_LAMPS,
                                           LAYOUT_LAMPS,
                                           ROOM_NAME_BYTES,
                                           1,
                                           RING_LAMPS};

static void testNoRoom() {
    Lamps::Settings groups;
    for (uint8_t c = 0; c < Lighting::CHAINS; ++c) {
        groups.groups[c].chain = c;
        groups.groups[c].leds = TEST_LEDS[c];
    }
    groups.lamps = layoutLamps;
    groups.lampCount = LAYOUT_LAMPS;
    groups.lampGroups = LAYOUT_GROUPS;
    groups.lampGroupCount = 1;
    Lighting::Settings chains;
    TEST_ASSERT_TRUE(Lamps::chainLeds(groups, chains.leds));
    roomLighting.configure(chains);
    roomLighting.begin();

    Layer mode = {0, 1};
    int32_t arrays = 0;
    bool begun = false;
    for (; arrays < MOST_ARRAYS && !begun; ++arrays) {
        Lamps tight(roomLighting);
        tight.configure(groups);
        heapArrays = arrays;
        heapBytes = 0;
        begun = tight.begin();
        heapArrays = -1;
        if (begun) {
            // main.cpp checks the machine config's room with the same sum
            TEST_ASSERT_EQUAL_size_t(Lamps::roomBytes(ROOM_COUNTS), heapBytes);
            break;
        }
        // the start report names the lights by this fault
        TEST_ASSERT_EQUAL_UINT16(1, tight.failed().parts);
        TEST_ASSERT_EQUAL_UINT32(Lighting::NO_ROOM, tight.failed().code);
        LampGroups g = tight.groups(mode);
        TEST_ASSERT_EQUAL_UINT16(0, g.playfield.size());
        TEST_ASSERT_EQUAL_UINT16(0, g.perimeter.size());
        TEST_ASSERT_EQUAL_UINT16(0, g.ambient.size());
        TEST_ASSERT_EQUAL_UINT16(0, tight.range("ring", mode).size());
        TEST_ASSERT_NULL(tight.lampName(0));
        TEST_ASSERT_NULL(tight.lampGroupName(0));
        g.playfield.set(Color::GREEN);
        g.playfield.fade(Color::RED, STEP_MS);
        tight.lamp("p0", mode).set(Color::GREEN);
        g.ambient.set(Color::GREEN);
        g.perimeterLeft.fade(Color::RED, STEP_MS);
        GPT2_CNT = GPT2_CNT + TEST_GAP_US;
        TEST_ASSERT_FALSE(tight.update(GPT2_CNT));
        tight.remove(mode);
        tight.clear();

        // the same lamps, once the heap has room again
        TEST_ASSERT_TRUE(tight.begin());
        TEST_ASSERT_EQUAL_UINT16(0, tight.failed().parts);
        // the driver's fault stands for the lights as well
        roomLighting.faultCode = Lighting::NO_OUTPUT;
        TEST_ASSERT_EQUAL_UINT16(1, tight.failed().parts);
        TEST_ASSERT_EQUAL_UINT32(Lighting::NO_OUTPUT, tight.failed().code);
        roomLighting.faultCode = 0;
        TEST_ASSERT_EQUAL_UINT16(LAYOUT_LAMPS, tight.groups(mode).playfield.size());
        TEST_ASSERT_EQUAL_UINT16(RING_LAMPS, tight.range("ring", mode).size());
        tight.groups(mode).playfield.set(Color::GREEN);
        GPT2_CNT = GPT2_CNT + TEST_GAP_US;
        TEST_ASSERT_TRUE(tight.update(GPT2_CNT));
    }
    TEST_ASSERT_TRUE(begun);
    TEST_ASSERT_GREATER_THAN_INT32(0, arrays);
}

int main() {
    Lamps::Settings layout;
    for (uint8_t c = 0; c < Lighting::CHAINS; ++c) {
        layout.groups[c].chain = c;
        layout.groups[c].leds = TEST_LEDS[c];
    }
    Lamps::Settings spans = layout;
    uint16_t n = 0;
    for (uint8_t c = PLAYFIELD_CHAIN; c < Lighting::CHAINS; ++c) {
        for (uint16_t led = 0; led < TEST_LEDS[c]; ++led, ++n) {
            snprintf(layoutNames[n], sizeof layoutNames[n], "p%u", unsigned(n));
            layoutLamps[n] = {layoutNames[n], Lamps::Group(c), &LED_NUMBERS[led], 1};
        }
    }
    layout.lamps = layoutLamps;
    layout.lampCount = n;
    layout.lampGroups = LAYOUT_GROUPS;
    layout.lampGroupCount = 1;
    spans.lamps = SPAN_LAMP_SETTINGS;
    spans.lampCount = SPAN_LAMPS;
    Lamps::Settings benchGroups;
    benchGroups.of(Lamps::Group::CEILING).chain = PAST_F;
    benchGroups.of(Lamps::Group::PLAYFIELD_LOWER).chain = CHAIN_A;
    benchGroups.of(Lamps::Group::PLAYFIELD_LOWER).leds = BENCH_LEDS;
    benchGroups.lamps = BENCH_LAMPS;
    benchGroups.lampCount = 2;
    benchGroups.of(Lamps::Group::PLAYFIELD_UPPER).chain = CHAIN_A;
    benchGroups.of(Lamps::Group::PLAYFIELD_UPPER).leds = BENCH_LEDS;
    Lamps::Settings shareGroups;
    shareGroups.of(Lamps::Group::PLAYFIELD_LOWER).chain = CHAIN_D;
    shareGroups.of(Lamps::Group::PLAYFIELD_LOWER).leds = SHARE_LEDS;
    shareGroups.lamps = SHARE_LAMPS;
    shareGroups.lampCount = SHARE_LAMP_COUNT;
    Lamps::Settings budgetGroups;
    budgetGroups.of(Lamps::Group::PERIMETER_LEFT) = {LEFT_CHAIN, BUDGET_PERIMETER_LEDS};
    budgetGroups.of(Lamps::Group::PERIMETER_RIGHT) = {RIGHT_CHAIN, BUDGET_PERIMETER_LEDS};
    budgetGroups.of(Lamps::Group::PERIMETER_LEFT).gaps = BUDGET_LEFT_GAPS;
    budgetGroups.of(Lamps::Group::PERIMETER_LEFT).gapCount = 1;
    budgetGroups.of(Lamps::Group::PERIMETER_RIGHT).gaps = BUDGET_RIGHT_GAPS;
    budgetGroups.of(Lamps::Group::PERIMETER_RIGHT).gapCount = 1;
    budgetGroups.of(Lamps::Group::CEILING) = {CEILING_CHAIN, BUDGET_CEILING_LEDS};
    budgetGroups.of(Lamps::Group::PLAYFIELD_LOWER) = {CHAIN_D, BUDGET_PLAYFIELD_LEDS};
    uint16_t budgetLed = 0;
    for (uint16_t i = 0; i < BUDGET_LAMPS; ++i) {
        const uint16_t leds = i < BUDGET_LAMPS_OF_3                       ? 3
                              : i < BUDGET_LAMPS_OF_3 + BUDGET_LAMPS_OF_2 ? 2
                                                                          : 1;
        snprintf(budgetNames[i], sizeof budgetNames[i], "b%u", unsigned(i));
        budgetSettings[i] = {budgetNames[i], Lamps::Group::PLAYFIELD_LOWER, &budgetLeds[budgetLed],
                             leds};
        if (i < BUDGET_FULL_LAMPS) {
            budgetSettings[i].share = 1;
        }
        for (uint16_t k = 0; k < leds; ++k, ++budgetLed) {
            budgetLeds[budgetLed] = budgetLed;
        }
    }
    budgetGroups.lamps = budgetSettings;
    budgetGroups.lampCount = BUDGET_LAMPS;
    Lamps::Settings gapGroups;
    gapGroups.of(Lamps::Group::PERIMETER_RIGHT).chain = CHAIN_B;
    gapGroups.of(Lamps::Group::PERIMETER_RIGHT).leds = GAP_LEDS;
    gapGroups.of(Lamps::Group::PERIMETER_RIGHT).gaps = GAPS;
    gapGroups.of(Lamps::Group::PERIMETER_RIGHT).gapCount = 2;
    Lamps::Settings syncGroups;
    syncGroups.of(Lamps::Group::PERIMETER_LEFT).chain = LEFT_CHAIN;
    syncGroups.of(Lamps::Group::PERIMETER_LEFT).leds = SYNC_LEDS;
    syncGroups.of(Lamps::Group::PERIMETER_LEFT).gaps = SYNC_LEFT_GAPS;
    syncGroups.of(Lamps::Group::PERIMETER_LEFT).gapCount = 1;
    syncGroups.of(Lamps::Group::PERIMETER_RIGHT).chain = RIGHT_CHAIN;
    syncGroups.of(Lamps::Group::PERIMETER_RIGHT).leds = SYNC_LEDS;
    syncGroups.of(Lamps::Group::PERIMETER_RIGHT).gaps = SYNC_RIGHT_GAPS;
    syncGroups.of(Lamps::Group::PERIMETER_RIGHT).gapCount = 1;
    Lamps::Settings heightGroups = syncGroups;
    heightGroups.of(Lamps::Group::PERIMETER_LEFT).heights = HEIGHT_LEFT;
    heightGroups.of(Lamps::Group::PERIMETER_LEFT).heightCount =
        sizeof HEIGHT_LEFT / (2 * sizeof HEIGHT_LEFT[0]);
    heightGroups.of(Lamps::Group::PERIMETER_RIGHT).heights = HEIGHT_RIGHT;
    heightGroups.of(Lamps::Group::PERIMETER_RIGHT).heightCount =
        sizeof HEIGHT_RIGHT / (2 * sizeof HEIGHT_RIGHT[0]);
    Lamps::Settings thinGroups;
    thinGroups.of(Lamps::Group::PLAYFIELD_LOWER).chain = CHAIN_D;
    thinGroups.of(Lamps::Group::PLAYFIELD_LOWER).leds = THIN_LEDS;
    thinGroups.lamps = THIN_LAMPS;
    thinGroups.lampCount = THIN_LAMP_COUNT;
    // the profile that lights every LED of a lamp
    bench.current = Lighting::PROFILE_6A;
    shareLighting.current = Lighting::PROFILE_6A;
    // the layout and the spans place every group, the bench's groups two of them
    if (!start(lighting, lamps, layout) || !start(lighting, spanned, spans) ||
        start(bench, benchLamps, benchGroups) || !start(shareLighting, shareLamps, shareGroups) ||
        !start(budgetLighting, budgetLamps, budgetGroups) ||
        !start(gapLighting, gapLamps, gapGroups) || !start(syncLighting, syncLamps, syncGroups) ||
        !start(heightLighting, heightLamps, heightGroups) ||
        !start(thinLighting, thinLamps, thinGroups)) {
        return 1;
    }
    UNITY_BEGIN();
    RUN_TEST(testEffects);
    RUN_TEST(testOverlap);
    RUN_TEST(testSixModes);
    RUN_TEST(testGroups);
    RUN_TEST(testSeparate);
    RUN_TEST(testSpans);
    RUN_TEST(testLedShares);
    RUN_TEST(testLeds3a);
    RUN_TEST(testAmbientBudget);
    RUN_TEST(testAmbientSteady);
    RUN_TEST(testNames);
    RUN_TEST(testParts);
    RUN_TEST(testRaise);
    RUN_TEST(testChains);
    RUN_TEST(testGaps);
    RUN_TEST(testSync);
    RUN_TEST(testPathGaps);
    RUN_TEST(testHeights);
    RUN_TEST(testMillisWrap);
    RUN_TEST(testSince);
    RUN_TEST(testOneWarning);
    RUN_TEST(testBrightnessHeld);
    RUN_TEST(testNoRoom);
    return UNITY_END();
}
