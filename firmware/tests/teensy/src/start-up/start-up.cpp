// Tests on the Teensy whether the start-up leaves the firmware in the state the main program
// expects.
//
//   priorities  every enabled interrupt sits at its row of the interrupt table, and a moved one
//               is found
//   heap        a block from malloc() before main() and one in the main task both lie in RAM2,
//               apart
//   heap-spare  blocks that leave the heap less than its spare room are counted and warned of, and
//               the check passes before them and after their end
//   ram2-statics  the host's and the game's static variables in RAM2 start at zero after a
//               restart that left a pattern there
//   layouts     the host's layouts read from a card without layouts, as the start reads them,
//               without a mistake and within their budget, and the line before PASS gives the time
//
// Wiring: the Teensy, with the display module and the card for priorities. The image runs its tests
// in a FreeRTOS task, as the firmware runs its main loop, and freertos-teensy brings an sbrk() for
// malloc().

#include <Arduino.h>
#include <FreeRTOS.h>
#include <task.h>
#include "components/file-report.h"
#include "core/clock.h"
#include "core/heap-floor.h"
#include "core/heap-spare.h"
#include "core/interrupt-priorities.h"
#include "drivers/audio.h"
#include "drivers/display.h"
#include "drivers/storage.h"
#include "drivers/touch.h"
#include "host/views/view-files.h"
#include "host/views/view.h"
#include "test-drivers.h"
#include "test-harness.h"

constexpr uint32_t BLOCK_BYTES = 1024;
// pjrc.com/store/teensy41.html, Memory: RAM2, the OCRAM that malloc() takes its memory from
constexpr uintptr_t RAM2_START = 0x20200000;
constexpr uintptr_t RAM2_BYTES = 512 * 1024;
constexpr uint32_t LIMIT_S = 10;
// ARMv7-M Architecture Reference Manual, B3.2.6: AIRCR takes a write only with the key 0x05FA in
// its upper half, and SYSRESETREQ, bit 2, restarts the processor
constexpr uint32_t AIRCR_VECTKEY = 0x05FA0000;
constexpr uint32_t AIRCR_SYSRESETREQ = 1u << 2;

// Takes its block in its constructor, which the Teensy core runs before main().
struct EarlyBlock {
    EarlyBlock() : block(malloc(BLOCK_BYTES)) {}
    void* block;
};

static EarlyBlock early;

static bool inRam2(const void* block) {
    const uintptr_t at = reinterpret_cast<uintptr_t>(block);
    return at >= RAM2_START && at + BLOCK_BYTES <= RAM2_START + RAM2_BYTES;
}

static void failAt(const char* which, const void* block) {
    char seen[48];
    snprintf(seen, sizeof seen, "%s at 0x%08X", which, reinterpret_cast<uintptr_t>(block));
    test::fail(seen, "a block inside RAM2");
}

// a priority off the display's row, to see the check find it
constexpr uint8_t MOVED_PRIORITY = 128;

// Begins what the main task begins before its loop, checks the priorities, then moves the
// display's interrupt off its row and checks again.
static void testPriorities() {
    // Without a card the SD controller's interrupt stays off, and the check passes over its row.
    if (!storage.begin()) {
        test::skip("no card in the socket");
        return;
    }
    if (!test::audio.begin() || !test::display.begin() || !test::touch.begin()) {
        test::fail("a driver's begin() false", "audio, display and touch begin");
        return;
    }
    const uint32_t off = checkInterruptPriorities();
    if (off != 0) {
        char seen[48];
        snprintf(seen, sizeof seen, "%lu interrupts off their row", off);
        test::fail(seen, "none, the warning line names the first");
        return;
    }
    const uint8_t kept = NVIC_GET_PRIORITY(IRQ_FLEXIO3);
    NVIC_SET_PRIORITY(IRQ_FLEXIO3, MOVED_PRIORITY);
    const uint32_t moved = checkInterruptPriorities();
    NVIC_SET_PRIORITY(IRQ_FLEXIO3, kept);
    if (moved != 1) {
        char seen[48];
        snprintf(seen, sizeof seen, "%lu off with the display moved", moved);
        test::fail(seen, "1");
        return;
    }
    test::pass();
}

static void testHeap() {
    if (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING) {
        test::fail("no FreeRTOS task", "the test in the main task");
        return;
    }
    void* const late = malloc(BLOCK_BYTES);
    const uintptr_t a = reinterpret_cast<uintptr_t>(early.block);
    const uintptr_t b = reinterpret_cast<uintptr_t>(late);
    if (early.block == nullptr || !inRam2(early.block)) {
        failAt("the block before main()", early.block);
    } else if (late == nullptr || !inRam2(late)) {
        failAt("the block in the main task", late);
    } else if (a < b + BLOCK_BYTES && b < a + BLOCK_BYTES) {
        char seen[64];
        snprintf(seen, sizeof seen, "blocks at 0x%08X and 0x%08X", a, b);
        test::fail(seen, "two blocks apart");
    } else {
        Serial.printf("blocks at 0x%08X and 0x%08X\n", a, b);
        test::pass();
    }
    free(late);
}

// One of the blocks that fill the heap, linked to the block taken before it.
struct Filler {
    Filler* before;
    uint8_t rest[BLOCK_BYTES - sizeof(Filler*)];
};

// Fills the heap up to half of its spare room, then gives every block back. Small blocks reach the
// gaps between the heap's other blocks as well as the room behind them.
static void testHeapSpare() {
    const size_t before = freeHeapBytes();
    if (!checkHeapSpare()) {
        char seen[48];
        snprintf(seen, sizeof seen, "%u bytes free", unsigned(before));
        test::fail(seen, "more than the spare room before the blocks");
        return;
    }
    Filler* last = nullptr;
    size_t taken = 0;
    bool full = false;
    while (!full && freeHeapBytes() > HEAP_SPARE_BYTES / 2) {
        Filler* const block = static_cast<Filler*>(malloc(sizeof(Filler)));
        if (block == nullptr) {
            full = true;
        } else {
            block->before = last;
            last = block;
            taken += sizeof(Filler);
        }
    }
    const size_t during = freeHeapBytes();
    const bool low = !checkHeapSpare();
    while (last != nullptr) {
        Filler* const block = last;
        last = block->before;
        free(block);
    }
    const size_t after = freeHeapBytes();
    Serial.printf("%u bytes free, %u with %u bytes taken, %u after them\n", unsigned(before),
                  unsigned(during), unsigned(taken), unsigned(after));
    if (full) {
        test::fail("no block", "blocks down to half of the spare room");
    } else if (during + taken > before) {
        test::fail("the blocks are not counted", "less free by the blocks' bytes");
    } else if (!low) {
        test::fail("no warning", "a warning with half of the spare room free");
    } else if (after != before || !checkHeapSpare()) {
        test::fail("less free after the blocks", "as much as before them");
    } else {
        test::pass();
    }
}

// the bounds that the linker script sets around the host's and the game's static variables in RAM2
extern "C" char _sbss_ram2[];
extern "C" char _ebss_ram2[];

// the byte the RAM2 test writes over those variables before the restart
constexpr uint8_t FILL_BYTE = 0xA5;
constexpr uint16_t FILLED_COUNT = 0xA5A5;   // starved() over two bytes of FILL_BYTE
constexpr uint32_t KEPT_MAGIC = 0x52414D32;

// What the RAM2 test keeps across its restart. It lies in RAM2 below the variables, and the start
// clears nothing there, so a magic that survives shows that RAM2 held its bytes over the restart.
struct alignas(32) KeptAcross {
    uint32_t magic;
    uint16_t filled;   // starved() with the variables filled
    uint8_t unused[26];
};
DMAMEM static KeptAcross kept;

static bool inRam2(uintptr_t at, size_t n) {
    return at >= RAM2_START && at + n <= RAM2_START + RAM2_BYTES;
}

// Fills the host's and the game's static variables in RAM2 with FILL_BYTE and restarts. Nothing
// runs between the fill and the restart, since the interrupts stay off. starved() read in between
// shows whether its counter lies among the filled variables.
static void testRam2Statics() {
    const uintptr_t start = reinterpret_cast<uintptr_t>(_sbss_ram2);
    const size_t n = reinterpret_cast<uintptr_t>(_ebss_ram2) - start;
    if (n == 0 || !inRam2(start, n)) {
        char seen[64];
        snprintf(seen, sizeof seen, "%u bytes at 0x%08X", unsigned(n), start);
        test::fail(seen, "the host's and the game's variables inside RAM2");
        return;
    }
    Serial.printf("%u bytes of variables at 0x%08X\n", unsigned(n), start);
    test::restartComing();
    __disable_irq();
    memset(_sbss_ram2, FILL_BYTE, n);
    kept.magic = KEPT_MAGIC;
    kept.filled = Presses::starved();
    arm_dcache_flush(_sbss_ram2, n);
    arm_dcache_flush(&kept, sizeof kept);
    SCB_AIRCR = AIRCR_VECTKEY | AIRCR_SYSRESETREQ;
    for (;;) {
    }
}

static void resumeRam2Statics() {
    const uint16_t starved = Presses::starved();
    const uint8_t used = Presses::used();
    if (kept.magic != KEPT_MAGIC) {
        test::fail("RAM2 lost its bytes over the restart", "RAM2 keeps them, so zeros are cleared");
    } else if (kept.filled != FILLED_COUNT) {
        char seen[48];
        snprintf(seen, sizeof seen, "starved() %u after the fill", unsigned(kept.filled));
        test::fail(seen, "0xA5A5, its counter among the variables in RAM2");
    } else if (starved != 0 || used != 0) {
        char seen[48];
        snprintf(seen, sizeof seen, "starved() %u, used() %u", unsigned(starved), unsigned(used));
        test::fail(seen, "both 0 after the restart");
    } else {
        test::pass();
    }
    kept.magic = 0;
    arm_dcache_flush(&kept, sizeof kept);
}

// the start's budget for reading the host's layouts, host-screens.md: Decisions
constexpr uint32_t LAYOUTS_US = 200000;
constexpr uint32_t US_PER_MS = 1000;
constexpr size_t PROBLEM_CHARS = 160;

// Keeps the first mistake a file holds.
class FirstProblem final : public FileReport {
public:
    void found(const FileProblem& p) override {
        if (count++ == 0) {
            snprintf(first, sizeof first, "%s:%u:%u: %s", p.file, unsigned(p.line),
                     unsigned(p.column), p.text);
        }
    }

    uint32_t count = 0;
    char first[PROBLEM_CHARS] = "";
};

// Reads every layout of the host as the main task does before its loop, from the bench's card,
// which holds no layout, so each layout asks the card and reads the file the firmware carries.
static void testLayouts() {
    if (!storage.begin()) {
        test::skip("no card in the socket");
        return;
    }
    FirstProblem report;
    const uint32_t startedUs = nowUs();
    const bool read = viewFiles().begin(test::files, report);
    const uint32_t tookUs = nowUs() - startedUs;
    Serial.printf("layouts read in %lu.%03lu ms\n", static_cast<unsigned long>(tookUs / US_PER_MS),
                  static_cast<unsigned long>(tookUs % US_PER_MS));
    if (!read || report.count != 0) {
        test::fail(report.count != 0 ? report.first : "begin() false", "no mistake in a layout");
    } else if (tookUs > LAYOUTS_US) {
        char seen[PROBLEM_CHARS];
        snprintf(seen, sizeof seen, "%lu us", static_cast<unsigned long>(tookUs));
        test::fail(seen, "every layout read within 200 ms");
    } else {
        test::pass();
    }
}

static const Test TESTS[] = {
    {"start-up.priorities", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testPriorities, nullptr},
    {"start-up.heap", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testHeap, nullptr},
    {"start-up.heap-spare", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testHeapSpare, nullptr},
    {"start-up.ram2-statics", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testRam2Statics, resumeRam2Statics},
    {"start-up.layouts", RunsOn::TEENSY, LIMIT_S, LIMIT_S, testLayouts, nullptr},
};

extern const Program START_UP = {TESTS, sizeof TESTS / sizeof TESTS[0]};
