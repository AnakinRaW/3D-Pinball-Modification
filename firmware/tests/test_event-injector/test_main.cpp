// Tests on the computer the event injector, through which a computer fakes the machine's sensors,
// with the firmware's event queue and a fake USB port that keeps every line.
//
//   publish    an event line puts the driver event at the present time into the event queue
//   refused    an unknown type, a source past 255, a payload past 32 bits, a missing or a further
//              value each answer "EVENT FAIL" and publish nothing
//   no-queue   an injector whose queue the event queue refused answers that it has none
//   full       events past the injector's queue answer that it is full
//   pull       a pull line hands the named input its pull, and an unknown input, an unknown pull
//   and
//              a driver that refuses answer "EVENT FAIL"
//
// Run: pio test -e computer, which runs in CI as well.

#include "core/clock.h"
#include "core/event-queue.h"
#include "host/event-injector.h"
#include "io/command-input.h"
#include <string>
#include <vector>
#include <unity.h>

constexpr uint32_t NOW_US = 4000000;   // the time at which the computer sends its lines

// A USB port that keeps every answer as lines.
struct FakePort : io::CommandPort {
    std::vector<std::string> lines;

    size_t read(uint8_t*, size_t) override { return 0; }
    bool answer(const uint8_t* head, size_t headBytes, const uint8_t*, size_t) override {
        std::string text(reinterpret_cast<const char*>(head), headBytes);
        TEST_ASSERT_EQUAL_CHAR('\n', text.back());
        text.pop_back();
        lines.push_back(text);
        return true;
    }

    // Gets the last line and forgets every line.
    std::string last() {
        TEST_ASSERT_FALSE(lines.empty());
        const std::string l = lines.back();
        lines.clear();
        return l;
    }
};

// The pull the fake input last took, and whether it takes one.
static InputPull pulled = InputPull::NONE;
static int pulls = 0;
static bool takes = true;

static bool pullFake(InputPull pull) {
    if (!takes) {
        return false;
    }
    pulled = pull;
    pulls = pulls + 1;
    return true;
}

static const EventInjector::Input INPUTS[] = {{"beam", pullFake}, {"sense0", pullFake}};

// The event queue, the port and the injector, begun.
struct Rig {
    EventQueue queue;
    FakePort port;
    EventInjector injector{queue, port, INPUTS, sizeof INPUTS / sizeof INPUTS[0]};
    DriverEvent read[EventInjector::QUEUE_DEPTH + 1] = {};

    Rig() {
        GPT2_CNT = NOW_US;
        TEST_ASSERT_TRUE(injector.begin());
    }

    // Gets the events the queue holds.
    uint32_t events() { return queue.read(read, EventInjector::QUEUE_DEPTH + 1); }
};

void setUp() {
    pulled = InputPull::NONE;
    pulls = 0;
    takes = true;
}
void tearDown() {}

static void testPublish() {
    Rig rig;
    rig.injector.command("EVENT flipperButton 1 1");
    TEST_ASSERT_EQUAL_STRING("EVENT OK", rig.port.last().c_str());
    rig.injector.command("EVENT rotorMoved 0 4294967295");
    TEST_ASSERT_EQUAL_STRING("EVENT OK", rig.port.last().c_str());
    TEST_ASSERT_EQUAL_UINT32(2, rig.events());
    TEST_ASSERT_EQUAL_UINT32(NOW_US, rig.read[0].time);
    TEST_ASSERT_EQUAL(int(DriverEventType::FLIPPER_BUTTON), int(rig.read[0].type));
    TEST_ASSERT_EQUAL_UINT8(1, rig.read[0].source);
    TEST_ASSERT_EQUAL_UINT8(1, payload<DriverEventType::FLIPPER_BUTTON>(rig.read[0]));
    TEST_ASSERT_EQUAL(int(DriverEventType::ROTOR_MOVED), int(rig.read[1].type));
    TEST_ASSERT_EQUAL_UINT32(UINT32_MAX, rig.read[1].payload);
}

static void testRefused() {
    Rig rig;
    const char* lines[] = {
        "EVENT jackpot 0 0",      "EVENT solenoidHit 256 0", "EVENT solenoidHit 0 4294967296",
        "EVENT solenoidHit 0",    "EVENT solenoidHit 0 0 0", "EVENT solenoidHit -1 0",
        "EVENT solenoidHit 0 1x", "EVENT solenoidHitX 0 0",  "EVENT ",
    };
    for (const char* line : lines) {
        rig.injector.command(line);
        const std::string answer = rig.port.last();
        TEST_ASSERT_EQUAL_STRING_LEN_MESSAGE("EVENT FAIL ", answer.c_str(), 11, line);
    }
    TEST_ASSERT_EQUAL_UINT32(0, rig.events());
}

static void testNoQueue() {
    EventQueue queue;
    DriverEvent filler[EventInjector::QUEUE_DEPTH] = {};
    EventQueue::Producer* out = nullptr;
    for (uint8_t i = 0; i < EventQueue::PRODUCERS; ++i) {
        TEST_ASSERT_TRUE(queue.attach(filler, EventInjector::QUEUE_DEPTH, out));
    }
    FakePort port;
    EventInjector injector(queue, port, INPUTS, 1);
    TEST_ASSERT_FALSE(injector.begin());
    injector.command("EVENT ballDrained 0 0");
    TEST_ASSERT_EQUAL_STRING("EVENT FAIL no queue", port.last().c_str());
}

static void testFull() {
    Rig rig;
    for (uint32_t i = 0; i < EventInjector::QUEUE_DEPTH; ++i) {
        rig.injector.command("EVENT ballDrained 0 0");
        TEST_ASSERT_EQUAL_STRING("EVENT OK", rig.port.last().c_str());
    }
    rig.injector.command("EVENT ballDrained 0 0");
    TEST_ASSERT_EQUAL_STRING("EVENT FAIL queue full", rig.port.last().c_str());
    TEST_ASSERT_EQUAL_UINT32(EventInjector::QUEUE_DEPTH, rig.events());
}

static void testPull() {
    Rig rig;
    rig.injector.command("EVENT PULL sense0 up");
    TEST_ASSERT_EQUAL_STRING("EVENT OK", rig.port.last().c_str());
    TEST_ASSERT_EQUAL(int(InputPull::UP), int(pulled));
    rig.injector.command("EVENT PULL beam down");
    TEST_ASSERT_EQUAL_STRING("EVENT OK", rig.port.last().c_str());
    TEST_ASSERT_EQUAL(int(InputPull::DOWN), int(pulled));
    rig.injector.command("EVENT PULL beam off");
    TEST_ASSERT_EQUAL_STRING("EVENT OK", rig.port.last().c_str());
    TEST_ASSERT_EQUAL(int(InputPull::NONE), int(pulled));
    TEST_ASSERT_EQUAL(3, pulls);

    const char* lines[] = {"EVENT PULL door up", "EVENT PULL beam sideways", "EVENT PULL beam",
                           "EVENT PULL be up"};
    for (const char* line : lines) {
        rig.injector.command(line);
        const std::string answer = rig.port.last();
        TEST_ASSERT_EQUAL_STRING_LEN_MESSAGE("EVENT FAIL ", answer.c_str(), 11, line);
    }
    takes = false;
    rig.injector.command("EVENT PULL beam up");
    TEST_ASSERT_EQUAL_STRING("EVENT FAIL the driver refused the pull", rig.port.last().c_str());
    TEST_ASSERT_EQUAL(3, pulls);
    TEST_ASSERT_EQUAL_UINT32(0, rig.events());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testPublish);
    RUN_TEST(testRefused);
    RUN_TEST(testNoQueue);
    RUN_TEST(testFull);
    RUN_TEST(testPull);
    return UNITY_END();
}
