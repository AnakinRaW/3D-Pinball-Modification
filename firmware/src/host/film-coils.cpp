#include "host/film-coils.h"
#include "logging/debug-log.h"
#include <inttypes.h>

void FilmCoils::start() {
    next = 0;
    running = true;
}

void FilmCoils::update(uint32_t frame) {
    if (!running) {
        return;
    }
    while (next < count && cues[next].frame <= frame) {
        const FilmCue& cue = cues[next];
        next = next + 1;
        // A coil that pulls well after its picture looks like a fault, so a late cue drops.
        if (frame > cue.frame + LATE_FRAMES) {
            DEBUG_LOG("FilmCoils: coil %u of frame %" PRIu32 " dropped at frame %" PRIu32 "\n",
                      unsigned(cue.coil), cue.frame, frame);
            continue;
        }
        if (!fire(cue.coil)) {
            DEBUG_LOG("FilmCoils: coil %u of frame %" PRIu32 " does not fire\n", unsigned(cue.coil),
                      cue.frame);
        }
    }
}
