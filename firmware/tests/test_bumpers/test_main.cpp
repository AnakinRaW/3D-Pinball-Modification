// Tests on the computer whether the bumpers component turns the solenoid driver's hits into the
// hits of the bumpers and lights the lamps of the bumper section. The tests hand it driver events
// made up as the driver publishes them, on lamps whose frames a fake lighting driver keeps.
//
//   hit           each hit of a sensed solenoid gives BUMPER_HIT with its bumper and its time,
//                 counts toward the bumper's hits, and reset() clears them
//   other-events  a hit of a solenoid past the bumpers is taken without an event, and any other
//                 event goes on
//   lamps         each lamp of the section lights alone, the section lights its four lamps, and
//                 a lamp outside 1 to 4 lights nothing
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/bumpers.h"
#include <unity.h>

constexpr uint32_t T_US = 1234567;   // the time of the events
constexpr uint16_t LEDS = 6;         // the four lamps of the section and two others on chain A
constexpr Layer LAYER{1, 10};

static Lighting lighting;
static Lamps lamps(lighting);

const uint16_t LED_1[] = {0};
const uint16_t LED_2[] = {1};
const uint16_t LED_3[] = {2};
const uint16_t LED_4[] = {3};
const uint16_t LED_OTHER[] = {4};
const Lamps::LampSettings LAMPS[] = {
    {"insert_1", Lamps::Group::PLAYFIELD_LOWER, LED_1, 1},
    {"insert_2", Lamps::Group::PLAYFIELD_LOWER, LED_2, 1},
    {"insert_3", Lamps::Group::PLAYFIELD_LOWER, LED_3, 1},
    {"insert_4", Lamps::Group::PLAYFIELD_LOWER, LED_4, 1},
    {"other", Lamps::Group::PLAYFIELD_LOWER, LED_OTHER, 1},
};
const char* const SECTION[] = {"insert_1", "insert_2", "insert_3", "insert_4"};
const Lamps::LampGroupSettings GROUPS[] = {{Bumpers::LAMP_GROUP, SECTION, 4}};

static DriverEvent hitOf(uint8_t solenoid) {
    return {T_US, DriverEventType::SOLENOID_HIT, solenoid, 0};
}

// Gets the LEDs of chain A that light in the next frame.
static uint16_t lit() {
    static uint32_t now = 0;
    now += Lamps::FRAME_US;
    TEST_ASSERT_TRUE(lamps.update(now));
    uint16_t mask = 0;
    for (uint16_t i = 0; i < LEDS; ++i) {
        const CRGB& c = lighting.chain(0)[i];
        mask |= c.r != 0 || c.g != 0 || c.b != 0 ? uint16_t(1U << i) : 0;
    }
    return mask;
}

void setUp() {
    static bool begun = false;
    if (!begun) {
        begun = true;
        Lamps::Settings groups;
        groups.of(Lamps::Group::PLAYFIELD_LOWER).chain = 0;
        groups.of(Lamps::Group::PLAYFIELD_LOWER).leds = LEDS;
        groups.lamps = LAMPS;
        groups.lampCount = sizeof LAMPS / sizeof LAMPS[0];
        groups.lampGroups = GROUPS;
        groups.lampGroupCount = 1;
        Lighting::Settings chains;
        TEST_ASSERT_TRUE(Lamps::chainLeds(groups, chains.leds));
        lighting.configure(chains);
        lamps.configure(groups);
        TEST_ASSERT_TRUE(lighting.begin());
        TEST_ASSERT_TRUE(lamps.begin());
    }
    lamps.clear();
}

void tearDown() {}

static void testHit() {
    Bumpers bumpers(lamps);
    for (uint8_t solenoid = 0; solenoid < Bumpers::BUMPERS; ++solenoid) {
        PinballEvents out;
        TEST_ASSERT_TRUE(bumpers.translate(hitOf(solenoid), out));
        TEST_ASSERT_EQUAL_UINT8(1, out.count);
        TEST_ASSERT_TRUE(out.events[0].type == EventType::BUMPER_HIT);
        TEST_ASSERT_EQUAL_UINT8(solenoid + 1, out.events[0].source);
        TEST_ASSERT_EQUAL_UINT32(T_US, out.events[0].time);
    }
    PinballEvents out;
    TEST_ASSERT_TRUE(bumpers.translate(hitOf(2), out));
    TEST_ASSERT_EQUAL_UINT32(1, bumpers.hits(1));
    TEST_ASSERT_EQUAL_UINT32(1, bumpers.hits(2));
    TEST_ASSERT_EQUAL_UINT32(2, bumpers.hits(3));
    TEST_ASSERT_EQUAL_UINT32(0, bumpers.hits(0));
    TEST_ASSERT_EQUAL_UINT32(0, bumpers.hits(4));
    bumpers.reset();
    TEST_ASSERT_EQUAL_UINT32(0, bumpers.hits(3));
}

static void testOtherEvents() {
    Bumpers bumpers(lamps);
    PinballEvents out;
    TEST_ASSERT_TRUE(bumpers.translate(hitOf(Bumpers::BUMPERS), out));
    TEST_ASSERT_EQUAL_UINT8(0, out.count);
    const DriverEvent toggled{T_US, DriverEventType::TOGGLE_SWITCHED, 0, 1};
    TEST_ASSERT_FALSE(bumpers.translate(toggled, out));
    TEST_ASSERT_EQUAL_UINT8(0, out.count);
}

static void testLamps() {
    Bumpers bumpers(lamps);
    for (uint8_t n = 1; n <= Bumpers::LAMPS; ++n) {
        lamps.clear();
        bumpers.lamp(n, LAYER).set(Color::RED);
        TEST_ASSERT_EQUAL_HEX16(1U << (n - 1), lit());
    }
    lamps.clear();
    bumpers.section(LAYER).set(Color::BLUE);
    TEST_ASSERT_EQUAL_HEX16(0x0F, lit());
    lamps.clear();
    bumpers.lamp(0, LAYER).set(Color::RED);
    bumpers.lamp(Bumpers::LAMPS + 1, LAYER).set(Color::RED);
    TEST_ASSERT_EQUAL_HEX16(0, lit());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testHit);
    RUN_TEST(testOtherEvents);
    RUN_TEST(testLamps);
    return UNITY_END();
}
