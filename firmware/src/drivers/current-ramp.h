// The current ramp spreads a rise of a load's current over several frames and lets the current
// fall at once. A frame asks it for the most it may draw and reports what it drew once it went
// out.
#pragma once
#include <stdint.h>

class CurrentRamp {
public:
    /// Sets how many frames a rise from nothing to the cap takes at least.
    ///
    /// @param frames  0 counts as 1, which lets a frame rise to the cap at once.
    explicit constexpr CurrentRamp(uint8_t frames) : frames(frames > 0 ? frames : 1) {}

    /// Gets the most the next frame may draw.
    ///
    /// The limit lies one part in the frames of the constructor above what the last frame drew,
    /// rounded down, and never above the cap. A frame that draws less goes out as it is, so the
    /// current falls at once.
    ///
    /// @param capMw  The cap, in mW.
    uint32_t limitMw(uint32_t capMw) const {
        const uint32_t stepMw = capMw / frames;
        // compared before the sum, which a draw near the top of the range would overflow
        return lastMw >= capMw - stepMw ? capMw : lastMw + stepMw;
    }

    /// Takes what the frame that went out draws, which the next limit rises from.
    void sent(uint32_t drawMw) { lastMw = drawMw; }

    /// Gets what the last frame drew, in mW.
    uint32_t drawnMw() const { return lastMw; }

private:
    uint8_t frames;
    uint32_t lastMw = 0;
};
