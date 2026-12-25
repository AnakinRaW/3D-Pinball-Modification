// Tests on the computer the live lights, through which a computer plays its colors on the LEDs,
// over the command input on a fake USB port and the fake lighting driver.
//
//   frame    "LIGHTS LIVE" answers with the cap and the LEDs of each chain, and a frame reaches
//            every chain whole, line breaks among its bytes included
//   repeat   the frame goes to the driver again every frame period until the next one comes
//   taken    nothing goes live while something has the lights, and a game that starts takes them
//            back with "LIGHTS END"
//   silence  a computer that sends no frame for SILENCE_US loses the lights, and each frame starts
//            the time anew
//   stop     "LIGHTS STOP" gives the lights back, and a frame still on its way changes nothing
//   refused  a frame of another size changes nothing, its bytes are never read as lines, and an
//            unknown command and a frame without a size answer "LIGHTS FAIL"
//   no-room  an answer without room leaves once the port has it
//   no-leds  a machine without LEDs refuses
//
// Run: pio test -e computer, which runs in CI as well.

#include "core/clock.h"
#include "host/live-lights.h"
#include "io/command-input.h"
#include <Arduino.h>
#include <algorithm>
#include <string>
#include <unity.h>

constexpr uint32_t PASSES = 64;   // more passes than any step of a test needs
constexpr uint16_t LEDS_A = 5;
constexpr uint16_t LEDS_C = 3;
constexpr size_t FRAME_BYTES = size_t(3) * (LEDS_A + LEDS_C);

// The computer's side: the bytes it sent and the answers it got.
struct FakePort : io::CommandPort {
    std::string sent;
    bool room = true;
    std::string received;

    size_t read(uint8_t* to, size_t n) override {
        const size_t k = std::min(n, sent.size());
        sent.copy(reinterpret_cast<char*>(to), k);
        sent.erase(0, k);
        return k;
    }

    bool answer(const uint8_t* head, size_t headBytes, const uint8_t*, size_t) override {
        if (!room) {
            return false;
        }
        received.append(reinterpret_cast<const char*>(head), headBytes);
        return true;
    }

    // Gets the answers since the last call.
    std::string take() {
        std::string out;
        out.swap(received);
        return out;
    }
};

static const char* takenBy = nullptr;   // what has the lights, as the test sets it

static const char* lightsTaken() {
    return takenBy;
}

// The live lights on a driver with LEDs on the chains A and C, reached through the command input.
struct Rig {
    FakePort port;
    Lighting lighting;
    LiveLights live{lighting, port, lightsTaken};
    io::CommandInput input{port};

    explicit Rig(uint16_t ledsA = LEDS_A, uint16_t ledsC = LEDS_C) {
        takenBy = nullptr;
        Lighting::Settings settings;
        settings.leds[0] = ledsA;
        settings.leds[2] = ledsC;
        lighting.configure(settings);
        lighting.begin();
        TEST_ASSERT_TRUE(input.add(LiveLights::PREFIX, live));
    }

    void send(const std::string& bytes) {
        port.sent += bytes;
        for (uint32_t i = 0; i < PASSES; ++i) {
            input.update();
        }
        TEST_ASSERT_EQUAL_UINT32(0, port.sent.size());
    }

    void goLive() {
        send("LIGHTS LIVE\n");
        TEST_ASSERT_TRUE(live.live());
        port.take();
    }

    void pass(uint32_t us) {
        GPT2_CNT += us;
        live.update(nowUs());
    }
};

// Gets a frame whose bytes count up from a first one.
static std::string frame(uint8_t first, size_t bytes = FRAME_BYTES) {
    std::string out;
    for (size_t i = 0; i < bytes; ++i) {
        out += char(first + i);
    }
    return out;
}

static std::string frameLine(size_t bytes = FRAME_BYTES) {
    return "LIGHTS FRAME " + std::to_string(bytes) + "\n";
}

// Checks that the chains hold the frame whose bytes count up from a first one.
static void checkChains(Lighting& lighting, uint8_t first) {
    uint8_t next = first;
    for (const uint8_t c : {0, 2}) {
        for (uint16_t led = 0; led < lighting.leds(c); ++led) {
            const CRGB& color = lighting.chain(c)[led];
            TEST_ASSERT_EQUAL_UINT8(next++, color.r);
            TEST_ASSERT_EQUAL_UINT8(next++, color.g);
            TEST_ASSERT_EQUAL_UINT8(next++, color.b);
        }
    }
}

// Checks that no LED of any chain keeps a color.
static void checkDark(Lighting& lighting) {
    for (uint8_t c = 0; c < Lighting::CHAINS; ++c) {
        for (uint16_t i = 0; i < lighting.leds(c); ++i) {
            TEST_ASSERT_TRUE(lighting.chain(c)[i] == CRGB(0, 0, 0));
        }
    }
}

static void testFrame() {
    Rig rig;
    rig.send("LIGHTS LIVE\n");
    TEST_ASSERT_EQUAL_STRING("LIGHTS READY 2000 5 0 3 0 0 0\n", rig.port.take().c_str());
    // the bytes from 1 on hold a line break
    rig.send(frameLine() + frame(1));
    checkChains(rig.lighting, 1);
    rig.send(frameLine() + frame(100) + frameLine() + frame(200));
    checkChains(rig.lighting, 200);
    TEST_ASSERT_EQUAL_STRING("", rig.port.take().c_str());
}

static void testRepeat() {
    Rig rig;
    TEST_ASSERT_FALSE(rig.live.update(nowUs()));
    TEST_ASSERT_EQUAL_UINT32(0, rig.lighting.shows);
    rig.goLive();
    rig.send(frameLine() + frame(1));
    rig.pass(LiveLights::FRAME_US);
    TEST_ASSERT_EQUAL_UINT32(1, rig.lighting.shows);
    rig.pass(LiveLights::FRAME_US - 1);
    TEST_ASSERT_EQUAL_UINT32(1, rig.lighting.shows);
    rig.pass(1);
    TEST_ASSERT_EQUAL_UINT32(2, rig.lighting.shows);
    checkChains(rig.lighting, 1);
}

static void testTaken() {
    Rig rig;
    takenBy = "a game runs";
    rig.send("LIGHTS LIVE\n");
    TEST_ASSERT_EQUAL_STRING("LIGHTS FAIL a game runs\n", rig.port.take().c_str());
    TEST_ASSERT_FALSE(rig.live.update(nowUs()));
    takenBy = nullptr;
    rig.goLive();
    TEST_ASSERT_TRUE(rig.live.update(nowUs()));
    takenBy = "a game runs";
    TEST_ASSERT_FALSE(rig.live.update(nowUs()));
    TEST_ASSERT_EQUAL_STRING("LIGHTS END a game runs\n", rig.port.take().c_str());
    // the end comes once, and the lights stay with the machine afterwards
    takenBy = nullptr;
    TEST_ASSERT_FALSE(rig.live.update(nowUs()));
    TEST_ASSERT_EQUAL_STRING("", rig.port.take().c_str());
}

static void testSilence() {
    Rig rig;
    rig.goLive();
    rig.pass(LiveLights::SILENCE_US - 1);
    TEST_ASSERT_TRUE(rig.live.live());
    rig.send(frameLine() + frame(1));
    rig.pass(LiveLights::SILENCE_US - 1);
    TEST_ASSERT_TRUE(rig.live.live());
    rig.pass(1);
    TEST_ASSERT_FALSE(rig.live.live());
    TEST_ASSERT_EQUAL_STRING("LIGHTS END no frame came\n", rig.port.take().c_str());
    checkDark(rig.lighting);
}

static void testStop() {
    Rig rig;
    rig.goLive();
    rig.send(frameLine() + frame(1));
    rig.send("LIGHTS STOP\n" + frameLine() + frame(100));
    TEST_ASSERT_FALSE(rig.live.update(nowUs()));
    checkDark(rig.lighting);
    TEST_ASSERT_EQUAL_STRING("", rig.port.take().c_str());
}

static void testRefused() {
    Rig rig;
    rig.goLive();
    rig.send(frameLine() + frame(1));
    // the bytes of the short frame would read as a line that ends the live lights
    const std::string stop = "\nLIGHTS STOP\n";
    rig.send(frameLine(stop.size()) + stop);
    TEST_ASSERT_EQUAL_STRING("LIGHTS FAIL the frame does not fit the chains\n",
                             rig.port.take().c_str());
    TEST_ASSERT_TRUE(rig.live.live());
    checkChains(rig.lighting, 1);
    for (const char* line :
         {"LIGHTS FRAME \n", "LIGHTS FRAME 0\n", "LIGHTS FRAME 12x\n", "LIGHTS FRAME 99999\n"}) {
        rig.send(line);
        TEST_ASSERT_EQUAL_STRING("LIGHTS FAIL no such frame\n", rig.port.take().c_str());
    }
    rig.send("LIGHTS ON\n");
    TEST_ASSERT_EQUAL_STRING("LIGHTS FAIL unknown command\n", rig.port.take().c_str());
    TEST_ASSERT_TRUE(rig.live.live());
}

static void testNoRoom() {
    Rig rig;
    rig.port.room = false;
    rig.send("LIGHTS LIVE\n");
    rig.pass(1);
    TEST_ASSERT_EQUAL_STRING("", rig.port.take().c_str());
    rig.port.room = true;
    rig.pass(1);
    rig.pass(1);
    TEST_ASSERT_EQUAL_STRING("LIGHTS READY 2000 5 0 3 0 0 0\n", rig.port.take().c_str());
}

static void testNoLeds() {
    Rig rig(0, 0);
    rig.send("LIGHTS LIVE\n");
    TEST_ASSERT_EQUAL_STRING("LIGHTS FAIL the machine has no LEDs\n", rig.port.take().c_str());
    TEST_ASSERT_FALSE(rig.live.live());
}

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testFrame);
    RUN_TEST(testRepeat);
    RUN_TEST(testTaken);
    RUN_TEST(testSilence);
    RUN_TEST(testStop);
    RUN_TEST(testRefused);
    RUN_TEST(testNoRoom);
    RUN_TEST(testNoLeds);
    return UNITY_END();
}
