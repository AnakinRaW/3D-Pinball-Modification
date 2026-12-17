// Tests on the computer the classes that carry a game file's rules, with a scheduler that hands
// every event to the rules under test and notes it.
//
//   timer          a started timer runs out at its time with its event, ticks at its interval
//                  with the time left and without a tick at its end. A stopped timer raises nothing
//   timer-changes  pause, resume, restart and added or taken time move the end, and a timer
//                  taken to 0 runs out at once
//   hurry-up       the variable falls in steps from its start value, lands on its end value with
//                  the event, and holds where stop() leaves it. Values past 32 bits fall exactly
//   counter        the events counted raise a count with the event's place and, at the target,
//                  the end. There the count
//                  starts over and stops, or counts on where it repeats. A source narrows an event
//   accrual        each event collected once in any order raises its step and, with the last, the
//                  end. A repeat collects again. The largest accrual holds every event
//   sequence       an ordered run follows its events in order and completes, a run without its
//                  next event in time breaks, and a run in any order counts on as a combo does
//   shot           a hit raises its event, a hit on a lit shot also its collection and puts it out
//                  unless it stays. A mode's end puts out what its layer lit. The time since the
//                  last hit and the watchers follow
//   shot-group     lighting all completes the group, collecting the last lit shot clears it.
//   light-style    a light that stays is collected at every hit and keeps its effect and its
//                  period, and lit again without it goes out at the next hit
//   award-skip     a skip passes over the next award without giving it, and the next award follows
//   group-layers   each mode's layer completes and clears the group with its lights, a collection
//                  carries the layer collected, a random light takes a shot the layer left out.
//                  Roving moves the lit states on, on a call and on a timer, and a random light
//                  takes only a shot that is out
//   award-list     awards come in their order and start over. A shuffled list gives every award
//                  once a round, opens no round with the award that closed the last, and follows
//                  the seed. A weighted list draws by weight, never an award of weight 0, never
//                  one twice in a row unless it alone has a weight, and follows the seed
//   conditions     an event whose condition fails counts, collects and follows nothing. advance()
//                  counts as an event does, collect() takes a step or the first one missing
//   sequence-runs  a run in any order with an end takes each event once and completes, a break
//                  event ends a run, and a run without a window never breaks by its time
//   award-when     an award whose condition fails is passed over and stays in the round, and a
//                  list with none open gives nothing and raises nothing
//   group-events   a hit and a collection of a member raise the group's event with the member's
//                  place, and roving a layer leaves the other layers' lights
//   times-given    a timer started with a time and a hurry-up started with its values, its end
//                  and its span run by those and keep the ones made with for the next start
//   group-new-game a group lit in a new game completes, whichever player the last game ended on
//   players        each player keeps a state of every rule. Timers stand still while their player
//                  is not up, and a change of player raises no event of a group
//   hears          each rule names the events it takes and no other. An event whose id shares the
//                  named one's place in the set reaches the rule and changes nothing. The rig hands
//                  every rule only the events it names, as the game does
//
// Run: pio test -e computer, which runs in CI as well.

#include "game/rules/objects/accrual.h"
#include "game/rules/objects/award-list.h"
#include "game/rules/objects/counter.h"
#include "game/rules/objects/game-timer.h"
#include "game/rules/objects/hurry-up.h"
#include "game/rules/objects/sequence.h"
#include "game/rules/objects/shot-group.h"
#include "game/rules/objects/shot.h"
#include <lvgl.h>
#include <functional>
#include <unity.h>
#include <vector>

namespace {

constexpr uint32_t MS = 1000;   // microseconds per millisecond

// The pinball events of the tests.
constexpr EventId LANE = 1;
constexpr EventId TARGET = 2;
constexpr EventId SCOOP = 3;
constexpr EventId RAMP = 4;
constexpr EventId ACT = 99;   // runs the rig's action inside the handler, as a mode's handler does

// The events the rules raise.
enum : EventId {
    DONE = 100,
    TICK,
    HURRY_DONE,
    COUNTED,
    COUNT_DONE,
    ADVANCED,
    ACCRUAL_DONE,
    RUN_ADVANCED,
    RUN_DONE,
    RUN_BROKEN,
    HIT_A,
    COLLECTED_A,
    HIT_B,
    COLLECTED_B,
    HIT_C,
    COLLECTED_C,
    COMPLETE,
    CLEARED,
    GIVEN,
};

struct Seen {
    EventId id;
    uint32_t time;
    int32_t value;
    uint8_t source;
    uint8_t layer = NO_LAYER;
};

/// Hands every event to the rules and notes the events the rules raise.
struct Rig : EventTarget {
    Scheduler scheduler{*this};
    VariableStore variables;
    RuleContext context{scheduler, variables};
    std::vector<Rule*> rules;
    std::vector<Seen> raised;
    std::function<void()> pending;

    Rig() {
        variables.clear();
        variables.startGame(1);
    }

    void handle(const RuleEvent& e) override {
        if (e.id == ACT) {
            pending();
            return;
        }
        if (e.id >= DONE && e.id != NO_EVENT) {
            raised.push_back(Seen{e.id, e.time, e.value, e.source, e.layer});
        }
        // As the game does, a rule takes only the events it names as heard.
        for (Rule* r : rules) {
            EventMask heard;
            r->hears(heard);
            if (heard.has(e.id)) {
                r->event(e);
            }
        }
    }

    void hit(EventId id, uint32_t timeMs, uint8_t source = 0) {
        scheduler.deliver(RuleEvent{timeMs * MS, id, source, 0});
    }

    void at(uint32_t timeMs) { scheduler.advance(timeMs * MS); }

    // Counts the raised events of an id.
    size_t count(EventId id) const {
        size_t n = 0;
        for (const Seen& s : raised) {
            n += s.id == id ? 1 : 0;
        }
        return n;
    }

    // Gets the last raised event of an id.
    Seen last(EventId id) const {
        Seen found{NO_EVENT, 0, 0, 0};
        for (const Seen& s : raised) {
            if (s.id == id) {
                found = s;
            }
        }
        return found;
    }

    // Changes the player up as a game does: every rule leaves, the store changes, every rule
    // enters.
    void player(uint8_t p, uint32_t timeMs) {
        action(timeMs, [this, p] {
            for (Rule* r : rules) {
                r->leave();
            }
            variables.setPlayer(p);
            for (Rule* r : rules) {
                r->enter();
            }
        });
    }

    // Runs an action at a time inside the handler of an event, as a mode's handler does, so the
    // events it raises go on at once.
    void action(uint32_t timeMs, std::function<void()> f) {
        pending = std::move(f);
        scheduler.deliver(RuleEvent{timeMs * MS, ACT, 0, 0});
    }
};

/// Holds the conditions of the tests open or shut, by their number.
struct Gate : RuleConditions {
    bool open[4] = {true, true, true, true};
    bool holds(uint16_t condition) override { return condition < 4 && open[condition]; }
};

struct Watcher : ShotWatcher {
    int changes = 0;
    void changed(const Shot&) override { ++changes; }
};

}   // namespace

void setUp() {
    static bool started = false;
    if (!started) {
        lv_init();
        started = true;
    }
}

void tearDown() {}

static void testTimer() {
    Rig r;
    GameTimer timer(r.context, 1000, 300, {DONE, TICK});
    r.rules.push_back(&timer);
    r.action(0, [&] { timer.start(); });
    TEST_ASSERT_TRUE(timer.running());
    r.at(999);
    TEST_ASSERT_EQUAL_size_t(0, r.count(DONE));
    TEST_ASSERT_EQUAL_size_t(3, r.count(TICK));
    TEST_ASSERT_EQUAL_UINT32(300 * MS, r.raised[0].time);
    TEST_ASSERT_EQUAL_INT32(700, r.raised[0].value);
    TEST_ASSERT_EQUAL_INT32(100, r.last(TICK).value);
    r.at(1000);
    TEST_ASSERT_EQUAL_size_t(1, r.count(DONE));
    TEST_ASSERT_EQUAL_UINT32(1000 * MS, r.last(DONE).time);
    TEST_ASSERT_EQUAL_size_t(3, r.count(TICK));
    TEST_ASSERT_FALSE(timer.running());
    TEST_ASSERT_EQUAL_UINT32(0, timer.remainingMs());

    // A stopped timer raises nothing, and a second start() leaves a running timer alone.
    r.action(2000, [&] { timer.start(); });
    r.action(2500, [&] { timer.start(); });
    r.action(2600, [&] { timer.stop(); });
    r.at(5000);
    TEST_ASSERT_EQUAL_size_t(1, r.count(DONE));
    TEST_ASSERT_EQUAL_UINT8(0, r.scheduler.timers());
}

static void testTimerChanges() {
    Rig r;
    GameTimer timer(r.context, 1000, 0, {DONE, TICK});
    r.rules.push_back(&timer);
    r.action(0, [&] { timer.start(); });
    r.action(400, [&] { timer.pause(); });
    TEST_ASSERT_TRUE(timer.paused());
    TEST_ASSERT_FALSE(timer.running());
    TEST_ASSERT_EQUAL_UINT32(600, timer.remainingMs());
    r.at(3000);
    TEST_ASSERT_EQUAL_size_t(0, r.count(DONE));
    r.action(3000, [&] { timer.resume(); });
    r.action(3100, [&] { timer.add(500); });
    TEST_ASSERT_EQUAL_UINT32(1000, timer.remainingMs());
    r.at(4099);
    TEST_ASSERT_EQUAL_size_t(0, r.count(DONE));
    r.at(4100);
    TEST_ASSERT_EQUAL_size_t(1, r.count(DONE));

    r.action(5000, [&] { timer.start(); });
    r.action(5800, [&] { timer.restart(); });
    r.at(6799);
    TEST_ASSERT_EQUAL_size_t(1, r.count(DONE));
    r.at(6800);
    TEST_ASSERT_EQUAL_size_t(2, r.count(DONE));

    // Time taken past 0 runs the timer out at once, and time given never passes the longest.
    r.action(7000, [&] { timer.start(); });
    r.action(7100, [&] { timer.add(-2000); });
    TEST_ASSERT_EQUAL_size_t(3, r.count(DONE));
    TEST_ASSERT_EQUAL_UINT32(7100 * MS, r.last(DONE).time);
    TEST_ASSERT_EQUAL_UINT8(0, r.scheduler.timers());
    r.action(8000, [&] { timer.start(); });
    r.action(8000, [&] { timer.add(INT32_MAX); });
    TEST_ASSERT_EQUAL_UINT32(GameTimer::SPAN_MAX_MS, timer.remainingMs());
    r.action(8000, [&] { timer.add(5); });
    TEST_ASSERT_EQUAL_UINT32(GameTimer::SPAN_MAX_MS, timer.remainingMs());
}

static void testHurryUp() {
    Rig r;
    const uint8_t jackpot = r.variables.declare("jackpot", Scope::BALL, 0);
    const uint16_t slot = r.variables.slot(jackpot);
    HurryUp hurry(r.context, slot, 50000, 10000, 2000, HURRY_DONE);
    r.rules.push_back(&hurry);
    r.action(0, [&] { hurry.start(); });
    TEST_ASSERT_EQUAL_INT64(50000, r.variables.get(slot));
    r.at(99);
    TEST_ASSERT_EQUAL_INT64(50000, r.variables.get(slot));
    r.at(100);
    TEST_ASSERT_EQUAL_INT64(48000, r.variables.get(slot));
    r.at(1050);
    TEST_ASSERT_EQUAL_INT64(30000, r.variables.get(slot));
    r.at(2000);
    TEST_ASSERT_EQUAL_INT64(10000, r.variables.get(slot));
    TEST_ASSERT_EQUAL_size_t(1, r.count(HURRY_DONE));
    TEST_ASSERT_FALSE(hurry.running());

    // An uneven fall lands on its end value, and stop() holds the value.
    HurryUp odd(r.context, slot, 1000, 0, 300, NO_EVENT);
    r.action(3000, [&] { odd.start(); });
    r.at(3100);
    TEST_ASSERT_EQUAL_INT64(667, r.variables.get(slot));
    r.action(3150, [&] { odd.stop(); });
    r.at(4000);
    TEST_ASSERT_EQUAL_INT64(667, r.variables.get(slot));
    r.action(5000, [&] { odd.start(); });
    r.at(5300);
    TEST_ASSERT_EQUAL_INT64(0, r.variables.get(slot));

    // Values past 32 bits fall exactly, a fall across the whole positive range included.
    HurryUp large(r.context, slot, 5000000000000LL, 1000000000000LL, 2000, NO_EVENT);
    r.action(6000, [&] { large.start(); });
    r.at(6100);
    TEST_ASSERT_EQUAL_INT64(4800000000000LL, r.variables.get(slot));
    r.at(8000);
    TEST_ASSERT_EQUAL_INT64(1000000000000LL, r.variables.get(slot));
    HurryUp widest(r.context, slot, INT64_MAX, 0, 300, NO_EVENT);
    r.action(9000, [&] { widest.start(); });
    r.at(9100);
    TEST_ASSERT_EQUAL_INT64(6148914691236517205LL, r.variables.get(slot));
    r.at(9300);
    TEST_ASSERT_EQUAL_INT64(0, r.variables.get(slot));

    // A start value given at the start replaces the one given at the creation.
    r.action(10000, [&] { hurry.start(20000); });
    TEST_ASSERT_EQUAL_INT64(20000, r.variables.get(slot));
    r.at(11000);
    TEST_ASSERT_EQUAL_INT64(15000, r.variables.get(slot));
    r.at(12000);
    TEST_ASSERT_EQUAL_INT64(10000, r.variables.get(slot));
}

static void testCounter() {
    Rig r;
    const EventMatch counts[] = {{LANE, EventMatch::ANY}, {TARGET, 2}};
    Counter counter(r.context, counts, 2, 3, false, {COUNTED, COUNT_DONE});
    r.rules.push_back(&counter);
    r.hit(LANE, 1);
    r.hit(TARGET, 2, 1);
    r.hit(TARGET, 3, 2);
    TEST_ASSERT_EQUAL_INT32(2, counter.value());
    TEST_ASSERT_EQUAL_INT32(2, r.last(COUNTED).value);
    // The count carries the place of the event that counted, counted from 1.
    TEST_ASSERT_EQUAL_UINT8(2, r.last(COUNTED).source);
    r.hit(LANE, 4, 7);
    TEST_ASSERT_EQUAL_size_t(1, r.count(COUNT_DONE));
    TEST_ASSERT_EQUAL_INT32(0, counter.value());
    TEST_ASSERT_FALSE(counter.counting());
    r.hit(LANE, 5);
    TEST_ASSERT_EQUAL_size_t(3, r.count(COUNTED));
    counter.reset();
    TEST_ASSERT_TRUE(counter.counting());
    r.hit(LANE, 6);
    TEST_ASSERT_EQUAL_INT32(1, counter.value());

    Counter repeating(r.context, counts, 1, 2, true, {NO_EVENT, DONE});
    r.rules = {&repeating};
    for (uint32_t t = 10; t < 16; ++t) {
        r.hit(LANE, t);
    }
    TEST_ASSERT_EQUAL_size_t(3, r.count(DONE));
    TEST_ASSERT_TRUE(repeating.counting());

    // A target moved below the count completes the counter at the next count.
    r.raised.clear();
    repeating.setTarget(4);
    r.hit(LANE, 20);
    r.hit(LANE, 21);
    repeating.setTarget(0);
    TEST_ASSERT_EQUAL_INT32(1, repeating.goal());
    r.hit(LANE, 22);
    TEST_ASSERT_EQUAL_size_t(1, r.count(DONE));
    TEST_ASSERT_EQUAL_INT32(1, r.last(DONE).value);
}

static void testAccrual() {
    Rig r;
    const EventMatch steps[] = {{LANE, 0}, {LANE, 1}, {LANE, 2}};
    Accrual accrual(r.context, steps, 3, false, {ADVANCED, ACCRUAL_DONE});
    r.rules.push_back(&accrual);
    r.hit(LANE, 1, 2);
    r.hit(LANE, 2, 2);
    r.hit(LANE, 3, 0);
    TEST_ASSERT_EQUAL_UINT8(2, accrual.collected());
    TEST_ASSERT_TRUE(accrual.holds(2));
    TEST_ASSERT_FALSE(accrual.holds(1));
    TEST_ASSERT_FALSE(accrual.holds(5));
    TEST_ASSERT_EQUAL_size_t(2, r.count(ADVANCED));
    r.hit(LANE, 4, 1);
    TEST_ASSERT_EQUAL_size_t(1, r.count(ACCRUAL_DONE));
    TEST_ASSERT_EQUAL_INT32(3, r.last(ADVANCED).value);
    TEST_ASSERT_EQUAL_UINT8(0, accrual.collected());
    TEST_ASSERT_FALSE(accrual.collecting());
    r.hit(LANE, 5, 0);
    TEST_ASSERT_EQUAL_size_t(3, r.count(ADVANCED));

    Accrual again(r.context, steps, 2, true, {NO_EVENT, DONE});
    r.rules = {&again};
    r.hit(LANE, 6, 1);
    r.hit(LANE, 7, 0);
    r.hit(LANE, 8, 0);
    r.hit(LANE, 9, 1);
    TEST_ASSERT_EQUAL_size_t(2, r.count(DONE));

    // An accrual of STEPS_MAX events holds each, the last as well.
    EventMatch many[Accrual::STEPS_MAX];
    for (uint8_t i = 0; i < Accrual::STEPS_MAX; ++i) {
        many[i] = {LANE, int16_t(i)};
    }
    Accrual full(r.context, many, Accrual::STEPS_MAX, false, {NO_EVENT, ACCRUAL_DONE});
    r.rules = {&full};
    for (uint8_t i = 0; i + 1 < Accrual::STEPS_MAX; ++i) {
        r.hit(LANE, 10 + i, i);
    }
    TEST_ASSERT_EQUAL_UINT8(Accrual::STEPS_MAX - 1, full.collected());
    TEST_ASSERT_TRUE(full.holds(Accrual::STEPS_MAX - 2));
    r.action(40, [&] { full.collect(Accrual::STEPS_MAX); });
    TEST_ASSERT_EQUAL_size_t(2, r.count(ACCRUAL_DONE));
}

static void testSequence() {
    Rig r;
    const EventMatch steps[] = {
        {LANE, EventMatch::ANY}, {RAMP, EventMatch::ANY}, {SCOOP, EventMatch::ANY}};
    Sequence ordered(r.context, steps, 3, true, 2000, false, {RUN_ADVANCED, RUN_DONE, RUN_BROKEN});
    r.rules.push_back(&ordered);
    r.hit(RAMP, 100);
    TEST_ASSERT_EQUAL_UINT16(0, ordered.length());
    r.hit(LANE, 200);
    r.hit(SCOOP, 300);
    r.hit(RAMP, 2100);
    TEST_ASSERT_EQUAL_UINT16(2, ordered.length());
    r.hit(SCOOP, 4200);
    TEST_ASSERT_EQUAL_size_t(1, r.count(RUN_BROKEN));
    TEST_ASSERT_EQUAL_INT32(2, r.last(RUN_BROKEN).value);
    TEST_ASSERT_EQUAL_UINT32(4100 * MS, r.last(RUN_BROKEN).time);
    TEST_ASSERT_EQUAL_UINT16(0, ordered.length());
    r.hit(LANE, 5000);
    r.hit(RAMP, 6000);
    TEST_ASSERT_EQUAL_UINT8(2, r.last(RUN_ADVANCED).source);
    r.hit(SCOOP, 7000);
    TEST_ASSERT_EQUAL_size_t(1, r.count(RUN_DONE));
    TEST_ASSERT_EQUAL_UINT8(3, r.last(RUN_DONE).source);
    TEST_ASSERT_FALSE(ordered.following());
    r.at(20000);
    TEST_ASSERT_EQUAL_size_t(1, r.count(RUN_BROKEN));

    // In any order and without an end, a run counts on as a combo's does.
    r.raised.clear();
    Sequence combo(r.context, steps, 2, false, 1000, false, {RUN_ADVANCED, NO_EVENT, RUN_BROKEN});
    r.rules = {&combo};
    r.hit(RAMP, 21000);
    r.hit(RAMP, 21500);
    r.hit(LANE, 22400);
    TEST_ASSERT_EQUAL_UINT8(1, r.last(RUN_ADVANCED).source);
    r.hit(SCOOP, 22500);
    TEST_ASSERT_EQUAL_UINT16(3, combo.length());
    TEST_ASSERT_EQUAL_INT32(3, r.last(RUN_ADVANCED).value);
    r.at(23400);
    TEST_ASSERT_EQUAL_size_t(1, r.count(RUN_BROKEN));
    TEST_ASSERT_EQUAL_size_t(0, r.count(RUN_DONE));

    Sequence endless(r.context, steps, 1, true, 0, true, {NO_EVENT, DONE, RUN_BROKEN});
    r.rules = {&endless};
    r.hit(LANE, 30000);
    r.hit(LANE, 90000);
    TEST_ASSERT_EQUAL_size_t(2, r.count(DONE));
}

static void testShot() {
    Rig r;
    Shot a(r.context, {LANE, 0}, false, {HIT_A, COLLECTED_A});
    Shot b(r.context, {LANE, 1}, true, {HIT_B, COLLECTED_B});
    Watcher w;
    TEST_ASSERT_TRUE(a.watch(w));
    TEST_ASSERT_TRUE(a.watch(w));
    TEST_ASSERT_TRUE(a.watch(w));
    TEST_ASSERT_FALSE(a.watch(w));
    r.rules = {&a, &b};
    TEST_ASSERT_EQUAL_INT32(INT32_MAX, a.agoMs());
    r.hit(LANE, 100, 0);
    TEST_ASSERT_EQUAL_size_t(1, r.count(HIT_A));
    TEST_ASSERT_EQUAL_size_t(0, r.count(COLLECTED_A));
    r.action(150, [&] {
        a.light(4, 9);
        b.light(Shot::DEFAULT_COLOR, 9);
    });
    TEST_ASSERT_EQUAL_INT32(3, w.changes);
    TEST_ASSERT_TRUE(a.lit());
    TEST_ASSERT_EQUAL_UINT8(4, a.color());
    TEST_ASSERT_EQUAL_UINT8(9, a.key());
    r.hit(LANE, 300, 0);
    r.hit(LANE, 300, 1);
    TEST_ASSERT_EQUAL_size_t(1, r.count(COLLECTED_A));
    TEST_ASSERT_EQUAL_INT32(4, r.last(COLLECTED_A).value);
    TEST_ASSERT_FALSE(a.lit());
    TEST_ASSERT_EQUAL_INT32(6, w.changes);
    TEST_ASSERT_TRUE(b.lit());
    TEST_ASSERT_EQUAL_size_t(1, r.count(COLLECTED_B));
    r.hit(SCOOP, 1550);
    TEST_ASSERT_EQUAL_INT32(1250, a.agoMs());

    // The end of a mode puts out only what its layer lit.
    r.action(2000, [&] {
        a.light(1, 5);
        b.release(5);
    });
    TEST_ASSERT_TRUE(b.lit());
    r.action(2000, [&] {
        a.release(5);
        b.release(9);
    });
    TEST_ASSERT_FALSE(a.lit());
    TEST_ASSERT_FALSE(b.lit());

    // Each mode lights on its layer. The highest priority shows and is collected first, and the
    // layer below stays lit.
    r.action(3000, [&] {
        a.light(3, 7, 1);
        a.light(1, 5, 2);
        a.light(2, 6, 0);
    });
    TEST_ASSERT_EQUAL_UINT8(3, a.marks().count);
    TEST_ASSERT_EQUAL_UINT8(1, a.color());
    TEST_ASSERT_EQUAL_UINT8(5, a.key());
    r.hit(LANE, 3100, 0);
    TEST_ASSERT_EQUAL_INT32(1, r.last(COLLECTED_A).value);
    TEST_ASSERT_TRUE(a.lit());
    TEST_ASSERT_EQUAL_UINT8(7, a.key());
    r.action(3200, [&] { a.release(7); });
    TEST_ASSERT_EQUAL_UINT8(6, a.key());
    r.action(3300, [&] { a.unlight(); });
    TEST_ASSERT_FALSE(a.lit());
}

static void testShotGroup() {
    Rig r;
    Shot a(r.context, {LANE, 0}, false, {HIT_A, COLLECTED_A});
    Shot b(r.context, {LANE, 1}, false, {HIT_B, COLLECTED_B});
    Shot c(r.context, {LANE, 2}, false, {HIT_C, COLLECTED_C});
    Shot* const shots[] = {&a, &b, &c};
    ShotGroup group(r.context, shots, 3, {COMPLETE, CLEARED});
    r.rules = {&a, &b, &c, &group};

    r.action(0, [&] { group.lightAll(2, 1); });
    TEST_ASSERT_EQUAL_size_t(1, r.count(COMPLETE));
    TEST_ASSERT_EQUAL_UINT8(3, group.litCount());
    r.hit(LANE, 10, 0);
    r.hit(LANE, 20, 2);
    TEST_ASSERT_EQUAL_size_t(0, r.count(CLEARED));
    r.hit(LANE, 30, 1);
    TEST_ASSERT_EQUAL_size_t(1, r.count(CLEARED));
    TEST_ASSERT_EQUAL_UINT32(30 * MS, r.last(CLEARED).time);

    // Lighting the shots one at a time completes the group with the last.
    r.action(40, [&] { a.light(0, 1); });
    r.action(41, [&] { c.light(0, 1); });
    TEST_ASSERT_EQUAL_size_t(1, r.count(COMPLETE));
    r.action(42, [&] { group.lightRandom(3, 1); });
    TEST_ASSERT_TRUE(b.lit());
    TEST_ASSERT_EQUAL_UINT8(3, b.color());
    TEST_ASSERT_EQUAL_size_t(2, r.count(COMPLETE));
    r.action(43, [&] { group.lightRandom(3, 1); });
    TEST_ASSERT_EQUAL_UINT8(3, group.litCount());
    r.action(44, [&] { group.unlightAll(); });
    TEST_ASSERT_EQUAL_size_t(2, r.count(CLEARED));

    // Roving moves the lit shot to the next and the last to the first.
    r.action(50, [&] { a.light(6, 2); });
    r.action(51, [&] { group.rove(); });
    TEST_ASSERT_FALSE(a.lit());
    TEST_ASSERT_TRUE(b.lit());
    TEST_ASSERT_EQUAL_UINT8(6, b.color());
    TEST_ASSERT_EQUAL_UINT8(2, b.key());
    r.action(60, [&] { group.roveEvery(200, 2); });
    r.at(260);
    TEST_ASSERT_TRUE(c.lit());
    r.at(460);
    TEST_ASSERT_TRUE(a.lit());
    r.action(470, [&] { group.roveEvery(0, 2); });
    r.at(2000);
    TEST_ASSERT_TRUE(a.lit());
    TEST_ASSERT_EQUAL_size_t(2, r.count(CLEARED));
    TEST_ASSERT_EQUAL_size_t(2, r.count(COMPLETE));

    // A random light takes each shot that is out over many draws, and only those.
    bool taken[3] = {};
    for (int i = 0; i < 30; ++i) {
        r.action(3000, [&] {
            group.unlightAll();
            b.light(0, 1);
            group.lightRandom(0, 1);
        });
        TEST_ASSERT_EQUAL_UINT8(2, group.litCount());
        taken[0] = taken[0] || a.lit();
        taken[2] = taken[2] || c.lit();
    }
    TEST_ASSERT_TRUE(taken[0] && taken[2]);
}

static void testLightStyle() {
    Rig r;
    Shot a(r.context, {LANE, 0}, false, {HIT_A, COLLECTED_A});
    r.rules = {&a};
    // A light that stays is collected at every hit and keeps its style and its period.
    r.action(0, [&] { a.light(2, 9, 0, Shot::BLINK | Shot::STAY, 250); });
    r.hit(LANE, 100, 0);
    r.hit(LANE, 200, 0);
    TEST_ASSERT_EQUAL_size_t(2, r.count(COLLECTED_A));
    TEST_ASSERT_TRUE(a.lit());
    TEST_ASSERT_EQUAL_UINT8(Shot::BLINK | Shot::STAY, a.marks().marks[0].style);
    TEST_ASSERT_EQUAL_UINT16(250, a.marks().marks[0].periodMs);
    // Lit again without it, the next hit puts it out.
    r.action(300, [&] { a.light(2, 9); });
    r.hit(LANE, 400, 0);
    TEST_ASSERT_FALSE(a.lit());
}

static void testAwardSkip() {
    Rig r;
    AwardList list(r.context, 3, AwardList::Order::LISTED, GIVEN);
    // A pass skips the award it would give and raises nothing.
    r.action(0, [&] {
        list.skip();
        list.skip();
    });
    TEST_ASSERT_EQUAL_size_t(0, r.count(GIVEN));
    TEST_ASSERT_EQUAL_UINT8(2, list.upcoming());
    r.action(10, [&] { list.next(); });
    TEST_ASSERT_EQUAL_INT32(2, r.last(GIVEN).value);
    TEST_ASSERT_EQUAL_UINT8(0, list.upcoming());
}

static void testGroupLayers() {
    Rig r;
    Shot a(r.context, {LANE, 0}, false, {HIT_A, COLLECTED_A});
    Shot b(r.context, {LANE, 1}, false, {HIT_B, COLLECTED_B});
    Shot c(r.context, {LANE, 2}, false, {HIT_C, COLLECTED_C});
    Shot* const shots[] = {&a, &b, &c};
    ShotGroup group(r.context, shots, 3, {COMPLETE, CLEARED});
    r.rules = {&a, &b, &c, &group};

    // Each layer completes the group with the lights it lit, whatever the other layers lit.
    r.action(0, [&] { group.lightAll(0, 1, 0); });
    TEST_ASSERT_EQUAL_size_t(1, r.count(COMPLETE));
    TEST_ASSERT_EQUAL_UINT8(1, r.last(COMPLETE).layer);
    r.action(10, [&] { a.light(2, 4, 5); });
    TEST_ASSERT_EQUAL_size_t(1, r.count(COMPLETE));
    TEST_ASSERT_EQUAL_UINT8(1, group.litCount(4));
    TEST_ASSERT_EQUAL_UINT8(3, group.litCount(1));
    // A hit collects the top layer's light for that layer, which clears the group for it alone.
    r.hit(LANE, 20, 0);
    TEST_ASSERT_EQUAL_UINT8(4, r.last(COLLECTED_A).layer);
    TEST_ASSERT_EQUAL_size_t(1, r.count(CLEARED));
    TEST_ASSERT_EQUAL_UINT8(4, r.last(CLEARED).layer);
    TEST_ASSERT_TRUE(a.litBy(1));
    // A random light takes a shot the layer has not lit, though another layer lit it.
    r.action(30, [&] {
        a.release(1);
        b.release(1);
        a.light(0, 4, 5);
        b.light(0, 4, 5);
        c.light(0, 4, 5);
    });
    r.action(40, [&] { group.lightRandom(3, 1, 0); });
    TEST_ASSERT_EQUAL_UINT8(2, group.litCount(1));
    r.action(50, [&] { group.releaseAll(1); });
    TEST_ASSERT_EQUAL_size_t(2, r.count(CLEARED));
    TEST_ASSERT_EQUAL_UINT8(1, r.last(CLEARED).layer);
}

static void testAwardList() {
    Rig r;
    AwardList ordered(r.context, 3, AwardList::Order::LISTED, GIVEN);
    TEST_ASSERT_EQUAL_UINT8(0, ordered.upcoming());
    std::vector<uint8_t> given;
    for (int i = 0; i < 7; ++i) {
        given.push_back(ordered.next());
    }
    const std::vector<uint8_t> inOrder = {0, 1, 2, 0, 1, 2, 0};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(inOrder.data(), given.data(), 7);
    TEST_ASSERT_EQUAL_UINT8(1, ordered.upcoming());
    // The awards were given outside a handler, so the next event hands their events on.
    r.hit(SCOOP, 0);
    TEST_ASSERT_EQUAL_size_t(7, r.count(GIVEN));
    TEST_ASSERT_EQUAL_INT32(0, r.last(GIVEN).value);

    // Each round of a shuffled list gives every award once, and no round opens with the award
    // that closed the round before.
    AwardList shuffled(r.context, 5, AwardList::Order::SHUFFLED, NO_EVENT);
    shuffled.resetAll();
    std::vector<uint8_t> first;
    uint8_t previous = 255;
    for (int round = 0; round < 20; ++round) {
        bool seen[5] = {};
        for (int i = 0; i < 5; ++i) {
            const uint8_t upcoming = shuffled.upcoming();
            const uint8_t award = shuffled.next();
            TEST_ASSERT_EQUAL_UINT8(upcoming, award);
            TEST_ASSERT_TRUE(award < 5);
            TEST_ASSERT_FALSE(seen[award]);
            seen[award] = true;
            if (i == 0) {
                TEST_ASSERT_NOT_EQUAL(previous, award);
            }
            previous = award;
            first.push_back(award);
        }
    }
    // The same seed deals the same rounds.
    r.variables.startGame(1);
    shuffled.resetAll();
    for (uint8_t award : first) {
        TEST_ASSERT_EQUAL_UINT8(award, shuffled.next());
    }

    // A weighted list gives an award more often the more weight it has, never an award of weight
    // 0, and never the same award twice in a row.
    const uint8_t weights[] = {6, 3, 1, 0};
    AwardList mystery(r.context, 4, AwardList::Order::WEIGHTED, NO_EVENT, weights);
    r.variables.startGame(1);
    mystery.resetAll();
    std::vector<uint8_t> draws;
    int counts[4] = {};
    for (int i = 0; i < 2000; ++i) {
        const uint8_t upcoming = mystery.upcoming();
        const uint8_t award = mystery.next();
        TEST_ASSERT_EQUAL_UINT8(upcoming, award);
        TEST_ASSERT_TRUE(award < 4);
        if (!draws.empty()) {
            TEST_ASSERT_NOT_EQUAL(draws.back(), award);
        }
        draws.push_back(award);
        ++counts[award];
    }
    TEST_ASSERT_EQUAL_INT(0, counts[3]);
    TEST_ASSERT_TRUE(counts[0] > counts[1] && counts[1] > counts[2] && counts[2] > 0);
    // The same seed draws the same awards.
    r.variables.startGame(1);
    mystery.resetAll();
    for (uint8_t award : draws) {
        TEST_ASSERT_EQUAL_UINT8(award, mystery.next());
    }

    // Where only one award has a weight, it goes out every time. Weights that are all 0 give
    // every award the same weight.
    const uint8_t single[] = {0, 5, 0};
    AwardList only(r.context, 3, AwardList::Order::WEIGHTED, NO_EVENT, single);
    only.resetAll();
    for (int i = 0; i < 5; ++i) {
        TEST_ASSERT_EQUAL_UINT8(1, only.next());
    }
    const uint8_t none[] = {0, 0, 0};
    AwardList even(r.context, 3, AwardList::Order::WEIGHTED, NO_EVENT, none);
    even.resetAll();
    bool seen[3] = {};
    for (int i = 0; i < 30; ++i) {
        seen[even.next()] = true;
    }
    TEST_ASSERT_TRUE(seen[0] && seen[1] && seen[2]);
}

static void testConditions() {
    Rig r;
    Gate gate;
    r.context.conditions = &gate;
    const EventMatch counts[] = {{LANE, EventMatch::ANY, 0}, {TARGET, EventMatch::ANY}};
    Counter counter(r.context, counts, 2, 5, false, {COUNTED, COUNT_DONE});
    r.rules = {&counter};
    gate.open[0] = false;
    r.hit(LANE, 1);
    TEST_ASSERT_EQUAL_INT32(0, counter.value());
    r.hit(TARGET, 2);
    gate.open[0] = true;
    r.hit(LANE, 3);
    TEST_ASSERT_EQUAL_INT32(2, counter.value());
    // advance() counts as an event does and completes at the target.
    r.action(4, [&] { counter.advance(); });
    TEST_ASSERT_EQUAL_INT32(3, r.last(COUNTED).value);
    TEST_ASSERT_EQUAL_UINT8(0, r.last(COUNTED).source);
    r.action(5, [&] {
        counter.advance();
        counter.advance();
    });
    TEST_ASSERT_EQUAL_size_t(1, r.count(COUNT_DONE));
    r.action(6, [&] { counter.advance(); });
    TEST_ASSERT_EQUAL_size_t(5, r.count(COUNTED));

    const EventMatch steps[] = {{LANE, 0}, {LANE, 1, 1}, {LANE, 2}};
    Accrual accrual(r.context, steps, 3, false, {ADVANCED, ACCRUAL_DONE});
    r.rules = {&accrual};
    gate.open[1] = false;
    r.hit(LANE, 10, 1);
    TEST_ASSERT_EQUAL_UINT8(0, accrual.collected());
    // collect() takes the step named, and a step past the last the first one missing.
    r.action(11, [&] { accrual.collect(2); });
    TEST_ASSERT_TRUE(accrual.holds(2));
    r.action(12, [&] { accrual.collect(Accrual::STEPS_MAX); });
    TEST_ASSERT_TRUE(accrual.holds(0));
    r.action(13, [&] { accrual.collect(2); });
    TEST_ASSERT_EQUAL_size_t(2, r.count(ADVANCED));
    r.action(14, [&] { accrual.collect(Accrual::STEPS_MAX); });
    TEST_ASSERT_EQUAL_size_t(1, r.count(ACCRUAL_DONE));
}

static void testSequenceRuns() {
    Rig r;
    const EventMatch steps[] = {
        {LANE, EventMatch::ANY}, {RAMP, EventMatch::ANY}, {SCOOP, EventMatch::ANY}};
    const EventMatch breaks[] = {{TARGET, EventMatch::ANY}};
    Sequence any(r.context, steps, 3, false, 0, false, {RUN_ADVANCED, RUN_DONE, RUN_BROKEN}, breaks,
                 1);
    r.rules = {&any};
    // Each event counts once, and a run without a window waits as long as it takes.
    r.hit(SCOOP, 100);
    r.hit(SCOOP, 200);
    r.hit(LANE, 60000);
    TEST_ASSERT_EQUAL_UINT16(2, any.length());
    // A break event ends the run.
    r.hit(TARGET, 60100);
    TEST_ASSERT_EQUAL_size_t(1, r.count(RUN_BROKEN));
    TEST_ASSERT_EQUAL_UINT16(0, any.length());
    // A break event without a run breaks nothing.
    r.hit(TARGET, 60200);
    TEST_ASSERT_EQUAL_size_t(1, r.count(RUN_BROKEN));
    r.hit(RAMP, 61000);
    r.hit(LANE, 62000);
    r.hit(SCOOP, 63000);
    TEST_ASSERT_EQUAL_size_t(1, r.count(RUN_DONE));
    TEST_ASSERT_FALSE(any.following());
}

static void testAwardWhen() {
    Rig r;
    Gate gate;
    r.context.conditions = &gate;
    const uint16_t when[] = {EventMatch::ALWAYS, 1, 2};
    AwardList listed(r.context, 3, AwardList::Order::LISTED, GIVEN, nullptr, when);
    gate.open[1] = false;
    TEST_ASSERT_EQUAL_UINT8(0, listed.upcoming());
    TEST_ASSERT_EQUAL_UINT8(0, listed.next());
    TEST_ASSERT_EQUAL_UINT8(2, listed.upcoming());
    TEST_ASSERT_EQUAL_UINT8(2, listed.next());
    // The award passed over stays in the round and goes out once it opens.
    gate.open[1] = true;
    TEST_ASSERT_EQUAL_UINT8(1, listed.next());
    TEST_ASSERT_EQUAL_UINT8(0, listed.next());

    // A weighted list draws only among the awards open.
    const uint8_t weights[] = {5, 5, 5};
    AwardList weighted(r.context, 3, AwardList::Order::WEIGHTED, NO_EVENT, weights, when);
    weighted.resetAll();
    gate.open[2] = false;
    for (int i = 0; i < 20; ++i) {
        TEST_ASSERT_NOT_EQUAL(2, weighted.next());
    }

    // With no award open, the list gives nothing and raises nothing.
    const uint16_t shut[] = {1, 2};
    AwardList closed(r.context, 2, AwardList::Order::SHUFFLED, GIVEN, nullptr, shut);
    closed.resetAll();
    gate.open[1] = false;
    // The awards given before go on with the next event.
    r.hit(SCOOP, 0);
    r.raised.clear();
    TEST_ASSERT_EQUAL_UINT8(AwardList::NONE, closed.next());
    r.hit(SCOOP, 0);
    TEST_ASSERT_EQUAL_size_t(0, r.count(GIVEN));
}

static void testGroupEvents() {
    Rig r;
    Shot a(r.context, {LANE, 0}, false, {HIT_A, COLLECTED_A});
    Shot b(r.context, {LANE, 1}, false, {HIT_B, COLLECTED_B});
    Shot c(r.context, {LANE, 2}, false, {HIT_C, COLLECTED_C});
    Shot* const shots[] = {&a, &b, &c};
    ShotGroup group(r.context, shots, 3, {COMPLETE, CLEARED, RUN_ADVANCED, RUN_DONE});
    r.rules = {&a, &b, &c, &group};
    r.hit(LANE, 10, 2);
    TEST_ASSERT_EQUAL_size_t(1, r.count(RUN_ADVANCED));
    TEST_ASSERT_EQUAL_UINT8(2, r.last(RUN_ADVANCED).source);
    TEST_ASSERT_EQUAL_size_t(0, r.count(RUN_DONE));
    r.action(20, [&] { b.light(3, 1); });
    r.hit(LANE, 30, 1);
    TEST_ASSERT_EQUAL_size_t(1, r.count(RUN_DONE));
    TEST_ASSERT_EQUAL_UINT8(1, r.last(RUN_DONE).source);
    TEST_ASSERT_EQUAL_INT32(3, r.last(RUN_DONE).value);

    // Roving the layer of key 2 moves its light and leaves the light of key 1.
    r.action(40, [&] {
        a.light(4, 1);
        a.light(5, 2, 1);
    });
    r.action(50, [&] { group.rove(2); });
    TEST_ASSERT_TRUE(a.lit());
    TEST_ASSERT_EQUAL_UINT8(1, a.key());
    TEST_ASSERT_TRUE(b.lit());
    TEST_ASSERT_EQUAL_UINT8(2, b.key());
    TEST_ASSERT_EQUAL_UINT8(5, b.color());
}

static void testHears() {
    EventMask none;
    none.add(NO_EVENT);
    TEST_ASSERT_TRUE(none.bits == 0);
    Rig r;
    Shot a(r.context, {LANE, 0}, false, {HIT_A, COLLECTED_A});
    Shot b(r.context, {TARGET, 1}, false, {HIT_B, COLLECTED_B});
    Shot* const shots[] = {&a, &b};
    ShotGroup group(r.context, shots, 2, {COMPLETE, CLEARED});
    const EventMatch counts[] = {{RAMP, EventMatch::ANY}};
    Counter counter(r.context, counts, 1, 3, false, {COUNTED, COUNT_DONE});
    const EventMatch steps[] = {{SCOOP, EventMatch::ANY}};
    Accrual accrual(r.context, steps, 1, false, {ADVANCED, ACCRUAL_DONE});
    const EventMatch breaks[] = {{TARGET, EventMatch::ANY}};
    Sequence sequence(r.context, steps, 1, true, 0, false, {RUN_ADVANCED, RUN_DONE, RUN_BROKEN},
                      breaks, 1);
    EventMask shot;
    a.hears(shot);
    TEST_ASSERT_TRUE(shot.has(LANE));
    TEST_ASSERT_FALSE(shot.has(TARGET));
    EventMask members;
    group.hears(members);
    TEST_ASSERT_TRUE(members.has(HIT_A) && members.has(COLLECTED_A) && members.has(HIT_B) &&
                     members.has(COLLECTED_B));
    TEST_ASSERT_FALSE(members.has(LANE));
    EventMask counted;
    counter.hears(counted);
    TEST_ASSERT_TRUE(counted.has(RAMP));
    TEST_ASSERT_FALSE(counted.has(SCOOP));
    EventMask collected;
    accrual.hears(collected);
    TEST_ASSERT_TRUE(collected.has(SCOOP));
    TEST_ASSERT_FALSE(collected.has(RAMP));
    EventMask followed;
    sequence.hears(followed);
    TEST_ASSERT_TRUE(followed.has(SCOOP) && followed.has(TARGET));
    TEST_ASSERT_FALSE(followed.has(LANE));
    // An event whose id lies a whole set above LANE shares its place, so it reaches the shot,
    // which leaves it alone.
    const EventId alias = EventId(LANE + EventMask::BITS);
    TEST_ASSERT_TRUE(shot.has(alias));
    r.rules = {&a};
    r.hit(alias, 10, 0);
    TEST_ASSERT_EQUAL_size_t(0, r.count(HIT_A));
    r.hit(LANE, 20, 0);
    TEST_ASSERT_EQUAL_size_t(1, r.count(HIT_A));
}

static void testGroupNewGame() {
    Rig r;
    Shot a(r.context, {LANE, 0}, false, {HIT_A, COLLECTED_A});
    Shot b(r.context, {TARGET, 1}, false, {HIT_B, COLLECTED_B});
    Shot* const shots[] = {&a, &b};
    ShotGroup group(r.context, shots, 2, {COMPLETE, CLEARED});
    r.rules = {&a, &b, &group};
    // The game ends while the second player is up.
    r.player(1, 0);
    r.action(100, [&] { group.lightAll(0, 1); });
    TEST_ASSERT_EQUAL_size_t(1, r.count(COMPLETE));
    // The next game starts with the first player, as the interpreter starts it.
    r.action(200, [&] {
        r.variables.startGame(2);
        for (Rule* rule : r.rules) {
            rule->resetAll();
        }
        group.lightAll(0, 1);
    });
    TEST_ASSERT_EQUAL_size_t(2, r.count(COMPLETE));
}

static void testTimesGiven() {
    Rig r;
    GameTimer timer(r.context, 1000, 0, {DONE, TICK});
    r.rules = {&timer};
    r.action(0, [&] { timer.start(3000); });
    r.at(2999);
    TEST_ASSERT_EQUAL_size_t(0, r.count(DONE));
    r.at(3000);
    TEST_ASSERT_EQUAL_size_t(1, r.count(DONE));
    r.action(4000, [&] { timer.start(); });
    r.action(4500, [&] { timer.restart(200); });
    r.at(4700);
    TEST_ASSERT_EQUAL_size_t(2, r.count(DONE));
    r.action(5000, [&] { timer.start(); });
    r.at(6000);
    TEST_ASSERT_EQUAL_size_t(3, r.count(DONE));

    const uint8_t value = r.variables.declare("value", Scope::BALL, 0);
    const uint16_t slot = r.variables.slot(value);
    HurryUp hurry(r.context, slot, 1000, 0, 1000, HURRY_DONE);
    r.rules = {&hurry};
    r.action(10000, [&] { hurry.start(800, 400, 400); });
    TEST_ASSERT_EQUAL_INT64(800, r.variables.get(slot));
    r.at(10400);
    TEST_ASSERT_EQUAL_INT64(400, r.variables.get(slot));
    TEST_ASSERT_EQUAL_size_t(1, r.count(HURRY_DONE));
    r.action(11000, [&] { hurry.start(); });
    r.at(12000);
    TEST_ASSERT_EQUAL_INT64(0, r.variables.get(slot));
}

static void testPlayers() {
    Rig r;
    GameTimer timer(r.context, 1000, 0, {DONE, TICK});
    Counter counter(r.context, nullptr, 0, 5, false, {COUNTED, COUNT_DONE});
    const EventMatch lanes[] = {{LANE, EventMatch::ANY}};
    Counter laneCount(r.context, lanes, 1, 5, false, {COUNTED, COUNT_DONE});
    Shot a(r.context, {LANE, 0}, false, {HIT_A, COLLECTED_A});
    Shot b(r.context, {LANE, 1}, false, {HIT_B, COLLECTED_B});
    Shot* const shots[] = {&a, &b};
    ShotGroup group(r.context, shots, 2, {COMPLETE, CLEARED});
    const uint8_t jackpot = r.variables.declare("jackpot", Scope::BALL, 0);
    HurryUp hurry(r.context, r.variables.slot(jackpot), 1000, 0, 1000, HURRY_DONE);
    r.rules = {&timer, &counter, &laneCount, &a, &b, &group, &hurry};

    r.action(0, [&] {
        timer.start();
        hurry.start();
        group.lightAll(0, 1);
    });
    r.hit(LANE, 100, 1);
    TEST_ASSERT_EQUAL_INT32(1, laneCount.value());
    const size_t complete = r.count(COMPLETE);

    // Player 2 comes up at 400 ms. Player 1's timer and hurry-up stand still.
    r.player(1, 400);
    TEST_ASSERT_EQUAL_size_t(complete, r.count(COMPLETE));
    TEST_ASSERT_EQUAL_size_t(0, r.count(CLEARED));
    TEST_ASSERT_FALSE(timer.running());
    TEST_ASSERT_EQUAL_INT32(0, laneCount.value());
    TEST_ASSERT_FALSE(a.lit());
    TEST_ASSERT_EQUAL_INT64(0, r.variables.get(r.variables.slot(jackpot)));
    r.hit(LANE, 500, 0);
    r.hit(LANE, 600, 0);
    TEST_ASSERT_EQUAL_INT32(2, laneCount.value());
    TEST_ASSERT_EQUAL_size_t(0, r.count(COLLECTED_A));
    r.at(5000);
    TEST_ASSERT_EQUAL_size_t(0, r.count(DONE));
    TEST_ASSERT_EQUAL_size_t(0, r.count(HURRY_DONE));

    // Player 1 comes back at 5000 ms with 600 ms left on the timer.
    r.player(0, 5000);
    TEST_ASSERT_EQUAL_size_t(complete, r.count(COMPLETE));
    TEST_ASSERT_TRUE(a.lit());
    TEST_ASSERT_FALSE(b.lit());
    TEST_ASSERT_EQUAL_INT32(1, laneCount.value());
    TEST_ASSERT_EQUAL_UINT32(600, timer.remainingMs());
    TEST_ASSERT_EQUAL_INT64(600, r.variables.get(r.variables.slot(jackpot)));
    r.at(5599);
    TEST_ASSERT_EQUAL_size_t(0, r.count(DONE));
    r.at(5600);
    TEST_ASSERT_EQUAL_size_t(1, r.count(DONE));
    TEST_ASSERT_EQUAL_size_t(1, r.count(HURRY_DONE));
    TEST_ASSERT_EQUAL_INT64(0, r.variables.get(r.variables.slot(jackpot)));

    // A reset of the player up leaves the others' states.
    laneCount.reset();
    TEST_ASSERT_EQUAL_INT32(0, laneCount.value());
    r.player(1, 6000);
    TEST_ASSERT_EQUAL_INT32(2, laneCount.value());
    laneCount.resetAll();
    TEST_ASSERT_EQUAL_INT32(0, laneCount.value());
    TEST_ASSERT_EQUAL_INT32(0, counter.value());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testTimer);
    RUN_TEST(testTimerChanges);
    RUN_TEST(testHurryUp);
    RUN_TEST(testCounter);
    RUN_TEST(testAccrual);
    RUN_TEST(testSequence);
    RUN_TEST(testShot);
    RUN_TEST(testShotGroup);
    RUN_TEST(testGroupLayers);
    RUN_TEST(testAwardSkip);
    RUN_TEST(testLightStyle);
    RUN_TEST(testAwardList);
    RUN_TEST(testConditions);
    RUN_TEST(testSequenceRuns);
    RUN_TEST(testAwardWhen);
    RUN_TEST(testGroupEvents);
    RUN_TEST(testTimesGiven);
    RUN_TEST(testGroupNewGame);
    RUN_TEST(testPlayers);
    RUN_TEST(testHears);
    return UNITY_END();
}
