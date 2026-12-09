// Tests on the computer the scheduler of a game file's rules, with timers and handlers that note
// every event they get.
//
//   order    timers fire in the order of their due times, equal times in the order they were
//            started, each at its due time and before a later pinball event
//   chains   an event raised by a timer or an event goes on before the next timer and the next
//            pinball event, with the time of its cause
//   timers   a timer moves when started again, and cancel(), cancelAll() and due() find it
//   limits   a full queue and a full list of timers refuse and count, a chain past its limit is
//            dropped and counted, and a timer that keeps starting itself ends with the call
//   wrap     timers across the wrap of the clock's microseconds fire in their order
//
// Run: pio test -e computer, which runs in CI as well.

#include "game/rules/engine/scheduler.h"
#include <string>
#include <unity.h>
#include <vector>

namespace {

constexpr EventId LANE = 100;     // a pinball event's id
constexpr EventId RAISED = 200;   // an event a handler raises
constexpr EventId SECOND = 201;   // an event the handler of RAISED raises

struct Seen {
    EventId id;
    uint32_t time;
    int32_t value;
};

struct Target : EventTarget {
    Scheduler* scheduler = nullptr;
    std::vector<Seen> seen;
    bool echo = false;   // raises RAISED again for every RAISED, an endless chain

    void handle(const RuleEvent& e) override {
        seen.push_back(Seen{e.id, e.time, e.value});
        if (e.id == LANE && e.value > 0) {
            scheduler->raise(RAISED, e.value);
        } else if (e.id == RAISED && echo) {
            scheduler->raise(RAISED, e.value + 1);
        } else if (e.id == RAISED && e.value == 1) {
            scheduler->raise(SECOND, 2);
        }
    }
};

struct Client : TimerClient {
    Scheduler* scheduler = nullptr;
    std::vector<std::pair<uint8_t, uint32_t>> fires;
    EventId raises = NO_EVENT;
    bool again = false;   // starts itself at once again, an endless timer

    void fired(uint8_t tag, uint32_t time) override {
        fires.emplace_back(tag, time);
        TEST_ASSERT_EQUAL_UINT32(time, scheduler->time());
        scheduler->raise(raises, tag);
        if (again) {
            scheduler->start(*this, tag, time);
        }
    }
};

struct Rig {
    Target target;
    Scheduler scheduler{target};
    Client a;
    Client b;

    Rig() {
        target.scheduler = &scheduler;
        a.scheduler = &scheduler;
        b.scheduler = &scheduler;
    }
};

RuleEvent lane(uint32_t time, int32_t value = 0) {
    return RuleEvent{time, LANE, 0, value};
}

}   // namespace

void setUp() {}
void tearDown() {}

static void testOrder() {
    Rig r;
    r.scheduler.start(r.a, 1, 3000);
    r.scheduler.start(r.b, 1, 1000);
    r.scheduler.start(r.a, 2, 1000);
    r.scheduler.start(r.b, 2, 5000);
    TEST_ASSERT_EQUAL_UINT8(4, r.scheduler.timers());
    r.scheduler.deliver(lane(4000));
    TEST_ASSERT_EQUAL_size_t(2, r.a.fires.size());
    TEST_ASSERT_EQUAL_UINT32(1000, r.b.fires[0].second);
    TEST_ASSERT_EQUAL_UINT8(2, r.a.fires[0].first);
    TEST_ASSERT_EQUAL_UINT32(3000, r.a.fires[1].second);
    TEST_ASSERT_EQUAL_size_t(1, r.target.seen.size());
    TEST_ASSERT_EQUAL_UINT32(4000, r.target.seen[0].time);
    TEST_ASSERT_EQUAL_UINT32(4000, r.scheduler.time());
    TEST_ASSERT_EQUAL_size_t(1, r.b.fires.size());
    r.scheduler.advance(4999);
    TEST_ASSERT_EQUAL_size_t(1, r.b.fires.size());
    r.scheduler.advance(5000);
    TEST_ASSERT_EQUAL_size_t(2, r.b.fires.size());
    TEST_ASSERT_EQUAL_UINT8(0, r.scheduler.timers());

    // Equal due times fire in the order they were started.
    r.b.fires.clear();
    r.a.fires.clear();
    r.scheduler.start(r.b, 7, 6000);
    r.scheduler.start(r.a, 8, 6000);
    r.scheduler.start(r.b, 9, 6000);
    r.scheduler.advance(6000);
    TEST_ASSERT_EQUAL_UINT8(7, r.b.fires[0].first);
    TEST_ASSERT_EQUAL_UINT8(8, r.a.fires[0].first);
    TEST_ASSERT_EQUAL_UINT8(9, r.b.fires[1].first);
}

static void testChains() {
    Rig r;
    r.a.raises = RAISED;
    r.scheduler.start(r.a, 1, 1000);
    r.scheduler.start(r.b, 1, 1000);
    r.scheduler.deliver(lane(2000, 5));
    // The timer's RAISED carries its tag 1, which raises SECOND, before b fires at the same time.
    const std::vector<EventId> ids = {RAISED, SECOND, LANE, RAISED};
    TEST_ASSERT_EQUAL_size_t(ids.size(), r.target.seen.size());
    for (size_t i = 0; i < ids.size(); ++i) {
        TEST_ASSERT_EQUAL_UINT16(ids[i], r.target.seen[i].id);
    }
    TEST_ASSERT_EQUAL_UINT32(1000, r.target.seen[0].time);
    TEST_ASSERT_EQUAL_UINT32(1000, r.target.seen[1].time);
    TEST_ASSERT_EQUAL_INT32(2, r.target.seen[1].value);
    TEST_ASSERT_EQUAL_UINT32(2000, r.target.seen[3].time);
    TEST_ASSERT_EQUAL_INT32(5, r.target.seen[3].value);
    TEST_ASSERT_EQUAL_size_t(1, r.b.fires.size());
    TEST_ASSERT_TRUE(r.scheduler.raise(NO_EVENT));
    r.scheduler.advance(2000);
    TEST_ASSERT_EQUAL_size_t(ids.size(), r.target.seen.size());
}

static void testTimers() {
    Rig r;
    uint32_t at = 0;
    TEST_ASSERT_FALSE(r.scheduler.due(r.a, 1, at));
    r.scheduler.start(r.a, 1, 1000);
    r.scheduler.start(r.a, 2, 2000);
    r.scheduler.start(r.b, 1, 1500);
    r.scheduler.start(r.a, 1, 3000);
    TEST_ASSERT_EQUAL_UINT8(3, r.scheduler.timers());
    TEST_ASSERT_TRUE(r.scheduler.due(r.a, 1, at));
    TEST_ASSERT_EQUAL_UINT32(3000, at);
    r.scheduler.cancel(r.b, 1);
    r.scheduler.cancel(r.b, 1);
    TEST_ASSERT_EQUAL_UINT8(2, r.scheduler.timers());
    r.scheduler.advance(2500);
    TEST_ASSERT_EQUAL_size_t(1, r.a.fires.size());
    TEST_ASSERT_EQUAL_UINT8(2, r.a.fires[0].first);
    r.scheduler.start(r.b, 4, 4000);
    r.scheduler.cancelAll(r.a);
    TEST_ASSERT_EQUAL_UINT8(1, r.scheduler.timers());
    r.scheduler.advance(5000);
    TEST_ASSERT_EQUAL_size_t(1, r.a.fires.size());
    TEST_ASSERT_EQUAL_size_t(1, r.b.fires.size());
    r.scheduler.start(r.a, 1, 9000);
    r.scheduler.clear();
    TEST_ASSERT_EQUAL_UINT8(0, r.scheduler.timers());
    TEST_ASSERT_EQUAL_UINT32(0, r.scheduler.time());
}

static void testLimits() {
    Rig r;
    // A full queue refuses and counts.
    for (uint8_t i = 0; i < Scheduler::QUEUE; ++i) {
        TEST_ASSERT_TRUE(r.scheduler.raise(RAISED, 7));
    }
    TEST_ASSERT_FALSE(r.scheduler.raise(RAISED, 7));
    TEST_ASSERT_EQUAL_UINT32(1, r.scheduler.dropped());
    r.scheduler.deliver(lane(10));
    TEST_ASSERT_EQUAL_size_t(Scheduler::QUEUE + 1, r.target.seen.size());

    // A chain that never ends stops at its limit.
    r.target.seen.clear();
    r.target.echo = true;
    r.scheduler.deliver(lane(20, 1));
    TEST_ASSERT_EQUAL_size_t(1 + Scheduler::EVENTS_PER_CAUSE, r.target.seen.size());
    TEST_ASSERT_EQUAL_UINT32(2, r.scheduler.dropped());
    r.target.echo = false;

    // A full list of timers refuses.
    std::vector<Client> clients(Scheduler::TIMERS + 1);
    for (size_t i = 0; i < clients.size(); ++i) {
        clients[i].scheduler = &r.scheduler;
        TEST_ASSERT_EQUAL(i < Scheduler::TIMERS, r.scheduler.start(clients[i], 0, 100));
    }
    r.scheduler.clear();

    // A timer that starts itself again at its due time fires a limited number of times a call.
    r.a.again = true;
    r.scheduler.start(r.a, 3, 50);
    r.scheduler.advance(60);
    TEST_ASSERT_EQUAL_size_t(Scheduler::FIRES_PER_CALL, r.a.fires.size());
    r.scheduler.advance(60);
    TEST_ASSERT_EQUAL_size_t(2 * Scheduler::FIRES_PER_CALL, r.a.fires.size());
}

static void testWrap() {
    Rig r;
    const uint32_t nearEnd = UINT32_MAX - 1000;
    r.scheduler.deliver(lane(nearEnd));
    r.scheduler.start(r.a, 2, nearEnd + 3000);   // wraps to 1999
    r.scheduler.start(r.a, 1, nearEnd + 500);
    r.scheduler.advance(nearEnd + 2000);
    TEST_ASSERT_EQUAL_size_t(1, r.a.fires.size());
    TEST_ASSERT_EQUAL_UINT8(1, r.a.fires[0].first);
    r.scheduler.advance(nearEnd + 3000);
    TEST_ASSERT_EQUAL_size_t(2, r.a.fires.size());
    TEST_ASSERT_EQUAL_UINT32(nearEnd + 3000, r.a.fires[1].second);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testOrder);
    RUN_TEST(testChains);
    RUN_TEST(testTimers);
    RUN_TEST(testLimits);
    RUN_TEST(testWrap);
    return UNITY_END();
}
