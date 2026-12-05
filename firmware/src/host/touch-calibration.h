// Takes the touch controller's readings at four marks near the picture's corners and works out the
// readings at the picture's four edges, which the touch driver maps every touch with.
//
// Design: docs/firmware/host-screens.md, Decisions.
#pragma once
#include "drivers/touch.h"
#include <stdint.h>

class TouchCalibration {
public:
    static constexpr uint8_t MARKS = 4;                // host-screens.md: one mark per corner
    static constexpr uint32_t REST_MS = 150;           // a tap's rest on a mark, about seven reads
    static constexpr uint16_t SLOP = Touch::SLOP_PX;   // the readings a resting finger may move

    /// What a read did to the calibration.
    enum class Step : uint8_t {
        WAITING,   // no finger rests on the mark long enough yet
        HELD,      // the finger has rested REST_MS, and its lift takes the mark
        NEXT,      // the lift took the mark, and the next mark waits
        DONE,      // the lift took the last mark
    };

    /// Starts again at the first mark, forgetting every mark taken.
    void start();

    /// Takes one reading of the touch controller.
    ///
    /// A finger that rests within SLOP of where it came down for REST_MS holds the mark. Its lift
    /// takes the mark at the average of the readings it rested at. A finger that moves further
    /// starts its rest again where it is.
    ///
    /// @param reading  The controller's readings in the picture's axes, as Touch::reading() gets
    ///                 them.
    /// @param ms       A millis() value.
    Step take(const Finger& reading, uint32_t ms);

    /// Gets the mark the finger is to touch, 0 to MARKS - 1, MARKS once every mark is taken.
    uint8_t mark() const { return current; }

    /// Gets the picture's pixel at the center of a mark: top left, top right, bottom right and
    /// bottom left.
    ///
    /// @param inset  How far the center lies in from the corner's two edges, in pixels.
    static TouchPoint center(uint8_t mark, uint16_t inset);

    /// Works out the readings at the picture's edges from the four marks.
    ///
    /// The readings change evenly across the picture, so the two marks on each edge give the
    /// reading at that edge.
    ///
    /// @param inset  How far each mark's center lies in from the corner's edges, in pixels.
    /// @param out    Takes the four readings.
    /// @return       False before every mark is taken, and where a reading falls outside 0 to
    ///               Touch::RAW_MAX or two opposite edges lie less than Touch::SPAN_MIN apart.
    bool edges(uint16_t inset, Touch::Settings& out) const;

private:
    TouchPoint taken[MARKS] = {};   // the average reading at each mark taken
    uint8_t current = 0;
    bool down = false;
    bool held = false;
    TouchPoint at = {};    // where the finger's rest began
    uint32_t restMs = 0;   // millis() when the rest began
    uint32_t sumX = 0;     // the readings of the rest, added up
    uint32_t sumY = 0;
    uint32_t reads = 0;
};
