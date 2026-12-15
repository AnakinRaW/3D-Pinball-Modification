// the drain with its break beam, the ball store, the ball separator and the drain lamp
class Drain : public Component {
public:
    // exit: the IR channel past the seesaw, as ir.channels in the config numbers it
    Drain(ServoDriver& servo, ContactDriver& contacts, Lamps& lamps, uint8_t exit)
        : servo_(servo), contacts_(contacts), lamps_(lamps), exit_(exit) {}

    // turns BALL_DRAINED into Drained, a store foil's closure into BallStored once stored() rises
    // above the counted number, and the exit channel's ball during a release into BallReleased
    bool translate(const DriverEvent& in, PinballEvents& out) override {
        out = {};
        if (in.type == DriverEventType::BALL_DRAINED) {
            return emit(out, {in.time, EventType::Drained, 0, 0});
        }
        if (in.type == DriverEventType::CONTACT_CLOSED) {
            if (in.source != kFront && in.source != kBack) return false;   // a hit target's contact
            if (!counting_) return true;                   // the first update() sets the counted number
            const uint8_t n = stored();
            uint8_t made = 0;
            while (counted_ < n && made < kMaxEvents) {    // one BallStored for each ball more
                events_[made++] = {in.time, EventType::BallStored, 0, ++counted_};
            }
            out = {events_, made};
            return true;
        }
        if (in.type != DriverEventType::Detected && in.type != DriverEventType::Released) return false;
        if (in.source == exit_) {
            if (in.type != DriverEventType::Detected || phase_ != Phase::Opening) return true;   // no release waits for it
            if (counted_ > 0) --counted_;
            close(in.time);
            return emit(out, {in.time, EventType::BallReleased, 0, stored()});
        }
        return false;                                      // another component's channel
    }

    // sets the counted number in the first pass of the main loop, ends a release once the servo is
    // back, and makes ReleaseFailed once exit has reported no ball in time
    bool update(uint32_t now, PinballEvents& out) override {
        out = {};
        if (!counting_) {                                  // start-up, with every coil's first pull, is over
            counted_  = stored();
            counting_ = true;
        }
        if (phase_ == Phase::Closing && elapsedMs(since_, servo_.travelMs())) phase_ = Phase::Idle;
        if (phase_ == Phase::Opening && elapsedMs(since_, servo_.travelMs() + kRollMs)) {
            close(now);
            return emit(out, {now, EventType::ReleaseFailed, 0, 0});
        }
        return false;
    }

    // gets the balls front and back hold at this moment
    uint8_t stored() const {
        const uint8_t closed = contacts_.closed();
        return uint8_t((closed >> kFront) & 1) + uint8_t((closed >> kBack) & 1);
    }

    // releases one ball: the servo to its end position, and back once exit reports the ball;
    // false while a release runs or the store is empty
    bool release() {
        if (phase_ != Phase::Idle || stored() == 0) return false;
        servo_.moveTo(ServoDriver::Position::END);
        phase_ = Phase::Opening;
        since_ = nowUs();
        return true;
    }

    // gets whether a release runs, the servo's return to its start position included
    bool releasing() const { return phase_ != Phase::Idle; }

    // gets the drain lamp for the key and priority of mode
    Lamp lamp(const Mode& mode) { return lamps_.groups(mode).drain; }

private:
    enum class Phase : uint8_t { Idle, Opening, Closing };

    static constexpr uint32_t kRollMs    = 2000;   // past the servo's travel, for the ball to reach exit
    static constexpr uint8_t  kMaxEvents = 2;      // two balls arriving together
    static constexpr uint8_t  kFront     = 0;      // the front foil on E-1, the contact driver's source 0
    static constexpr uint8_t  kBack      = 1;      // the back foil on E-2, the contact driver's source 1

    void close(uint32_t now) {
        servo_.moveTo(ServoDriver::Position::START);
        phase_ = Phase::Closing;
        since_ = now;
    }

    bool emit(PinballEvents& out, const PinballEvent& e) {
        events_[0] = e;
        out = {events_, 1};
        return true;
    }

    ServoDriver&   servo_;
    ContactDriver& contacts_;
    Lamps&         lamps_;
    uint8_t        exit_;

    Phase          phase_    = Phase::Idle;
    uint32_t       since_    = 0;        // nowUs() when the servo last set off
    uint8_t        counted_  = 0;        // the balls counted into the store, less those released
    bool           counting_ = false;    // the first update() has set counted_
    PinballEvent   events_[kMaxEvents];
};
