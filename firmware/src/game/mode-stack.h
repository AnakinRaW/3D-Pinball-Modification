// The modes of a game that run, ordered by priority with the highest first. The stack hands an
// event down from the highest mode until one takes it, and runs every mode once per pass. Between
// equal priorities the mode started later lies higher. When a mode ends, the stack has the lamps,
// the screen and the sounds remove what the mode's layer holds, so the effects, the slide and the
// track below show again.
//
// Design: docs/firmware/game-abstraction.md, Modes.
#pragma once
#include "core/priority-list.h"
#include "game/mode.h"
#include <stddef.h>
#include <stdint.h>

class ModeStack {
public:
    /// The most modes that run at once, as many as the sounds keep tracks for.
    static constexpr size_t MAX_MODES = 8;

    ModeStack() = default;
    ModeStack(const ModeStack&) = delete;
    ModeStack& operator=(const ModeStack&) = delete;

    /// Starts a mode at its priority, above the running modes of equal priority.
    ///
    /// The mode gets the lowest key no running mode has, then its start().
    ///
    /// @return  False where the mode runs already or MAX_MODES run, which starts nothing.
    bool start(Mode& mode, Machine& machine);

    /// Ends a mode: its stop(), then the lamps, the screen and the sounds remove what its layer
    /// holds. A mode that does not run is left alone.
    void stop(Mode& mode);

    /// Ends every mode, the highest first, as the game's stop() does.
    void stopAll();

    /// Ends every mode but @p kept, such as the base mode at the end of Play.
    void stopAllBut(const Mode& kept);

    /// Gets whether a mode runs.
    bool running(const Mode& mode) const;

    /// Gets how many modes run.
    size_t size() const { return modes.size(); }

    /// Gets a running mode by its place, 0 for the highest.
    ///
    /// @param place  Below size().
    Mode& operator[](size_t place) const { return *modes[place]; }

    /// Hands an event down from the highest mode until one takes it, then stops the modes whose
    /// done() turned true.
    void event(const PinballEvent& e);

    /// Hands something down from the highest mode until @p take returns true for one, then stops
    /// the modes whose done() turned true.
    ///
    /// The walk takes the modes that run when it begins. A mode started during the walk misses it,
    /// and a mode stopped during the walk is handed nothing after its stop.
    ///
    /// @param take  Called as take(Mode&), returns true where the mode took it.
    template <typename Take> void walk(Take take) {
        Mode* order[MAX_MODES] = {};
        const size_t count = modes.size();
        for (size_t i = 0; i < count; ++i) {
            order[i] = modes[i];
        }
        for (size_t i = 0; i < count; ++i) {
            if (running(*order[i]) && take(*order[i])) {
                break;
            }
        }
        sweep();
    }

    /// Runs every mode's update(), then stops the modes whose done() turned true.
    void update(uint32_t now);

    /// Stops the modes whose done() turned true, the lowest first.
    void sweep();

private:
    /// Gets the lowest key no running mode has. The stack has room, so one below MAX_MODES is free.
    uint8_t freeKey() const;

    PriorityList<Mode*, MAX_MODES> modes;
    Machine* machine = nullptr;   // the machine the modes run on, from start()
};
