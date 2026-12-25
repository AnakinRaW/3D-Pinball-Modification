// Tests on the bench whether the lighting driver lights the LEDs within its current limits.
//
//   profiles   begin() picks the 6 A profile for a 6 A adapter and the 3 A profile otherwise
//   begin      without configure(), the driver starts on the 3 A profile and no chain
//   counts     lighting.leds sets each chain's LEDs, dark, within its bound, once
//   colors     the LEDs show pure colors and a rainbow, undimmed (asks at the bench)
//   limits     the LEDs step down to the 6 A profile's white limit (asks at the bench)
//   cap        a cap the LEDs exceed dims them by the amount the program computes
//   layout-3a  the whole light layout at the 3 A limits stays under the 3 A cap, in memory
//   layout-6a  the same at 6 A
//   ramp       full white on a long chain without LEDs rises to the cap over three frames, at
//              most a third of the cap a frame, and dark goes out at once
//   blank      the black frame goes out on every chain's pin without configure() or begin()
//
// Wiring: BENCH_LEDS WS2812B on chain A behind the lighting board's level shifter, and the Teensy's
// ground joined to the lighting board's. Chains B to F stay empty, so ramp sends on chain F. A
// bench test lights the LEDs on chain A and asks what they showed. The LEDs hold the asked state
// until the answer comes or the question times out.

#include <Arduino.h>
// FastLED's fl/gfx/colorutils.h turns warnings off twice and back on once, so without
// the push and pop -Wunused-parameter and -Wreturn-type stay off for all code after it.
#pragma GCC diagnostic push
#include <FastLED.h>
#pragma GCC diagnostic pop
#include "components/ambient-budget.h"
#include "drivers/lighting.h"
#include "test-drivers.h"
#include "test-harness.h"

constexpr uint16_t BENCH_LEDS = 3;   // the LEDs on chain A at the bench

// a cap that the bench LEDs at full white exceed, so the driver has to dim them
constexpr uint32_t BENCH_CAP_MA = 40;
// design.md, Light layout: the LEDs planned on chains A to F
constexpr uint16_t LAYOUT_LEDS[Lighting::CHAINS] = {79, 79, 28, 26, 20, 12};
constexpr uint16_t LAYOUT_ROOM = 79;      // the longest of them, a perimeter
constexpr uint8_t PERIMETER_CHAINS = 2;   // A and B
constexpr uint8_t CEILING_CHAIN = 3;      // D
// config.yml: the hidden stretch of each perimeter, its first LED and its count
constexpr uint16_t HIDDEN[PERIMETER_CHAINS][2] = {{43, 19}, {50, 15}};
// config.yml: the playfield's lamps of several LEDs. Every other LED is a lamp by itself.
struct LayoutLamp {
    uint8_t chain;
    uint8_t first;
    uint8_t leds;
    bool full;   // whether each LED shows the full color, by led_shares
};
constexpr LayoutLamp LAYOUT_LAMPS[] = {
    {2, 2, 2, false},  {2, 4, 3, true},  {2, 7, 2, false},  {2, 9, 2, false},  {2, 11, 2, false},
    {2, 13, 2, false}, {2, 15, 3, true}, {2, 18, 2, false}, {2, 20, 2, false}, {2, 22, 2, false},
    {2, 24, 2, false}, {4, 0, 3, false}, {4, 4, 3, false},  {4, 7, 3, false},  {4, 10, 3, false},
    {5, 3, 2, false},  {5, 5, 2, false}, {5, 7, 2, false},  {5, 10, 2, false}};
constexpr uint8_t THINNED_LEDS = 3;   // lamps.md: a lamp of so many lights every second at 3 A
constexpr uint32_t HOLD_MS = 2000;
// counts: a chain asked for more LEDs than the bound allows
constexpr uint16_t ABOVE_BOUND_LEDS = Lighting::MAX_CHAIN_LEDS + 1;
constexpr uint32_t ASK_TIMEOUT_MS = 60000;
constexpr uint8_t RAMP_CHAIN = 5;     // chain F, where no LED is wired
constexpr uint32_t FRAME_MS = 10;     // lamps.md: the frame period
constexpr uint32_t SEND_TRIES = 10;   // shows tried a millisecond apart while a frame goes out
// blank: the chains' pins and how long the black frame of the longest chains takes at most
constexpr uint8_t CHAIN_PINS[Lighting::CHAINS] = {32, 6, 7, 8, 9, 10};   // pin-assignment.md
constexpr uint32_t ALT_FLEXIO2 = 4;   // RM IOMUXC, SW_MUX_CTL_PAD_GPIO_B0 and B1: ALT4 is FlexIO2
constexpr uint32_t MUX_MODE = 0x0F;   // RM IOMUXC, SW_MUX_CTL_PAD: the pad's mode in bits 0 to 3
constexpr uint32_t BLANK_MS = 10;     // longer than MAX_CHAIN_LEDS LEDs and the zero words after
constexpr uint8_t HUE_STEP = 256 / BENCH_LEDS;   // one color per LED, spread over the color wheel
// the longest each test takes: its holds and its question with room to spare
constexpr uint32_t TEENSY_LIMIT_S = 10;
constexpr uint32_t ASK_LIMIT_S = 90;

// one driver without chains for each config begin() is tried with in profiles
struct ProfileCase {
    bool set;
    int32_t adapterA;
    bool sixA;
};
constexpr ProfileCase PROFILE_CASES[] = {
    {false, 0, false}, {true, 2, false}, {true, 3, false},
    {true, 5, false},  {true, 6, true},  {true, 7, true},
};
constexpr uint8_t PROFILE_CASE_COUNT = sizeof(PROFILE_CASES) / sizeof(PROFILE_CASES[0]);
static Lighting probes[PROFILE_CASE_COUNT];

using test::lighting;
static Lighting fresh;   // begin: never configured
// counts and ramp: a further driver with the longest chain on chain F, where no LED is wired. The
// programs' driver keeps the bench's few LEDs on chain A from its first start, and their whole draw
// stays under a third of the cap. A driver keeps its frame on the heap from its first start, so the
// two tests share this driver and its frame.
static Lighting longChain;
static CRGB layout[Lighting::CHAINS][LAYOUT_ROOM];

// Asks a person and waits for y or n. The LEDs keep what they show meanwhile.
static void ask(const char* question) {
    switch (test::ask(question, ASK_TIMEOUT_MS)) {
    case test::Answer::YES:
        test::pass();
        break;
    case test::Answer::NO:
        test::fail("n", "y");
        break;
    case test::Answer::NONE:
        test::skip("no answer");
        break;
    }
}

// Starts the bench driver with the bench's LEDs on chain A. Every call adds chain A to FastLED
// again, since another program's driver may have taken its pin since. Reports a failure and
// returns false where begin() fails.
static bool begun() {
    Lighting::Settings bench;
    bench.leds[0] = BENCH_LEDS;
    lighting.configure(bench);
    if (!lighting.begin()) {
        test::fail("begin() false", "begin() true");
        return false;
    }
    return true;
}

static bool sameProfile(const Profile& a, const Profile& b) {
    return a.perimeterStep == b.perimeterStep && a.ambientWhite == b.ambientWhite &&
           a.fewerLampLeds == b.fewerLampLeds && a.playfieldMax == b.playfieldMax &&
           a.capMa == b.capMa;
}

static void fillBench(const CRGB& color) {
    fill_solid(lighting.chain(0), BENCH_LEDS, color);
}

// Shows a frame and holds it. Reports a failure and returns false when show() refused it or the
// cap dimmed it.
static bool showUnlimited(const char* what) {
    if (!lighting.show()) {
        test::fail("show() false", "show() true");
        return false;
    }
    if (lighting.brightness() != 255) {
        char seen[64];
        snprintf(seen, sizeof seen, "%s dimmed to %u", what, lighting.brightness());
        test::fail(seen, "no dimming");
        return false;
    }
    delay(HOLD_MS);
    return true;
}

// What FastLED's power model charges for a set of chains at full brightness, split as
// calculate_max_brightness_for_power_mW() splits it: every LED's dark draw, which no brightness
// changes, and the part the brightness scales.
struct Demand {
    uint32_t fixedMw;
    uint32_t scaledMw;
};

static Demand demandOf(CRGB* const* chains, const uint16_t* counts, uint8_t n) {
    Demand demand = {0, 0};
    const uint32_t darkMw = FastLED.getPowerModel().dark_mW;
    for (uint8_t i = 0; i < n; ++i) {
        const fl::span<const CRGB> leds(chains[i], counts[i]);
        const uint32_t unscaledMw = calculate_unscaled_power_mW(leds);
        const uint32_t chainDarkMw = darkMw * counts[i];
        demand.fixedMw += chainDarkMw;
        demand.scaledMw += unscaledMw > chainDarkMw ? unscaledMw - chainDarkMw : 0;
    }
    return demand;
}

static uint32_t demandMw(const Demand& demand, uint8_t brightness) {
    return demand.fixedMw + scale_power_for_brightness(demand.scaledMw, brightness);
}

// The brightness a demand gets under a cap, as power_mgt.cpp.hpp works it out with FastLED's
// linear power response.
static uint8_t limitedBrightness(const Demand& demand, uint32_t capMw) {
    if (demandMw(demand, 255) <= capMw) {
        return 255;
    }
    if (demand.scaledMw == 0 || capMw <= demand.fixedMw) {
        return 0;
    }
    uint8_t brightness = uint8_t(power_ratio_of_255(capMw - demand.fixedMw, demand.scaledMw));
    while (brightness > 0 && demandMw(demand, brightness) > capMw) {
        --brightness;
    }
    return brightness;
}

// profiles: begin() selects the 6 A profile for an adapter of 6 A and the 3 A profile for
// anything less, the default and values outside the range included.
static void testProfiles() {
    for (uint8_t i = 0; i < PROFILE_CASE_COUNT; ++i) {
        const ProfileCase& pc = PROFILE_CASES[i];
        if (pc.set) {
            Lighting::Settings settings;
            settings.adapterA = uint8_t(pc.adapterA);
            probes[i].configure(settings);
        }
        char seen[64];
        if (!probes[i].begin()) {
            snprintf(seen, sizeof seen, "begin() false at %ld A", pc.adapterA);
            test::fail(seen, "begin() true");
            return;
        }
        const Profile& wanted = pc.sixA ? Lighting::PROFILE_6A : Lighting::PROFILE_3A;
        if (!sameProfile(probes[i].profile(), wanted)) {
            if (pc.set) {
                snprintf(seen, sizeof seen, "cap %lu mA at %ld A", probes[i].profile().capMa,
                         pc.adapterA);
            } else {
                snprintf(seen, sizeof seen, "cap %lu mA without the key",
                         probes[i].profile().capMa);
            }
            test::fail(seen, pc.sixA ? "the 6 A profile" : "the 3 A profile");
            return;
        }
    }
    test::pass();
}

// begin: without configure(), the driver starts on the 3 A profile with no chain, hands FastLED
// the strip's power model and refuses to show.
static void testBegin() {
    if (!fresh.begin()) {
        test::fail("begin() false", "begin() true");
        return;
    }
    if (!sameProfile(fresh.profile(), Lighting::PROFILE_3A)) {
        test::fail("another profile", "the 3 A profile");
        return;
    }
    const PowerModelRGB model = FastLED.getPowerModel();
    if (model.red_mW != Lighting::RED_MW || model.green_mW != Lighting::GREEN_MW ||
        model.blue_mW != Lighting::BLUE_MW || model.dark_mW != Lighting::DARK_MW) {
        char seen[64];
        snprintf(seen, sizeof seen, "power model %u %u %u %u mW", model.red_mW, model.green_mW,
                 model.blue_mW, model.dark_mW);
        test::fail(seen, "28 31 31 3 mW");
        return;
    }
    for (uint8_t c = 0; c < Lighting::CHAINS; ++c) {
        if (fresh.leds(c) != 0 || fresh.chain(c) != nullptr) {
            char seen[48];
            snprintf(seen, sizeof seen, "chain %u with %u LEDs", c, fresh.leds(c));
            test::fail(seen, "no LEDs on any chain");
            return;
        }
    }
    if (fresh.chain(Lighting::CHAINS) != nullptr || fresh.leds(Lighting::CHAINS) != 0) {
        test::fail("a chain past F", "nullptr and no LEDs");
        return;
    }
    if (fresh.show()) {
        test::fail("show() true without LEDs", "show() false");
        return;
    }
    test::pass();
}

// counts: chain F configured above the bound holds the bound's LEDs, all dark, and the other
// chains hold none. The colors may draw the cap less the dark draw of those LEDs. A second
// configure() and begin() keep the chains of the first. Nothing is shown.
static void testCounts() {
    Lighting::Settings settings;
    settings.leds[RAMP_CHAIN] = ABOVE_BOUND_LEDS;
    longChain.configure(settings);
    if (!longChain.begin()) {
        test::fail("begin() false", "begin() true");
        return;
    }
    char seen[64];
    char wanted[48];
    if (longChain.leds(RAMP_CHAIN) != Lighting::MAX_CHAIN_LEDS ||
        longChain.chain(RAMP_CHAIN) == nullptr) {
        snprintf(seen, sizeof seen, "%u LEDs on chain F", longChain.leds(RAMP_CHAIN));
        snprintf(wanted, sizeof wanted, "the bound's %u", Lighting::MAX_CHAIN_LEDS);
        test::fail(seen, wanted);
        return;
    }
    for (uint16_t i = 0; i < longChain.leds(RAMP_CHAIN); ++i) {
        if (longChain.chain(RAMP_CHAIN)[i] != CRGB(CRGB::Black)) {
            snprintf(seen, sizeof seen, "LED %u not dark", i);
            test::fail(seen, "every LED dark");
            return;
        }
    }
    const uint32_t roomMw =
        Lighting::PROFILE_3A.capMa * Lighting::VOLTS - Lighting::MAX_CHAIN_LEDS * Lighting::DARK_MW;
    if (longChain.colorRoomMw() != roomMw) {
        snprintf(seen, sizeof seen, "%lu mW for the colors", longChain.colorRoomMw());
        snprintf(wanted, sizeof wanted, "%lu mW", roomMw);
        test::fail(seen, wanted);
        return;
    }
    for (uint8_t c = 0; c < Lighting::CHAINS; ++c) {
        if (c != RAMP_CHAIN && (longChain.leds(c) != 0 || longChain.chain(c) != nullptr)) {
            snprintf(seen, sizeof seen, "chain %u with %u LEDs", c, longChain.leds(c));
            test::fail(seen, "no LEDs");
            return;
        }
    }
    settings.leds[RAMP_CHAIN] = BENCH_LEDS;
    longChain.configure(settings);
    if (!longChain.begin() || longChain.leds(RAMP_CHAIN) != Lighting::MAX_CHAIN_LEDS) {
        snprintf(seen, sizeof seen, "%u LEDs after the second begin()", longChain.leds(RAMP_CHAIN));
        snprintf(wanted, sizeof wanted, "the first begin()'s %u", Lighting::MAX_CHAIN_LEDS);
        test::fail(seen, wanted);
        return;
    }
    test::pass();
}

// colors: the bench LEDs show red, green, blue and white at full value, then colors of the
// rainbow, and the cap dims none of them.
static void testColors() {
    if (!begun()) {
        return;
    }
    const CRGB colors[] = {CRGB::Red, CRGB::Green, CRGB::Blue, CRGB::White};
    const char* names[] = {"red", "green", "blue", "white"};
    for (uint8_t i = 0; i < 4; ++i) {
        fillBench(colors[i]);
        if (!showUnlimited(names[i])) {
            return;
        }
    }
    fill_rainbow(lighting.chain(0), BENCH_LEDS, 0, HUE_STEP);
    lighting.show();
    ask("Did all LEDs show red, green, blue and white in turn, and do they now show "
        "different colors of the rainbow?");
}

// limits: white at the profile's playfield brightness, then at the brightness the 6 A profile
// allows a white ambient LED, then the perimeter pattern of the driver's 3 A profile at it.
static void testLimits() {
    if (!begun()) {
        return;
    }
    const Profile& p = lighting.profile();
    const uint8_t ambientWhite = Lighting::PROFILE_6A.ambientWhite;
    fillBench(CRGB(CRGB::White).nscale8(p.playfieldMax));
    if (!showUnlimited("the playfield brightness")) {
        return;
    }
    fillBench(CRGB(CRGB::White).nscale8(ambientWhite));
    if (!showUnlimited("the ambient brightness")) {
        return;
    }
    CRGB* leds = lighting.chain(0);
    for (uint16_t i = 0; i < BENCH_LEDS; ++i) {
        leds[i] = i % p.perimeterStep == 0 ? CRGB(CRGB::White).nscale8(ambientWhite) : CRGB::Black;
    }
    lighting.show();
    Serial.printf("the profile: playfield %u, ambient %u of 255, perimeter step %u\n",
                  p.playfieldMax, ambientWhite, p.perimeterStep);
    ask("Did the white LEDs step down to under half their brightness, and do now only "
        "the first and the third light?");
}

// cap: under the profile's cap the bench LEDs at full white keep their brightness. Under a cap
// they exceed, the driver's brightness is the one the program's sum gives, and the LEDs' draw at
// it stays inside that cap. Nothing is shown.
static void testCap() {
    if (!begun()) {
        return;
    }
    char seen[80];
    char wanted[48];
    CRGB white[BENCH_LEDS];
    fill_solid(white, BENCH_LEDS, CRGB::White);
    const uint8_t underProfile =
        Lighting::brightnessUnder(white, BENCH_LEDS, lighting.profile().capMa);
    if (underProfile != 255) {
        snprintf(seen, sizeof seen, "brightness %u under %lu mA", underProfile,
                 lighting.profile().capMa);
        test::fail(seen, "255");
        return;
    }
    const uint32_t capMw = BENCH_CAP_MA * Lighting::VOLTS;
    CRGB* const chains[] = {white};
    const uint16_t counts[] = {BENCH_LEDS};
    const Demand demand = demandOf(chains, counts, 1);
    const uint8_t sum = limitedBrightness(demand, capMw);
    const uint8_t live = Lighting::brightnessUnder(white, BENCH_LEDS, BENCH_CAP_MA);
    Serial.printf("the bench LEDs under %lu mA: brightness %u, %lu mW of %lu mW\n", BENCH_CAP_MA,
                  live, demandMw(demand, live), capMw);
    if (live == 255) {
        test::fail("no dimming", "dimming");
        return;
    }
    if (live != sum) {
        snprintf(seen, sizeof seen, "brightness %u", live);
        snprintf(wanted, sizeof wanted, "%u from the program's sum", sum);
        test::fail(seen, wanted);
        return;
    }
    if (demandMw(demand, live) > capMw) {
        snprintf(seen, sizeof seen, "%lu mW", demandMw(demand, live));
        snprintf(wanted, sizeof wanted, "at most %lu mW", capMw);
        test::fail(seen, wanted);
        return;
    }
    test::pass();
}

// Gets whether a chain of the layout is an ambient strip.
static bool ambientChain(uint8_t c) {
    return c < PERIMETER_CHAINS || c == CEILING_CHAIN;
}

// Gets whether an LED of an ambient strip lights: every one of the ceiling, and of a perimeter
// every perimeterStep-th visible one.
static bool ambientLit(const Profile& p, uint8_t c, uint16_t i) {
    if (c >= PERIMETER_CHAINS) {
        return true;
    }
    const uint16_t first = HIDDEN[c][0];
    const uint16_t behind = first + HIDDEN[c][1];
    if (i >= first && i < behind) {
        return false;
    }
    return (i < first ? i : i - HIDDEN[c][1]) % p.perimeterStep == 0;
}

// Gets the scale of a playfield LED of the layout at the playfield brightness, as the lamps
// component gives it: its share of its lamp's color, rounded, or 0 where the profile leaves it
// dark.
static uint8_t playfieldScale(const Profile& p, uint8_t c, uint16_t i) {
    for (const LayoutLamp& l : LAYOUT_LAMPS) {
        if (l.chain != c || i < l.first || i >= l.first + l.leds) {
            continue;
        }
        const uint8_t step = p.fewerLampLeds && l.leds >= THINNED_LEDS ? 2 : 1;
        if ((i - l.first) % step != 0) {
            return 0;
        }
        const uint8_t lit = (l.leds + step - 1) / step;
        return l.full ? p.playfieldMax : uint8_t(float(p.playfieldMax) / float(lit) + 0.5f);
    }
    return p.playfieldMax;
}

// Gets the brightness the lamps component gives the ambient lights of the layout, all of them in
// white beside a playfield in full white.
static uint8_t ambientWhite(const Profile& p) {
    constexpr ambient::LedDraw LED = {Lighting::RED_MW, Lighting::GREEN_MW, Lighting::BLUE_MW};
    uint32_t leds = 0;
    uint32_t lit = 0;
    uint32_t steps = 0;
    for (uint8_t c = 0; c < Lighting::CHAINS; ++c) {
        leds += LAYOUT_LEDS[c];
        for (uint16_t i = 0; i < LAYOUT_LEDS[c]; ++i) {
            if (ambientChain(c)) {
                lit += ambientLit(p, c, i) ? 1 : 0;
            } else {
                steps += playfieldScale(p, c, i);
            }
        }
    }
    const uint32_t playfieldMw = (steps * LED.whiteMw() + ambient::FULL - 1) / ambient::FULL;
    const uint32_t roomMw = p.capMa * Lighting::VOLTS - leds * Lighting::DARK_MW - playfieldMw;
    const uint8_t all = ambient::brightness(roomMw, lit * LED.whiteMw());
    return all < p.ambientWhite ? all : p.ambientWhite;
}

// layout: the whole light layout at full white, each playfield LED at its share of its lamp's color
// and the ambient lights at what the cap leaves them, stays under the profile's cap in FastLED's
// sum, so the driver dims nothing.
static void testLayout(const Profile& p) {
    const uint8_t white = ambientWhite(p);
    CRGB* chains[Lighting::CHAINS];
    for (uint8_t c = 0; c < Lighting::CHAINS; ++c) {
        chains[c] = layout[c];
        for (uint16_t i = 0; i < LAYOUT_LEDS[c]; ++i) {
            const uint8_t scale = !ambientChain(c)      ? playfieldScale(p, c, i)
                                  : ambientLit(p, c, i) ? white
                                                        : 0;
            layout[c][i] = CRGB(CRGB::White).nscale8_video(scale);
        }
    }
    const Demand demand = demandOf(chains, LAYOUT_LEDS, Lighting::CHAINS);
    const uint32_t capMw = p.capMa * Lighting::VOLTS;
    const uint32_t fullMw = demandMw(demand, 255);
    Serial.printf("the layout: %lu mA at 5 V, of which %lu mA fixed, under a cap of %lu mA\n",
                  fullMw / Lighting::VOLTS, demand.fixedMw / Lighting::VOLTS, p.capMa);
    if (fullMw > capMw) {
        char seen[64];
        char wanted[32];
        snprintf(seen, sizeof seen, "%lu mA, dimmed to %u", fullMw / Lighting::VOLTS,
                 limitedBrightness(demand, capMw));
        snprintf(wanted, sizeof wanted, "at most %lu mA", p.capMa);
        test::fail(seen, wanted);
        return;
    }
    test::pass();
}

static void testLayout3a() {
    testLayout(Lighting::PROFILE_3A);
}

static void testLayout6a() {
    testLayout(Lighting::PROFILE_6A);
}

// Shows the next frame once the last has gone out. Reports a failure and returns false where
// show() keeps refusing.
static bool showRamped() {
    delay(FRAME_MS);
    for (uint32_t i = 0; i < SEND_TRIES; ++i) {
        if (longChain.show()) {
            return true;
        }
        delay(1);
    }
    test::fail("show() false", "show() true");
    return false;
}

// ramp: the longest chain on chain F, where no LED is wired, goes from dark to full white. Each
// frame draws at most a third of the cap more than the last, stays under the cap, and the third
// frame reaches the brightness the cap alone gives. A dark frame after it goes out at once.
static void testRamp() {
    Lighting::Settings settings;
    settings.leds[RAMP_CHAIN] = Lighting::MAX_CHAIN_LEDS;
    longChain.configure(settings);
    if (!longChain.begin()) {
        test::fail("begin() false", "begin() true");
        return;
    }
    char seen[80];
    char wanted[64];
    CRGB* leds = longChain.chain(RAMP_CHAIN);
    const uint16_t counts[] = {Lighting::MAX_CHAIN_LEDS};
    CRGB* const chains[] = {leds};
    const uint32_t darkMw = demandOf(chains, counts, 1).fixedMw;
    if (longChain.drawMw() != darkMw) {
        snprintf(seen, sizeof seen, "%lu mW after begin()", longChain.drawMw());
        snprintf(wanted, sizeof wanted, "the dark LEDs' %lu mW", darkMw);
        test::fail(seen, wanted);
        return;
    }
    fill_solid(leds, Lighting::MAX_CHAIN_LEDS, CRGB::White);
    const Demand white = demandOf(chains, counts, 1);
    const uint32_t capMw = longChain.profile().capMa * Lighting::VOLTS;
    const uint32_t stepMw = capMw / Lighting::RAMP_FRAMES;
    const uint8_t steady = limitedBrightness(white, capMw);
    uint32_t lastMw = darkMw;
    for (uint8_t frame = 1; frame <= Lighting::RAMP_FRAMES; ++frame) {
        if (!showRamped()) {
            return;
        }
        const uint32_t drawMw = demandMw(white, longChain.brightness());
        Serial.printf("frame %u: brightness %u of %u, %lu mW, %lu mW more than the last\n", frame,
                      longChain.brightness(), steady, drawMw, drawMw - lastMw);
        if (drawMw != longChain.drawMw()) {
            snprintf(seen, sizeof seen, "drawMw() %lu mW at frame %u", longChain.drawMw(), frame);
            snprintf(wanted, sizeof wanted, "%lu mW from the program's sum", drawMw);
            test::fail(seen, wanted);
            return;
        }
        if (drawMw > lastMw + stepMw || drawMw > capMw) {
            snprintf(seen, sizeof seen, "%lu mW after %lu mW at frame %u", drawMw, lastMw, frame);
            snprintf(wanted, sizeof wanted, "a rise of at most %lu mW, at most %lu mW", stepMw,
                     capMw);
            test::fail(seen, wanted);
            return;
        }
        const bool last = frame == Lighting::RAMP_FRAMES;
        if (last ? longChain.brightness() != steady : longChain.brightness() >= steady) {
            snprintf(seen, sizeof seen, "brightness %u at frame %u", longChain.brightness(), frame);
            snprintf(wanted, sizeof wanted, "%s %u", last ? "the cap's" : "under the cap's",
                     steady);
            test::fail(seen, wanted);
            return;
        }
        lastMw = drawMw;
    }
    fill_solid(leds, Lighting::MAX_CHAIN_LEDS, CRGB::Black);
    if (!showRamped()) {
        return;
    }
    if (longChain.brightness() != 255 || longChain.drawMw() != darkMw) {
        snprintf(seen, sizeof seen, "brightness %u, %lu mW", longChain.brightness(),
                 longChain.drawMw());
        snprintf(wanted, sizeof wanted, "brightness 255, %lu mW", darkMw);
        test::fail(seen, wanted);
        return;
    }
    test::pass();
}

// blank: blank() starts the black frame at once without configure() or begin(). The output is
// busy while it goes out, every chain's pin is FlexIO2's, and the output is free again after it.
static void testBlank() {
    static Ws2812Flexio2 probe;   // never begun, it reads the busy state every output shares
    delay(BLANK_MS);
    const bool started = Lighting::blank();
    const bool during = probe.busy();
    uint8_t taken = 0;
    for (const uint8_t pin : CHAIN_PINS) {
        taken += (*portConfigRegister(pin) & MUX_MODE) == ALT_FLEXIO2 ? 1 : 0;
    }
    delay(BLANK_MS);
    const bool after = probe.busy();
    if (!started || !during || taken != Lighting::CHAINS || after) {
        char seen[64];
        snprintf(seen, sizeof seen, "blank %d, busy %d, %u pins FlexIO2's, busy %d", started,
                 during, taken, after);
        test::fail(seen, "blank 1, busy 1, 6 pins FlexIO2's, busy 0");
        return;
    }
    test::pass();
}

static const Test TESTS[] = {
    {"lighting.profiles", RunsOn::TEENSY, TEENSY_LIMIT_S, TEENSY_LIMIT_S, testProfiles, nullptr},
    {"lighting.begin", RunsOn::TEENSY, TEENSY_LIMIT_S, TEENSY_LIMIT_S, testBegin, nullptr},
    {"lighting.counts", RunsOn::TEENSY, TEENSY_LIMIT_S, TEENSY_LIMIT_S, testCounts, nullptr},
    {"lighting.colors", RunsOn::BENCH, ASK_LIMIT_S, ASK_LIMIT_S, testColors, nullptr},
    {"lighting.limits", RunsOn::BENCH, ASK_LIMIT_S, ASK_LIMIT_S, testLimits, nullptr},
    {"lighting.cap", RunsOn::TEENSY, TEENSY_LIMIT_S, TEENSY_LIMIT_S, testCap, nullptr},
    {"lighting.layout-3a", RunsOn::TEENSY, TEENSY_LIMIT_S, TEENSY_LIMIT_S, testLayout3a, nullptr},
    {"lighting.layout-6a", RunsOn::TEENSY, TEENSY_LIMIT_S, TEENSY_LIMIT_S, testLayout6a, nullptr},
    {"lighting.ramp", RunsOn::TEENSY, TEENSY_LIMIT_S, TEENSY_LIMIT_S, testRamp, nullptr},
    {"lighting.blank", RunsOn::TEENSY, TEENSY_LIMIT_S, TEENSY_LIMIT_S, testBlank, nullptr},
};

extern const Program LIGHTING = {TESTS, sizeof TESTS / sizeof TESTS[0]};
