#include "core/heap-spare.h"
#include "core/heap-floor.h"
#include "logging/logger.h"
#include <Arduino.h>
#include <malloc.h>
#include <unistd.h>

/// the heap's end, which the linker script sets
extern "C" char _heap_end[];

namespace {

constexpr size_t KB = 1024;

}   // namespace

FLASHMEM size_t freeHeapBytes() {
    // malloc() counts the free room of the part it has taken so far. The rest lies between that
    // part's end, which sbrk(0) gives, and the heap's end.
    const size_t between = mallinfo().fordblks;
    const size_t behind = size_t(_heap_end - static_cast<char*>(sbrk(0)));
    return between + behind;
}

FLASHMEM bool checkHeapSpare() {
    const size_t free = freeHeapBytes();
    if (free < HEAP_SPARE_BYTES) {
        logWarning("main", "the heap keeps %u KB of the %u KB it needs", unsigned(free / KB),
                   unsigned(HEAP_SPARE_BYTES / KB));
        return false;
    }
    logInfo("main", "the heap keeps %u KB free", unsigned(free / KB));
    return true;
}
