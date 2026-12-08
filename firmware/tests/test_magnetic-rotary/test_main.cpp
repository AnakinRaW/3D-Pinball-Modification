// Tests on the computer whether the magnetic rotary sensor driver turns the AS5600's angles into
// the rod's position and its events. A fake I²C bus stands in for the bus on Wire, holds the
// registers begin() reads, and a test ends each later read with the angle it wants. A fake
// IntervalTimer stands in for the driver tick's, and the tests step it one tick at a time.
//
//   start        begin() reads the magnet's flags and gain, takes the first angle as position 0
//                and asks for a read every tick
//   step         steps of every size up to half a turn, across the angle's wrap, add up to the
//                position without drift, also across the position's wrap
//   events       ROTOR_MOVED once the position lies DEAD_STEPS from the last one published, and
//                ROTOR_STOPPED after STILL_READS reads within DEAD_STEPS
//   full-queue   a turn while nobody reads the queue ends with an event that carries position()
//   no-magnet    without a magnet the driver reads on and reports nothing
//   failed-read  failed reads report the sensor failed after FAIL_MS, also across the wrap of
//                nowUs(), and a working read recovers it
//   missing      an AS5600 silent at begin() fails begin() and counts as failed at once, until
//                the next start
//   refusals     a full driver tick and a full event queue fail begin(), and the driver then
//                answers with empty data and no fault
//   log-line     each reason begin() fails for and each state of the magnet gives its line in the
//                log
//   watch-magnet while watched, STATUS and AGC are read every MAGNET_READS angle reads, magnet()
//                gives them, the next tick points the AS5600 back at its angle, and an angle read
//                that ends meanwhile is ignored
//
// Run: pio test -e computer, which runs in CI as well.

#include "drivers/magnetic-rotary.h"
#include "logging/logger.h"
#include <string>
#include <unity.h>

using Rotary = MagneticRotaryDriver;

constexpr uint8_t STATUS = 0x0B;      // AS5600 register map
constexpr uint8_t RAW_ANGLE = 0x0C;   // AS5600 register map, the high byte
constexpr uint8_t AGC = 0x1A;         // AS5600 register map
constexpr uint8_t MD = 0x20;          // STATUS: a magnet is there
constexpr uint8_t ML = 0x10;          // STATUS: the magnet is too weak
constexpr uint8_t MH = 0x08;          // STATUS: the magnet is too strong
constexpr uint8_t MID_GAIN = 64;      // the middle of the 3.3 V mode's gain range
constexpr uint8_t BYTE_BITS = 8;
constexpr uint8_t NOISE_BITS = 0xF0;    // the high byte's upper bits, which RAW ANGLE leaves open
constexpr uint32_t NO_ANSWER = 0x400;   // RM LPI2C, MSR: NDF
constexpr uint32_t HELD_LOW = 0x2000;   // RM LPI2C, MSR: PLTF
constexpr uint32_t READ_US = DriverTick::PERIOD_US;
constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t T0_US = 5000000;   // the time of begin()
constexpr uint32_t EVENTS = 32;
constexpr uint32_t TICKS = 40;   // start: the ticks stepped
constexpr int32_t HALF_TURN = Rotary::STEPS / 2;
constexpr uint32_t LONG_READS = 2200000;   // step: past 2^32 steps at the largest step
constexpr uint16_t FIRST_ANGLE = 4000;     // step: near the top of a turn, so it wraps at once
constexpr uint32_t TURN_READS = 20;        // full-queue: reads of a turn, more than the queue

// a rotary driver on a queue, a driver tick and a bus that only this test uses
struct Rig {
    io::I2cBus bus;
    EventQueue queue;
    DriverTick tick;
    Rotary rotary{bus, queue, tick};
    DriverEvent out[EVENTS];
    uint32_t timeUs = T0_US;

    // Sets the registers begin() reads: STATUS, AGC and the first angle.
    void registers(uint8_t status, uint8_t agc, uint16_t angle) {
        bus.registers[STATUS] = status;
        bus.registers[AGC] = agc;
        bus.registers[RAW_ANGLE] = uint8_t(NOISE_BITS | angle >> BYTE_BITS);
        bus.registers[RAW_ANGLE + 1] = uint8_t(angle);
    }

    // Begins the driver at T0_US with a magnet at the right gap and a first angle.
    void begin(uint16_t angle, uint8_t status = MD) {
        registers(status, MID_GAIN, angle);
        GPT2_CNT = timeUs;
        TEST_ASSERT_TRUE(rotary.begin());
    }

    // Ends the next read one tick later with an angle.
    void read(uint16_t angle) {
        timeUs += READ_US;
        GPT2_CNT = timeUs;
        const uint8_t bytes[] = {uint8_t(NOISE_BITS | angle >> BYTE_BITS), uint8_t(angle)};
        bus.end(*bus.reading, bytes, 0);
    }

    // Ends the next read one tick later with error flags.
    void fail(uint32_t errors) {
        timeUs += READ_US;
        GPT2_CNT = timeUs;
        bus.end(*bus.reading, nullptr, errors);
    }

    uint32_t events() { return queue.read(out, EVENTS); }
};

// Gets the angle a step of @p steps away from @p angle reads, within one turn.
static uint16_t turned(uint16_t angle, int32_t steps) {
    return uint16_t((int32_t(angle) + steps + Rotary::STEPS) % Rotary::STEPS);
}

static void assertEvent(const DriverEvent& e, DriverEventType type, uint32_t position,
                        uint32_t timeUs) {
    TEST_ASSERT_EQUAL_UINT16(uint16_t(type), uint16_t(e.type));
    TEST_ASSERT_EQUAL_UINT8(Rotary::SENSOR, e.source);
    TEST_ASSERT_EQUAL_UINT32(timeUs, e.time);
    TEST_ASSERT_EQUAL_HEX32(position, payload<DriverEventType::ROTOR_MOVED>(e));
}

void setUp() {
    fakeTimers = FakeTimers{};
    GPT2_CNT = 0;
}

void tearDown() {}

// start: begin() gives the magnet's flags and gain, a position of 0 at the first angle, a read
// every tick, and no event while the rod rests.
static void testStart() {
    struct Case {
        uint8_t status;
        bool detected, tooWeak, tooStrong;
    };
    const Case cases[] = {
        {MD, true, false, false}, {MD | ML, true, true, false}, {MD | MH, true, false, true}};
    for (const Case& c : cases) {
        Rig rig;
        rig.begin(FIRST_ANGLE, c.status);
        const MagnetState m = rig.rotary.magnet();
        TEST_ASSERT_EQUAL(c.detected, m.detected);
        TEST_ASSERT_EQUAL(c.tooWeak, m.tooWeak);
        TEST_ASSERT_EQUAL(c.tooStrong, m.tooStrong);
        TEST_ASSERT_EQUAL_UINT8(MID_GAIN, m.agc);
        TEST_ASSERT_EQUAL_INT32(0, rig.rotary.position());
        TEST_ASSERT_TRUE(rig.rotary.begin());
    }

    Rig rig;
    rig.begin(FIRST_ANGLE);
    TEST_ASSERT_NOT_NULL(rig.bus.reading);
    TEST_ASSERT_EQUAL_UINT8(0, rig.bus.reading->outCount);
    for (uint32_t i = 0; i < TICKS; ++i) {
        fakeTimers.running->fire();
        rig.read(FIRST_ANGLE);
    }
    TEST_ASSERT_EQUAL_UINT32(TICKS, rig.bus.reading->requests);
    TEST_ASSERT_EQUAL_INT32(0, rig.rotary.position());
    TEST_ASSERT_EQUAL_UINT32(0, rig.events());
    TEST_ASSERT_EQUAL_UINT16(0, rig.rotary.failed().parts);
}

// step: every step from one to just under half a turn, both ways and across the angle's wrap,
// moves the position by its size and sign. Many turns of the largest steps add up exactly, also
// past the wrap of the position's 32 bits.
static void testStep() {
    Rig rig;
    rig.begin(FIRST_ANGLE);
    uint16_t angle = FIRST_ANGLE;
    uint32_t expected = 0;
    for (int32_t size = 1; size < HALF_TURN; ++size) {
        for (const int32_t step : {size, -size}) {
            angle = turned(angle, step);
            expected += uint32_t(step);
            rig.read(angle);
            TEST_ASSERT_EQUAL_INT32(int32_t(expected), rig.rotary.position());
        }
        rig.events();
    }
    for (uint32_t i = 0; i < LONG_READS; ++i) {
        angle = turned(angle, HALF_TURN - 1);
        expected += uint32_t(HALF_TURN - 1);
        rig.read(angle);
        rig.events();
    }
    TEST_ASSERT_TRUE(uint64_t(LONG_READS) * (HALF_TURN - 1) > UINT32_MAX);
    TEST_ASSERT_EQUAL_INT32(int32_t(expected), rig.rotary.position());
}

// events: a turn short of DEAD_STEPS gives nothing, DEAD_STEPS gives ROTOR_MOVED, STILL_READS
// reads within DEAD_STEPS give one ROTOR_STOPPED, and rocking at rest gives nothing.
static void testEvents() {
    Rig rig;
    constexpr uint16_t A = 1000;
    constexpr int32_t D = Rotary::DEAD_STEPS;
    rig.begin(A);

    rig.read(turned(A, D - 1));
    rig.read(turned(A, 1 - D));
    TEST_ASSERT_EQUAL_UINT32(0, rig.events());

    rig.read(turned(A, D));
    TEST_ASSERT_EQUAL_UINT32(1, rig.events());
    assertEvent(rig.out[0], DriverEventType::ROTOR_MOVED, D, rig.timeUs);

    // The rod settles within DEAD_STEPS of the published position.
    const int32_t rest = 2 * D - 1;
    for (uint32_t i = 1; i < Rotary::STILL_READS; ++i) {
        rig.read(turned(A, rest));
        TEST_ASSERT_EQUAL_UINT32(0, rig.events());
    }
    rig.read(turned(A, rest));
    TEST_ASSERT_EQUAL_UINT32(1, rig.events());
    assertEvent(rig.out[0], DriverEventType::ROTOR_STOPPED, rest, rig.timeUs);

    // Rocking within DEAD_STEPS of the rest gives nothing, however long it lasts.
    for (uint32_t i = 0; i < TICKS; ++i) {
        rig.read(turned(A, rest + (i % 2 == 0 ? D - 1 : 1 - D)));
    }
    TEST_ASSERT_EQUAL_UINT32(0, rig.events());

    // A turn backward gives ROTOR_MOVED at every read that lies DEAD_STEPS on, and a read within
    // DEAD_STEPS between two of them starts the count toward the rest anew.
    int32_t at = rest - D;
    rig.read(turned(A, at));
    TEST_ASSERT_EQUAL_UINT32(1, rig.events());
    assertEvent(rig.out[0], DriverEventType::ROTOR_MOVED, uint32_t(at), rig.timeUs);
    for (uint32_t i = 1; i < Rotary::STILL_READS; ++i) {
        rig.read(turned(A, at));
    }
    at -= D;
    rig.read(turned(A, at));
    TEST_ASSERT_EQUAL_UINT32(1, rig.events());
    assertEvent(rig.out[0], DriverEventType::ROTOR_MOVED, uint32_t(at), rig.timeUs);
    for (uint32_t i = 1; i < Rotary::STILL_READS; ++i) {
        rig.read(turned(A, at));
    }
    TEST_ASSERT_EQUAL_UINT32(0, rig.events());
    rig.read(turned(A, at));
    TEST_ASSERT_EQUAL_UINT32(1, rig.events());
    assertEvent(rig.out[0], DriverEventType::ROTOR_STOPPED, uint32_t(at), rig.timeUs);
    TEST_ASSERT_EQUAL_INT32(at, rig.rotary.position());
}

// full-queue: a turn that fills the queue, and the rest after it, end once the queue has room
// again with ROTOR_MOVED and ROTOR_STOPPED at the position position() gives.
static void testFullQueue() {
    Rig rig;
    constexpr uint16_t A = 2000;
    rig.begin(A);
    int32_t at = 0;
    for (uint32_t i = 0; i < TURN_READS; ++i) {
        at += Rotary::DEAD_STEPS;
        rig.read(turned(A, at));
    }
    for (uint32_t i = 0; i < Rotary::STILL_READS; ++i) {
        rig.read(turned(A, at));
    }
    // The full queue refused the later events.
    const uint32_t held = rig.events();
    TEST_ASSERT_GREATER_THAN_UINT32(0, held);
    TEST_ASSERT_LESS_THAN_UINT32(TURN_READS, held);
    rig.read(turned(A, at));
    for (uint32_t i = 0; i < Rotary::STILL_READS; ++i) {
        rig.read(turned(A, at));
    }
    TEST_ASSERT_EQUAL_UINT32(2, rig.events());
    assertEvent(rig.out[0], DriverEventType::ROTOR_MOVED, uint32_t(at), rig.out[0].time);
    assertEvent(rig.out[1], DriverEventType::ROTOR_STOPPED, uint32_t(at), rig.timeUs);
    TEST_ASSERT_EQUAL_INT32(at, rig.rotary.position());
}

// no-magnet: without a magnet the reads run on, and no angle moves the position or gives an event.
static void testNoMagnet() {
    Rig rig;
    constexpr uint16_t A = 300;
    rig.begin(A, 0);
    TEST_ASSERT_FALSE(rig.rotary.magnet().detected);
    fakeTimers.running->fire();
    TEST_ASSERT_EQUAL_UINT32(1, rig.bus.reading->requests);
    for (int32_t step = 1; step < HALF_TURN; step *= 2) {
        rig.read(turned(A, step));
    }
    TEST_ASSERT_EQUAL_INT32(0, rig.rotary.position());
    TEST_ASSERT_EQUAL_UINT32(0, rig.events());
    TEST_ASSERT_EQUAL_UINT16(0, rig.rotary.failed().parts);
}

// failed-read: reads that fail for just under FAIL_MS leave the sensor working, FAIL_MS of them
// report part 0 with the last error flags, and a working read recovers it. The span runs across
// the wrap of nowUs().
static void testFailedRead() {
    Rig rig;
    constexpr uint16_t A = 100;
    constexpr uint32_t FAIL_US = Rotary::FAIL_MS * US_PER_MS;
    rig.timeUs = 0u - FAIL_US / 2;
    rig.begin(A);
    const uint32_t goodUs = rig.timeUs;
    while (rig.timeUs - goodUs + READ_US < FAIL_US) {
        rig.fail(NO_ANSWER);
        TEST_ASSERT_EQUAL_UINT16(0, rig.rotary.failed().parts);
    }
    rig.fail(HELD_LOW);
    const Fault f = rig.rotary.failed();
    TEST_ASSERT_EQUAL_UINT16(1, f.parts);
    TEST_ASSERT_EQUAL_HEX32(HELD_LOW, f.code);
    TEST_ASSERT_EQUAL_INT32(0, rig.rotary.position());
    TEST_ASSERT_EQUAL_UINT32(0, rig.events());
    rig.read(A);
    TEST_ASSERT_EQUAL_UINT16(0, rig.rotary.failed().parts);
}

// Checks that a driver whose begin() failed answers with empty data.
static void assertEmpty(Rig& rig) {
    TEST_ASSERT_FALSE(rig.rotary.begin());
    const MagnetState m = rig.rotary.magnet();
    TEST_ASSERT_FALSE(m.detected || m.tooWeak || m.tooStrong);
    TEST_ASSERT_EQUAL_UINT8(0, m.agc);
    TEST_ASSERT_EQUAL_INT32(0, rig.rotary.position());
}

// missing: an AS5600 that does not answer at begin() fails begin(), counts as failed at once with
// the error flags of the failed read, and stays failed. The tick asks for no read.
static void testMissing() {
    Rig rig;
    rig.registers(MD, MID_GAIN, 0);
    rig.bus.waitErrors = NO_ANSWER;
    GPT2_CNT = rig.timeUs;
    TEST_ASSERT_FALSE(rig.rotary.begin());
    Fault f = rig.rotary.failed();
    TEST_ASSERT_EQUAL_UINT16(1, f.parts);
    TEST_ASSERT_EQUAL_HEX32(NO_ANSWER, f.code);
    for (uint32_t i = 0; i < TICKS; ++i) {
        fakeTimers.running->fire();
    }
    TEST_ASSERT_EQUAL_UINT32(1, rig.bus.reading->requests);
    assertEmpty(rig);
    GPT2_CNT = rig.timeUs + 2 * Rotary::FAIL_MS * US_PER_MS;
    f = rig.rotary.failed();
    TEST_ASSERT_EQUAL_UINT16(1, f.parts);
    TEST_ASSERT_EQUAL_HEX32(NO_ANSWER, f.code);
}

// Checks that a driver whose begin() was refused answers with empty data and no fault.
static void assertRefused(Rig& rig) {
    assertEmpty(rig);
    GPT2_CNT = rig.timeUs + 2 * Rotary::FAIL_MS * US_PER_MS;
    TEST_ASSERT_EQUAL_UINT16(0, rig.rotary.failed().parts);
}

// refusals: begin() returns false for a full driver tick and a full event queue, and the AS5600
// does not count as failed.
static void testRefusals() {
    {
        fakeTimers = FakeTimers{};
        Rig rig;
        rig.registers(MD, MID_GAIN, 0);
        fakeTimers.refuse = true;
        TEST_ASSERT_FALSE(rig.rotary.begin());
        TEST_ASSERT_NULL(rig.bus.reading);
        assertRefused(rig);
    }
    {
        fakeTimers = FakeTimers{};
        Rig rig;
        rig.registers(MD, MID_GAIN, 0);
        static DriverEvent spare[EventQueue::PRODUCERS][1];
        EventQueue::Producer* p = nullptr;
        for (uint8_t i = 0; i < EventQueue::PRODUCERS; ++i) {
            TEST_ASSERT_TRUE(rig.queue.attach(spare[i], 1, p));
        }
        TEST_ASSERT_FALSE(rig.rotary.begin());
        TEST_ASSERT_NULL(fakeTimers.running);
        assertRefused(rig);
    }
}

// A log file whose writes end at once.
struct LogFile : AppendFile {
    std::string content;
    AppendStatus state = AppendStatus::IDLE;

    void write(uint32_t at, const uint8_t* data, size_t n) override {
        content.resize(at);
        content.append(reinterpret_cast<const char*>(data), n);
        state = AppendStatus::SUCCEEDED;
    }

    void rewrite(const uint8_t* data, size_t n) override {
        content.clear();
        write(0, data, n);
    }

    AppendStatus status() const override { return state; }
};

// log-line: a silent AS5600, a full driver tick, a full event queue, a missing magnet, one too
// weak and one too strong each give a warning, and a magnet at the right gap a line of the level
// INFO with its gain.
static void testLogLine() {
    static LogFile first;
    static LogFile second;
    static uint8_t buffer[4096];
    static Logger logger(first, second, buffer, sizeof buffer);
    logger.begin(LogFileStart{}, LogFileStart{});
    {
        Rig rig;
        rig.bus.waitErrors = NO_ANSWER;
        TEST_ASSERT_FALSE(rig.rotary.begin());
    }
    {
        fakeTimers = FakeTimers{};
        fakeTimers.refuse = true;
        Rig rig;
        TEST_ASSERT_FALSE(rig.rotary.begin());
    }
    {
        fakeTimers = FakeTimers{};
        Rig rig;
        static DriverEvent spare[EventQueue::PRODUCERS][1];
        EventQueue::Producer* p = nullptr;
        for (uint8_t i = 0; i < EventQueue::PRODUCERS; ++i) {
            TEST_ASSERT_TRUE(rig.queue.attach(spare[i], 1, p));
        }
        TEST_ASSERT_FALSE(rig.rotary.begin());
    }
    for (const uint8_t status : {uint8_t(0), uint8_t(MD | ML), uint8_t(MD | MH), MD}) {
        fakeTimers = FakeTimers{};
        Rig rig;
        rig.begin(0, status);
    }
    logger.flush();
    logger.update();
    logger.update();
    const std::string& log = first.content;
    const char* const lines[] = {
        " W rotary the AS5600 does not answer, error flags 0x400\n",
        " W rotary the driver tick refused the rotary reads\n",
        " W rotary the event queue refused the rotor events\n",
        " W rotary the AS5600 sees no magnet, so the sea lion reports nothing\n",
        " W rotary the magnet is too far from the AS5600, gain 64\n",
        " W rotary the magnet is too close to the AS5600, gain 64\n",
        " I rotary the magnet sits at a gain of 64\n",
    };
    for (const char* line : lines) {
        TEST_ASSERT_TRUE_MESSAGE(log.find(line) != std::string::npos, line);
    }
}

// Ends a transfer the test names by its register with one byte.
static void endByte(Rig& rig, uint8_t reg, uint8_t value, uint32_t errors = 0) {
    io::I2cTransfer* t = rig.bus.writing(reg);
    TEST_ASSERT_NOT_NULL(t);
    rig.bus.end(*t, &value, errors);
}

// watch-magnet: STATUS and AGC between the angle reads while watched, the pointer back at the
// angle before the next angle read, and nothing of the magnet's reads once unwatched.
static void testWatchMagnet() {
    Rig rig;
    rig.begin(FIRST_ANGLE);
    io::I2cTransfer* status = rig.bus.writing(STATUS);
    io::I2cTransfer* agc = rig.bus.writing(AGC);
    io::I2cTransfer* repoint = rig.bus.writing(RAW_ANGLE);
    TEST_ASSERT_NOT_NULL(status);
    TEST_ASSERT_NOT_NULL(agc);
    TEST_ASSERT_NOT_NULL(repoint);
    const uint32_t statusAtStart = status->requests;
    const uint32_t repointAtStart = repoint->requests;
    const uint32_t agcAtStart = agc->requests;

    // Unwatched, the angle reads ask for nothing of the magnet.
    for (uint32_t i = 0; i < Rotary::MAGNET_READS * 2; ++i) {
        rig.read(FIRST_ANGLE);
    }
    TEST_ASSERT_EQUAL_UINT32(statusAtStart, status->requests);

    rig.rotary.watchMagnet(true);
    for (uint32_t i = 0; i < Rotary::MAGNET_READS; ++i) {
        rig.read(FIRST_ANGLE);
    }
    TEST_ASSERT_EQUAL_UINT32(statusAtStart + 1, status->requests);
    // The tick asks for no angle while the magnet's reads run.
    const uint32_t anglesBefore = rig.bus.reading->requests;
    fakeTimers.running->fire();
    TEST_ASSERT_EQUAL_UINT32(anglesBefore, rig.bus.reading->requests);
    endByte(rig, STATUS, MD | ML);
    TEST_ASSERT_EQUAL_UINT32(agcAtStart + 1, agc->requests);
    const uint8_t weakGain = 120;
    endByte(rig, AGC, weakGain);
    const MagnetState m = rig.rotary.magnet();
    TEST_ASSERT_TRUE(m.detected);
    TEST_ASSERT_TRUE(m.tooWeak);
    TEST_ASSERT_FALSE(m.tooStrong);
    TEST_ASSERT_EQUAL_UINT8(weakGain, m.agc);

    // An angle read that ends now read another register and moves nothing.
    rig.read(turned(FIRST_ANGLE, HALF_TURN - 1));
    TEST_ASSERT_EQUAL_INT32(0, rig.rotary.position());
    // The next tick points the AS5600 back, and that read counts.
    fakeTimers.running->fire();
    TEST_ASSERT_EQUAL_UINT32(repointAtStart + 1, repoint->requests);
    TEST_ASSERT_EQUAL_UINT32(anglesBefore, rig.bus.reading->requests);
    const int32_t turn = 100;
    const uint8_t bytes[] = {uint8_t(NOISE_BITS | turned(FIRST_ANGLE, turn) >> BYTE_BITS),
                             uint8_t(turned(FIRST_ANGLE, turn))};
    rig.bus.end(*repoint, bytes, 0);
    TEST_ASSERT_EQUAL_INT32(turn, rig.rotary.position());
    fakeTimers.running->fire();
    TEST_ASSERT_EQUAL_UINT32(anglesBefore + 1, rig.bus.reading->requests);

    // A failed read of STATUS keeps the magnet's last reading.
    for (uint32_t i = 0; i < Rotary::MAGNET_READS; ++i) {
        rig.read(turned(FIRST_ANGLE, turn));
    }
    endByte(rig, STATUS, 0, NO_ANSWER);
    TEST_ASSERT_EQUAL_UINT8(weakGain, rig.rotary.magnet().agc);
    fakeTimers.running->fire();
    TEST_ASSERT_EQUAL_UINT32(repointAtStart + 2, repoint->requests);
    rig.bus.end(*repoint, bytes, 0);

    rig.rotary.watchMagnet(false);
    const uint32_t statusWatched = status->requests;
    for (uint32_t i = 0; i < Rotary::MAGNET_READS * 2; ++i) {
        rig.read(turned(FIRST_ANGLE, turn));
    }
    TEST_ASSERT_EQUAL_UINT32(statusWatched, status->requests);
    TEST_ASSERT_EQUAL_INT32(turn, rig.rotary.position());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testStart);
    RUN_TEST(testStep);
    RUN_TEST(testEvents);
    RUN_TEST(testFullQueue);
    RUN_TEST(testNoMagnet);
    RUN_TEST(testFailedRead);
    RUN_TEST(testMissing);
    RUN_TEST(testRefusals);
    RUN_TEST(testLogLine);
    RUN_TEST(testWatchMagnet);
    return UNITY_END();
}
