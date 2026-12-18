// Reports every ball that leaves play through the drain. The beam across the drain sits on the IR
// board's channel whose entry of ir.channels names the drain. The IR driver tells this driver every
// break and every clear beam from the converters' interrupt, and this driver publishes BALL_DRAINED
// there, so no ball passes unseen however busy the main loop is.
//
// The driver also reports the beam failed once it has stayed broken far longer than a passing
// ball keeps it broken.
//
// Design: docs/firmware/drivers/break-beam.md.
#pragma once
#include <Arduino.h>
#include "core/event-queue.h"
#include "drivers/driver-base.h"
#include "drivers/input-pull.h"

class IrSensing;

class BreakBeamDriver : public Driver {
public:
    /// model/parts/break-beam/figures.py, t_dead: a beam clear for less than this between two
    /// breaks still belongs to the same crossing
    static constexpr uint32_t DEAD_US = 10000;
    /// model/parts/break-beam/figures.py, t_blocked_fail: a beam broken this long has failed
    static constexpr uint32_t FAIL_MS = 5000;
    static constexpr uint8_t GATE = 0;   // the source of BALL_DRAINED, the build's one gate

    /// Creates a driver that takes the beam from @p ir and publishes into @p queue.
    ///
    /// @param queue  The event queue that begin() attaches BALL_DRAINED to.
    /// @param ir     The IR driver whose channel for the drain carries the beam.
    BreakBeamDriver(EventQueue& queue, IrSensing& ir) : queue(queue), ir(ir) {}

    /// Listens to the IR channel for the drain and publishes BALL_DRAINED from then on.
    ///
    /// A break counts as a ball only after the beam has been clear for DEAD_US, so the flicker at
    /// the beam's edge as a ball enters or leaves gives one event. A second call returns what the
    /// first returned.
    ///
    /// @return  False when no entry of ir.channels with figures names the drain, when the event
    /// queue takes no
    ///          further queue, or when another break beam driver has begun, which holds the IR
    ///          driver's one listener.
    /// @note    The main task calls it before the main loop, after the IR driver's begin().
    bool begin() override;

    /// Gets whether something blocks the beam, as the IR driver's state of the channel gives it.
    ///
    /// @return  False before begin() and after a failed begin().
    /// @note    Any task or interrupt may call it.
    bool blocked() const;

    /// Gets the IR channel the beam sits on.
    ///
    /// @param channel  Receives the channel's number.
    /// @return         False before begin() and after a failed begin().
    bool irChannel(uint8_t& channel) const;

    /// Fakes the beam, so a computer drives it on a Teensy without the machine around it.
    ///
    /// UP fakes the channel's ball value and reads as a broken beam, DOWN fakes its clear value,
    /// and NONE hands the channel its sensor's values again. The IR driver takes the faked value
    /// through its thresholds as a sensor's.
    ///
    /// @return  False before begin(), after a failed begin(), and where the IR driver refuses the
    ///          fake.
    /// @note    The main loop calls it.
    bool pull(InputPull pull);

    /// Gets part 0 as failed while the beam has stayed broken for FAIL_MS, counted from the
    /// break or from begin(), whichever came later.
    ///
    /// The part works again once the beam is clear. The code is always 0.
    Fault failed() const override;

private:
    /// drain.md: the machine has two balls, which drain at most once each between two passes of
    /// the main loop. The queue holds twice that, a power of two
    static constexpr uint32_t QUEUE_DEPTH = 4;

    /// Takes a change of the IR channel and publishes BALL_DRAINED for a new crossing.
    ///
    /// @note  Runs in the converters' interrupt.
    static void onIr(void* self, bool ball, uint32_t nowUs);

    /// Takes a break or a clear beam at @p now.
    void take(bool isBroken, uint32_t now);

    EventQueue& queue;
    IrSensing& ir;
    uint8_t beamChannel = 0;
    DriverEvent storage[QUEUE_DEPTH] = {};
    EventQueue::Producer* out = nullptr;
    bool begun = false;
    bool begunOk = false;
    volatile uint32_t clearedUs = 0;   // nowUs() when the beam last cleared
    volatile uint32_t brokenUs = 0;    // nowUs() when the beam last broke
    volatile bool broken = false;      // the last change the IR driver gave was a break
};
