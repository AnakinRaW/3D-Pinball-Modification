// Fires the machine's four solenoid coils and keeps every coil from being held in. A pin interrupt
// fires a sensed solenoid's coil the moment a ball closes its contact and then publishes
// SOLENOID_HIT, so a bumper answers the ball however busy the main loop is. The game fires any coil
// with fire(), the unsensed one only that way.
//
// The driver tick ends every pull after its pull time, and a coil fires again only after its
// cool-down. overdue() names a coil the tick has failed to end, so the main loop can stop feeding
// the watchdog. The driver also reports a sensed solenoid failed once its contact has stayed closed
// far longer than a ball touches the shell.
//
// Design: docs/firmware/drivers/solenoid.md.
#pragma once
#include <Arduino.h>
#include "core/event-queue.h"
#include "core/watchdog-guard.h"
#include "drivers/driver-base.h"
#include "drivers/input-pull.h"

class SolenoidDriver : public Driver, public WatchdogCondition {
private:
    static constexpr uint32_t US_PER_MS = 1000;

public:
    /// The coils: 0 to 2 are the bumpers bumper-1 to bumper-3 of the playfield drawing, and 3 is
    /// the scoop.
    static constexpr uint8_t COILS = 4;   // solenoid design: four channels
    /// The bumpers' contacts, sensed solenoid 0 to 2 for coil 0 to 2.
    static constexpr uint8_t SENSES = 3;   // solenoid design: three sense channels
    /// The longest pull solenoid.pull_ms allows.
    static constexpr uint32_t PULL_MAX_MS = 200;   // solenoid model: t_on_max
    /// solenoid.pull_ms.0 to solenoid.pull_ms.2's default, the bumpers' pull.
    static constexpr uint32_t PULL_BUMPER_MS = 50;   // solenoid model: t_on_bumper
    /// solenoid.pull_ms.3's default, the scoop's pull.
    static constexpr uint32_t PULL_SCOOP_MS = 100;   // solenoid model: t_on_scoop
    /// The shortest solenoid.pull_ms, one period of the driver tick that ends a pull.
    static constexpr uint32_t PULL_MIN_MS = DriverTick::PERIOD_US / US_PER_MS;
    /// The cool-down after a pull, and how long a contact stays open before its closing fires the
    /// coil again.
    static constexpr uint32_t COOL_US = 10000;   // solenoid model: t_rearm
    /// How far past PULL_MAX_MS a coil counts as overdue.
    static constexpr uint32_t LATE_US = 1000;   // solenoid model: t_late
    /// How long a contact stays closed before it counts as failed.
    static constexpr uint32_t FAIL_MS = 2000;   // solenoid model: t_contact_fail
    /// The config's solenoid.pull_ms.0 to solenoid.pull_ms.3, PULL_BUMPER_MS for the bumpers and
    /// PULL_SCOOP_MS for the scoop by default.
    struct Settings {
        uint32_t pullMs[COILS] = {PULL_BUMPER_MS, PULL_BUMPER_MS, PULL_BUMPER_MS, PULL_SCOOP_MS};
    };

    /// Creates a driver that publishes into @p queue and ends its pulls on @p tick.
    ///
    /// @param queue  The event queue that begin() attaches SOLENOID_HIT to.
    /// @param tick   The driver tick that begin() attaches the end of every pull to.
    SolenoidDriver(EventQueue& queue, DriverTick& tick) : queue(queue), tick(tick) {}

    /// Drives every trigger pin low, pulls every coil once and starts watching the contacts.
    ///
    /// The pulls run one after another, each at its pull time and followed by its cool-down, so
    /// the supply carries one coil at a time. begin() waits PULL_MAX_MS, LATE_US and COOL_US
    /// together for each coil. The contacts stay disarmed until
    /// arm(). A second call returns what the first returned and pulls no coil.
    ///
    /// @return  False when another solenoid driver has begun, when the event queue takes no
    ///          further queue, when the driver tick is full, or when a coil of the start-up pulls
    ///          is still on LATE_US past PULL_MAX_MS. After false, no call of this driver fires
    ///          a coil. A driver that failed after taking the pins leaves every trigger pin low,
    ///          and a later driver may begin.
    /// @note    The main task calls it before the main loop.
    bool begin() override;

    /// Takes each coil's pull time.
    ///
    /// A pull time outside PULL_MIN_MS to PULL_MAX_MS counts as the nearer end. Without a call,
    /// every coil pulls for its default in Settings.
    ///
    /// @param settings  The pull times in milliseconds, in the order of the trigger pins.
    /// @note            The main task calls it, before or after begin().
    void configure(const Settings& settings);

    /// Starts a pull of a coil, which the driver tick ends after the coil's pull time.
    ///
    /// The pull lasts from one tick period less than the pull time up to the pull time.
    ///
    /// @param coil  The coil, 0 to 2 for bumper-1 to bumper-3 and 3 for the scoop.
    /// @return      False while the coil is on or cools down, for a coil past the last, and before
    ///              or after a failed begin().
    /// @note        The main task calls it. It blocks every interrupt for the few instructions a
    ///              pull's start takes, since the contacts' interrupts start pulls as well.
    bool fire(uint8_t coil);

    /// Arms the contacts of the sensed solenoids, or disarms them with false.
    ///
    /// A disarmed contact neither fires its coil nor publishes SOLENOID_HIT. It still counts
    /// toward failed(). The contacts are disarmed until the first call.
    ///
    /// @note  Any task may call it.
    void arm(bool armed) { this->armed = armed; }

    /// Gets whether the contacts are armed, as arm() set them last.
    bool isArmed() const { return armed; }

    /// Gets a coil's pull time as configure() held it inside its range.
    ///
    /// @param coil  The coil, 0 to 3. A coil past the last gets 0.
    /// @note        Any task may call it.
    uint32_t pullMs(uint8_t coil) const { return coil < COILS ? pullUs[coil] / US_PER_MS : 0; }

    /// Gets how many pulls a coil has started, from fire(), from its contact and at the start.
    ///
    /// @param coil  The coil, 0 to 3. A coil past the last gets 0.
    /// @return      The count, which wraps to 0 past UINT32_MAX.
    /// @note        Any task may call it.
    uint32_t pulls(uint8_t coil) const { return coil < COILS ? started[coil] : 0; }

    /// Gets the coils that have been on for longer than PULL_MAX_MS and LATE_US together, one bit
    /// each, bit 0 for coil 0.
    ///
    /// @return  0 while every coil is off or inside its pull, and 0 for a driver that holds no
    ///          trigger pins.
    /// @note    Any task may call it.
    uint8_t overdue() const override;

    /// Gets whether a ball closes the contact of a sensed solenoid, read from its pin at the call.
    ///
    /// @param solenoid  The sensed solenoid, 0 to 2.
    /// @return          False for a solenoid past the last, and before or after a failed begin().
    /// @note            Any task or interrupt may call it.
    bool ballOn(uint8_t solenoid) const;

    /// Sets the Teensy's pull on a sense line, so a computer fakes a ball on a contact on a Teensy
    /// with nothing on the line.
    ///
    /// UP reads as a ball on the contact and DOWN as none, and the line's interrupt takes the
    /// change as from the contact, which pulls the coil. NONE sets the line up as begin() does.
    ///
    /// @param solenoid  The sensed solenoid, 0 to 2.
    /// @return          False for a solenoid past the last, and before or after a failed begin().
    /// @note            The main loop calls it.
    bool pullSense(uint8_t solenoid, InputPull pull);

    /// Gets each sensed solenoid whose contact has stayed closed for FAIL_MS as failed, bit 0 for
    /// solenoid 0.
    ///
    /// A contact closed at begin() counts from begin(). The part works again once its contact
    /// opens. The code is always 0.
    Fault failed() const override;

private:
    static constexpr uint32_t PULL_MAX_US = PULL_MAX_MS * US_PER_MS;
    static constexpr uint32_t PULL_BUMPER_US = PULL_BUMPER_MS * US_PER_MS;
    static constexpr uint32_t PULL_SCOOP_US = PULL_SCOOP_MS * US_PER_MS;
    /// an estimate: two hits of each sensed solenoid between two passes of the main loop, rounded
    /// up to a power of two
    static constexpr uint32_t QUEUE_DEPTH = 8;

    /// Drives the trigger pins low, attaches the queue and the end of the pulls, pulls every coil
    /// once and sets the sense pins up.
    ///
    /// @return  False where begin() returns false for a driver that holds the pins.
    bool setUp();

    /// Takes an edge of a sense line, starts the pull for a new closing and publishes the hit.
    ///
    /// @param solenoid  The sensed solenoid whose line changed.
    /// @note            Runs in the pin interrupt.
    void edge(uint8_t solenoid);

    /// Hands an edge of sense line SOLENOID to the driver that holds the pins.
    ///
    /// @note  The pin interrupt calls it.
    template <uint8_t SOLENOID> static void onEdge();

    /// Switches a coil on where it is off and has cooled down.
    ///
    /// @param now  nowUs() at the call, which becomes the start of the pull.
    /// @return     Whether the coil switched on.
    /// @note       Runs in the pin interrupt, in the driver tick's interrupt, or with every
    ///             interrupt blocked.
    bool start(uint8_t coil, uint32_t now);

    /// Switches a coil off.
    ///
    /// @param now  nowUs() at the call, from which the cool-down counts.
    void stop(uint8_t coil, uint32_t now);

    /// Ends every pull that has run for its pull time less one tick period.
    ///
    /// @note  Runs in the driver tick's interrupt.
    void release();

    /// Gets whether a coil is on, read back from its trigger pin's output register.
    bool pulling(uint8_t coil) const;

    EventQueue& queue;
    DriverTick& tick;
    DriverEvent storage[QUEUE_DEPTH] = {};
    EventQueue::Producer* out = nullptr;
    bool begun = false;
    bool begunOk = false;
    bool holding = false;            // this driver holds the trigger and sense pins
    volatile bool ready = false;     // a pull may start
    volatile bool sensing = false;   // the sense pins are inputs and their interrupts run
    volatile bool armed = false;     // a closing contact fires its coil and publishes the hit
    volatile uint32_t pullUs[COILS] = {PULL_BUMPER_US, PULL_BUMPER_US, PULL_BUMPER_US,
                                       PULL_SCOOP_US};
    volatile uint32_t since[COILS] = {};       // nowUs() when the coil last switched on
    volatile uint32_t released[COILS] = {};    // nowUs() when the coil last switched off
    volatile uint32_t started[COILS] = {};     // the pulls the coil has started
    volatile uint32_t opened[SENSES] = {};     // nowUs() when the contact last opened
    volatile uint32_t closedAt[SENSES] = {};   // nowUs() when the contact last closed
    volatile bool closed[SENSES] = {};         // the level the interrupt last read was HIGH
};
