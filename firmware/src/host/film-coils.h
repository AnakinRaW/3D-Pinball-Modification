// Fires the solenoid coils along a film. Each cue names a frame of the film and a coil, and the
// coil fires once that frame is on the screen. The host plays the boot film's cues this way, so a
// bumper struck in the film pulls on the machine in the same moment.
//
// Design: docs/firmware/game-abstraction.md, Host.
#pragma once
#include <stddef.h>
#include <stdint.h>

/// A coil a film fires at one of its frames.
struct FilmCue {
    uint32_t frame;   // counted from the film's first frame, which is 0
    uint8_t coil;     // the solenoid driver's coil
};

class FilmCoils {
public:
    /// How many frames after its own a cue still fires, a decision: a coil that pulls later than
    /// that no longer matches its picture, so its cue drops.
    static constexpr uint32_t LATE_FRAMES = 1;
    /// How long a frame of a film stands on the screen.
    static constexpr uint32_t FRAME_MS = 40;   // display model: f_movie

    /// Fires a coil, as the solenoid driver's fire() does.
    ///
    /// @return  False where the coil did not fire.
    using Fire = bool (*)(uint8_t coil);

    /// Creates the player of a film's cues. No cue fires before start().
    ///
    /// @param cues   The cues, in the order of their frames. They stay valid while the player runs.
    /// @param count  How many cues @p cues holds.
    /// @param fire   Fires a coil.
    FilmCoils(const FilmCue* cues, size_t count, Fire fire)
        : cues(cues), count(count), fire(fire) {}

    FilmCoils(const FilmCoils&) = delete;
    FilmCoils& operator=(const FilmCoils&) = delete;

    /// Gets whether cues fire one coil at a time.
    ///
    /// A cue may fire up to LATE_FRAMES after its frame, and the next on its frame. The frames
    /// between two cues therefore have to outlast the longest pull, or two coils pull at once.
    ///
    /// @param cues       The cues.
    /// @param count      How many cues @p cues holds.
    /// @param pullMaxMs  The longest pull of a coil, in milliseconds.
    /// @return           False where a cue's frame comes before the frame of the cue before it, or
    ///                   where a cue follows too closely.
    static constexpr bool spaced(const FilmCue* cues, size_t count, uint32_t pullMaxMs) {
        for (size_t i = 1; i < count; ++i) {
            if (cues[i].frame < cues[i - 1].frame + LATE_FRAMES ||
                (cues[i].frame - cues[i - 1].frame - LATE_FRAMES) * FRAME_MS <= pullMaxMs) {
                return false;
            }
        }
        return true;
    }

    /// Starts the cues from the first, in place of the cues that ran.
    void start();

    /// Fires every cue whose frame is on the screen, and drops every cue it has passed.
    ///
    /// A cue fires once, from its frame up to LATE_FRAMES after it. A cue whose coil does not
    /// fire drops as well, and no later call tries it again.
    ///
    /// @param frame  The film's frame on the screen.
    /// @note         The main loop calls it while the film plays. Before start() and after stop()
    ///               it does nothing.
    void update(uint32_t frame);

    /// Drops every cue still to fire, as at the film's end.
    void stop() { running = false; }

    /// Gets whether cues are still to fire.
    bool active() const { return running && next < count; }

private:
    const FilmCue* cues;
    size_t count;
    Fire fire;
    size_t next = 0;        // the first cue still to fire
    bool running = false;   // start() has run, and stop() has not
};
