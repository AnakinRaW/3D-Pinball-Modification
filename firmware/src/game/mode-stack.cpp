#include "mode-stack.h"
#include "components/lamps.h"
#include "components/screen.h"
#include "components/sounds.h"
#include "game/machine.h"
#include "logging/debug-log.h"

bool ModeStack::start(Mode& mode, Machine& on) {
    if (running(mode)) {
        DEBUG_LOG("ModeStack::start: the mode runs already\n");
        return false;
    }
    if (modes.full()) {
        DEBUG_LOG("ModeStack::start: %u modes run already\n", unsigned(MAX_MODES));
        return false;
    }
    machine = &on;
    mode.stackKey = freeKey();
    modes.insert(&mode);
    mode.start(on);
    return true;
}

void ModeStack::stop(Mode& mode) {
    if (!running(mode)) {
        return;
    }
    mode.stop();
    // The effects, the slide and the track below show again, so no mode removes them itself.
    const Layer layer = mode.layer();
    machine->lamps.remove(layer);
    machine->screen.remove(layer);
    machine->sounds.stopMusic(layer);
    modes.removeIf([&](Mode* m) { return m == &mode; });
}

void ModeStack::stopAll() {
    while (modes.size() > 0) {
        stop(*modes[0]);
    }
}

void ModeStack::stopAllBut(const Mode& kept) {
    for (size_t i = modes.size(); i-- > 0;) {
        if (i < modes.size() && modes[i] != &kept) {
            stop(*modes[i]);
        }
    }
}

bool ModeStack::running(const Mode& mode) const {
    for (size_t i = 0; i < modes.size(); ++i) {
        if (modes[i] == &mode) {
            return true;
        }
    }
    return false;
}

void ModeStack::event(const PinballEvent& e) {
    walk([&](Mode& m) { return m.event(e); });
}

void ModeStack::update(uint32_t now) {
    walk([&](Mode& m) {
        m.update(now);
        return false;
    });
}

void ModeStack::sweep() {
    // A mode that ends itself leaves the stack only here, after the walk, so none leaves while
    // the stack is walked.
    for (size_t i = modes.size(); i-- > 0;) {
        if (i < modes.size() && modes[i]->done()) {
            stop(*modes[i]);
        }
    }
}

uint8_t ModeStack::freeKey() const {
    for (uint8_t k = 0;; ++k) {
        bool taken = false;
        for (size_t i = 0; i < modes.size(); ++i) {
            taken = taken || modes[i]->key() == k;
        }
        if (!taken) {
            return k;
        }
    }
}
