// Gives a game the drain: the balls that leave play through it, the ball store behind it and the
// ball separator that releases one ball at a time into the plunger lane. The store's two floor
// foils tell how many balls wait in it. A resting ball may lose its foil at any vibration, so only
// a closed foil counts as proof, and the count outlasts an open one. The IR channel past the
// separator tells that a released ball has gone. The component also holds the drain lamp.
//
// Design: docs/firmware/components/drain.md.
#pragma once
#include "components/lamps.h"
#include "drivers/contacts.h"
#include "drivers/ir-sensing.h"
#include "drivers/servo-driver.h"
#include "game/component.h"
#include "game/game-drain.h"
#include "game/layer.h"

class Drain : public Component, public GameDrain {
public:
    /// The contact driver's source of the front foil on E-2, under the ball waiting at the front.
    static constexpr uint8_t FRONT_SOURCE = 1;   // contacts design: E-2's source
    /// The contact driver's source of the back foil on E-1, under a second ball in the store.
    static constexpr uint8_t BACK_SOURCE = 0;   // contacts design: E-1's source
    /// A drained ball the foils have not shown counts as stored after this long.
    static constexpr uint32_t STORE_MS = 3000;   // servo model: t_store
    /// The balls the machine and the store hold at most.
    static constexpr uint8_t BALLS = 2;   // drain.md: the ball store
    /// The range of the wait for the exit after a move out.
    static constexpr uint32_t WAIT_MIN_MS = 500;
    static constexpr uint32_t WAIT_MAX_MS = 10000;
    /// The most rounds of turns in one release.
    static constexpr uint8_t ROUNDS_MAX = 10;
    /// The range of the separator's turns in one round.
    static constexpr uint8_t TURNS_MIN = 1;
    static constexpr uint8_t TURNS_MAX = 20;
    /// The longest pause between two turns.
    static constexpr uint32_t DELAY_MAX_MS = 5000;
    /// The drain lamp's name in the machine config.
    static constexpr const char* LAMP = "drain";

    /// How a release goes on while the exit sees no ball.
    struct Settings {
        uint32_t waitMs = 2000;                                  // drain.wait_ms's default
        uint8_t rounds = 2;                                      // drain.jiggle_rounds's default
        uint8_t turns = 3;                                       // drain.jiggle_turns's default
        uint32_t turnDelayMs = 100;                              // drain.jiggle_delay_ms's default
        uint32_t turnSpeedDegS = ServoDriver::SPEED_MAX_DEG_S;   // drain.jiggle_speed_deg_s's
    };

    /// Creates a component that reads the store through @p contacts and the exit through @p ir,
    /// and moves the ball separator with @p servo.
    Drain(ServoDriver& servo, const ContactDriver& contacts, const IrSensing& ir, Lamps& lamps)
        : servo(servo), contacts(contacts), ir(ir), lamps(lamps) {}

    /// Sets how a release goes on while the exit sees no ball.
    ///
    /// @param s  The settings, each within its range.
    /// @note     The main task calls it before the first release().
    void configure(const Settings& s) { settings = s; }

    /// Turns the drain's driver events into pinball events.
    ///
    /// BALL_DRAINED becomes BALL_DRAINED. A closure of the front or the back foil becomes one
    /// BALL_STORED for each ball the foils then show beyond those counted, with the balls counted
    /// from then on. The exit channel's first ball during a release becomes BALL_RELEASED with the
    /// balls left, also after RELEASE_FAILED, and the separator returns to its start position. A
    /// further ball on the exit's channel, during the separator's return or outside a release,
    /// makes a warning in the log. Every other event of the foils and the exit channel makes no
    /// pinball event.
    ///
    /// @return  False for an event of another part, which goes on to the next component.
    /// @note    The host calls it in the main loop.
    bool translate(const DriverEvent& in, PinballEvents& out) override;

    /// Counts the balls in the store and drives a release on.
    ///
    /// The balls the foils show at the first call raise no BALL_STORED. A ball that drained and
    /// that the foils have not shown within STORE_MS makes its BALL_STORED then, with a warning in
    /// the log. A separator that something else than a release moved to its end position, such as
    /// the operator test, starts the count anew.
    ///
    /// After the separator's move out the exit's channel has Settings::waitMs to report the ball.
    /// Without a report the separator turns Settings::turns times to its start position and back,
    /// with Settings::turnDelayMs at the end position between two turns, and waits again. Once
    /// Settings::rounds such rounds have passed, RELEASE_FAILED comes. The separator then stands
    /// still at its end position, so that a shake of the machine lets the ball out. The ball stays
    /// counted, since only the exit shows a ball that left. The foils play no part in these steps.
    bool update(uint32_t now, PinballEvents& out) override;

    /// Gets how many balls are in the store, a ball on its way to the exit included.
    ///
    /// A foil that opens under a resting ball changes nothing. Before the first update() it gives
    /// the balls the foils show at this moment.
    uint8_t stored() const override;

    /// Gets whether a ball lies on the foil of a place in the store at this moment.
    bool ballAt(Place place) const override;

    /// Gets the balls in the store, on the playfield and between the two, at most BALLS.
    ///
    /// A ball that has been on the playfield since power-up is unknown until it drains.
    uint8_t known() const override;

    /// Moves the separator at the config's speed to its end position, which lets the front ball
    /// into the plunger lane.
    ///
    /// After RELEASE_FAILED it starts the wait and the rounds anew.
    ///
    /// @return  False while a release runs and while the store is empty, which moves nothing.
    bool release() override;

    /// Gets whether a release runs, the separator's return to its start position included.
    ///
    /// After RELEASE_FAILED it gives false, with the separator still at its end position.
    bool releasing() const override { return phase != Phase::IDLE && phase != Phase::OPEN; }

    /// Gets the drain lamp on a layer.
    ///
    /// @return  A lamp that lights nothing where the machine config names no lamp LAMP.
    Lamp lamp(Layer layer) { return lamps.lamp(LAMP, layer); }

private:
    /// Two balls that close their foils together, the store's whole room.
    static constexpr uint8_t MAX_EVENTS = 2;

    enum class Phase : uint8_t {
        IDLE,       // the separator rests in its start position
        WAITING,    // the separator stands at its end position or moves there
        JIGGLING,   // the separator turns between its end and its start position
        OPEN,       // the separator stands at its end position after a failed release
        CLOSING,    // the separator returns to its start position
    };

    /// Counts the store as holding at least @p balls, at most BALLS, with no ball outside it.
    ///
    /// A count that already holds more stays. It makes no BALL_STORED.
    void confirm(uint8_t balls) override;

    /// Sends the separator back to its start position from a release that runs or has failed, and
    /// takes the doubtful balls off the count.
    ///
    /// Doubtful are the balls that only confirm() counted and the ball whose release failed, as
    /// far as the foils show fewer balls than counted. A ball the exit still reports on the
    /// separator's way back makes its BALL_RELEASED.
    void reset() override;

    /// Gets how many balls the foils prove at this moment.
    uint8_t shown() const;

    /// Gets whether the exit has not reported the ball of a release yet, a failed one included.
    bool underWay() const;

    /// Counts the balls the foils show beyond those counted, and a drained ball they never showed.
    ///
    /// @return  True with a BALL_STORED at @p time for each of them in @p out.
    bool count(uint32_t time, PinballEvents& out);

    /// Drives a release on.
    ///
    /// @return  True with one event in @p out.
    bool step(uint32_t now, PinballEvents& out);

    /// Gives the exit's channel its time to report the ball after a move out at a speed.
    void wait(uint32_t now, uint32_t speedDegS);

    /// Starts the round's next move, and the wait with its last.
    void turn(uint32_t now);

    /// Sends the separator back to its start position at @p time.
    void close(uint32_t time);

    /// Takes the released ball off the count, sends the separator back and fills events[0]
    /// with BALL_RELEASED at @p time.
    void complete(uint32_t time);

    ServoDriver& servo;
    const ContactDriver& contacts;
    const IrSensing& ir;
    Lamps& lamps;
    Settings settings;
    Phase phase = Phase::IDLE;
    uint32_t sinceUs = 0;     // nowUs() when the phase or the separator's move began
    uint32_t spanUs = 0;      // how long the phase or the move lasts from sinceUs
    uint8_t round = 0;        // the rounds of turns this release has begun
    uint8_t leg = 0;          // the moves of the round begun so far, two to each turn
    bool released = false;    // the last release has completed
    uint8_t loose = 0;        // the balls released onto the playfield, less those drained
    uint8_t counted = 0;      // the balls counted into the store, less those released
    uint8_t assumed = 0;      // the counted balls that rest on the player's word alone
    bool counting = false;    // an update() has counted the store
    uint8_t owed = 0;         // the drained balls not counted into the store yet
    uint32_t drainedUs = 0;   // the time of the last drain
    PinballEvent events[MAX_EVENTS] = {};
};
