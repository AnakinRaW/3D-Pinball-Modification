#include "ir-phase-plan.h"
#include "logging/debug-log.h"
#include <inttypes.h>
#include <math.h>

namespace {

using ir::NS_PER_US;

constexpr uint32_t US_PER_MS = 1000;
constexpr double US_PER_S = 1e6;
constexpr double YEAR_S = 365.0 * 24.0 * 3600.0;   // the seconds of a year of 365 days
constexpr uint32_t PHASES_PER_READING = 2;         // a reading takes a lit and a dark phase
// A reading spans three phases, the dark before its lit phase and the dark after it, and two
// readings in a row share the dark between them. n readings therefore span 2 n + 1 phases.
constexpr uint32_t PHASES_OF_ONE_READING = 3;
constexpr uint32_t PHASES_OF_CONFIRMATION = 2 * ir::CONFIRMATIONS + 1;
// irReleaseMargin() searches between no margin and one whose tail lies far under any rate a phase
// gives. Each halving adds a binary digit, and 40 of them reach past a double's use here.
constexpr double MARGIN_MAX = 10.0;
constexpr uint32_t HALVINGS = 40;
constexpr double HALF = 0.5;

/// Rounds a time down to the plan's grain.
constexpr uint32_t toGrainDown(uint32_t us) {
    return us / ir::GRAIN_US * ir::GRAIN_US;
}

/// Gets the share of a normal distribution that lies more than @p sigmas above its mean.
double upperTail(double sigmas) {
    return erfc(sigmas / M_SQRT2) * HALF;
}

}   // namespace

uint32_t irPhaseUs(IrPhaseChoice choice) {
    switch (choice) {
    case IrPhaseChoice::TWO_READINGS:
        return toGrainDown(ir::DWELL_MS * US_PER_MS / PHASES_OF_CONFIRMATION);
    case IrPhaseChoice::ONE_READING:
        return toGrainDown(ir::DWELL_MS * US_PER_MS / PHASES_OF_ONE_READING);
    case IrPhaseChoice::STOCK:
        return ir::STOCK_PHASE_US;
    case IrPhaseChoice::COUNT:
        break;
    }
    return 0;
}

bool planIrPhase(uint8_t channels, IrPhaseChoice choice, IrPhasePlan& plan) {
    const uint32_t phaseUs = irPhaseUs(choice);
    if (channels == 0 || phaseUs == 0) {
        DEBUG_LOG("ir: planIrPhase() refused, %s", channels == 0 ? "no channel" : "no such phase");
        return false;
    }
    const uint32_t blockUs = (channels * ir::SLOT_NS + NS_PER_US - 1) / NS_PER_US;
    const uint32_t budgetUs = (blockUs + ir::GRAIN_US - 1) / ir::GRAIN_US * ir::GRAIN_US;
    const uint64_t neededNs =
        uint64_t(budgetUs) * NS_PER_US + ir::SETTLE_NS + uint64_t(ir::JITTER_US) * NS_PER_US;
    if (neededNs > uint64_t(phaseUs) * NS_PER_US) {
        DEBUG_LOG("ir: planIrPhase() refused, %u channels need %" PRIu32 " us of a %" PRIu32
                  " us phase",
                  channels, uint32_t(neededNs / NS_PER_US), phaseUs);
        return false;
    }
    plan = {phaseUs, budgetUs, phaseUs - budgetUs - ir::JITTER_US};
    return true;
}

double irReleaseMargin(uint32_t phaseUs) {
    const double readingsAYear = US_PER_S / (double(PHASES_PER_READING) * phaseUs) * YEAR_S;
    // One false release a year: the tail to the power of the readings in a row, times the
    // readings of a year, gives 1.
    const double tail = pow(1.0 / readingsAYear, 1.0 / ir::CONFIRMATIONS);
    double low = 0.0;
    double high = MARGIN_MAX;
    for (uint32_t i = 0; i < HALVINGS; ++i) {
        const double middle = (low + high) * HALF;
        if (upperTail(middle) > tail) {
            low = middle;
        } else {
            high = middle;
        }
    }
    return (low + high) * HALF;
}
