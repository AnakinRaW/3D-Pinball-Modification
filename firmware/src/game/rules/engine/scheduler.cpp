#include "scheduler.h"
#include "core/clock.h"
#include "logging/debug-log.h"

void Scheduler::clear() {
    head = 0;
    queued = 0;
    timerCount = 0;
    current = 0;
    lost = 0;
}

bool Scheduler::raise(EventId id, int32_t value, uint8_t source, uint8_t layer) {
    if (id == NO_EVENT) {
        return true;
    }
    if (queued >= QUEUE) {
        ++lost;
        DEBUG_LOG("Scheduler::raise: queue full, event %u dropped\n", unsigned(id));
        return false;
    }
    queue[(head + queued) % QUEUE] = RuleEvent{current, id, source, value, layer};
    ++queued;
    return true;
}

bool Scheduler::start(TimerClient& client, uint8_t tag, uint32_t due) {
    cancel(client, tag);
    if (timerCount >= TIMERS) {
        DEBUG_LOG("Scheduler::start: all %u timers run\n", unsigned(TIMERS));
        return false;
    }
    // A timer goes behind every timer due at the same time, so equal times fire in the order
    // they were started.
    uint8_t at = timerCount;
    while (at > 0 && before(due, timerList[at - 1].due)) {
        timerList[at] = timerList[at - 1];
        --at;
    }
    timerList[at] = Timer{due, &client, tag};
    ++timerCount;
    return true;
}

void Scheduler::cancel(const TimerClient& client, uint8_t tag) {
    for (uint8_t i = 0; i < timerCount; ++i) {
        if (timerList[i].client == &client && timerList[i].tag == tag) {
            for (uint8_t j = i; j + 1 < timerCount; ++j) {
                timerList[j] = timerList[j + 1];
            }
            --timerCount;
            return;
        }
    }
}

void Scheduler::cancelAll(const TimerClient& client) {
    uint8_t kept = 0;
    for (uint8_t i = 0; i < timerCount; ++i) {
        if (timerList[i].client != &client) {
            timerList[kept++] = timerList[i];
        }
    }
    timerCount = kept;
}

bool Scheduler::due(const TimerClient& client, uint8_t tag, uint32_t& at) const {
    for (uint8_t i = 0; i < timerCount; ++i) {
        if (timerList[i].client == &client && timerList[i].tag == tag) {
            at = timerList[i].due;
            return true;
        }
    }
    return false;
}

void Scheduler::deliver(const RuleEvent& e) {
    advance(e.time);
    current = e.time;
    target.handle(e);
    drain();
}

void Scheduler::advance(uint32_t now) {
    for (uint16_t fires = 0; fires < FIRES_PER_CALL; ++fires) {
        if (timerCount == 0 || before(now, timerList[0].due)) {
            return;
        }
        const Timer t = timerList[0];
        for (uint8_t j = 0; j + 1 < timerCount; ++j) {
            timerList[j] = timerList[j + 1];
        }
        --timerCount;
        current = t.due;
        t.client->fired(t.tag, t.due);
        drain();
    }
    DEBUG_LOG("Scheduler::advance: %u timers fired, the rest wait\n", unsigned(FIRES_PER_CALL));
}

void Scheduler::drain() {
    for (uint16_t handed = 0; queued > 0; ++handed) {
        if (handed >= EVENTS_PER_CAUSE) {
            lost += queued;
            DEBUG_LOG("Scheduler: a chain past %u events, %u dropped\n", unsigned(EVENTS_PER_CAUSE),
                      unsigned(queued));
            queued = 0;
            return;
        }
        const RuleEvent e = queue[head];
        head = static_cast<uint8_t>((head + 1) % QUEUE);
        --queued;
        target.handle(e);
    }
}
